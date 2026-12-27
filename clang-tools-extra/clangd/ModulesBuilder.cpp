//===----------------- ModulesBuilder.cpp ------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ModulesBuilder.h"
#include "Compiler.h"
#include "ModulesActivity.h"
#include "support/Logger.h"
#include "clang/Frontend/FrontendAction.h"
#include "clang/Frontend/FrontendActions.h"
#include "clang/Serialization/ASTReader.h"
#include "clang/Serialization/ModuleCache.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Config/llvm-config.h" // for LLVM_ON_UNIX
#include "llvm/Support/CommandLine.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/xxhash.h"

#include <mutex>
#include <queue>
#include <set>

#ifdef LLVM_ON_UNIX
#include <unistd.h>
#endif

namespace clang {
namespace clangd {

namespace {

llvm::cl::opt<bool> DebugModulesBuilder(
    "debug-modules-builder",
    llvm::cl::desc("Don't remove clangd's built module files for debugging. "
                   "Remember to remove them later after debugging."),
    llvm::cl::init(false));

/// The directory that holds the module files which this process builds:
///
///   {TEMP_DIRS}/clangd/module_files/{unique name}/
///
/// {TEMP_DIRS} is the temporary directory for the system, e.g., "/var/tmp"
/// or "C:/TEMP". The directory exists as long as a module file or a modules
/// builder uses it.
///
/// A process that crashes or is killed cannot remove its directory, and module
/// files are large. So there is a file "{unique name}.lock" next to the
/// directory, which the process keeps locked: the system unlocks it when the
/// process ends, whatever ends it. The next process that has a modules builder
/// removes the directories whose lock files it can lock. (A directory without a
/// lock file is one of an older clangd, or of a file system without locks:
/// nothing tells whether it is in use, and it stays.)
///
/// TODO: Move these module files out of the temporary directory if the module
/// files are persistent.
class ModuleFilesDirectory {
  struct CtorTag {};

public:
  /// The directory of this process; it is created if there is none.
  static std::shared_ptr<ModuleFilesDirectory> get() {
    CurrentDirectory &Current = getCurrent();
    std::lock_guard<std::mutex> Lock(Current.Mutex);
    std::shared_ptr<ModuleFilesDirectory> Result = Current.Directory.lock();
    if (!Result) {
      Result = std::make_shared<ModuleFilesDirectory>(CtorTag{});
      Current.Directory = Result;
    }
    return Result;
  }

  /// Removes the directories of processes that have ended.
  ///
  /// This does not wait for the first module file: when the file system is
  /// full, it is what makes room for the preamble, which is written before the
  /// module files are, and for the directory of this process.
  static void removeAbandoned() {
    if (DebugModulesBuilder)
      return;
    CurrentDirectory &Current = getCurrent();
    std::lock_guard<std::mutex> Lock(Current.Mutex);
    std::shared_ptr<ModuleFilesDirectory> Own = Current.Directory.lock();
    removeAbandoned(getRoot(), Own ? PathRef(Own->Path) : PathRef());
  }

  explicit ModuleFilesDirectory(CtorTag) {
    llvm::SmallString<256> Root = getRoot();
    llvm::sys::fs::create_directories(Root);

    // What is kept for debugging has no lock file, and is never removed.
    if (DebugModulesBuilder || !createLocked(Root))
      createUnlocked(Root);
  }

  ~ModuleFilesDirectory() {
    if (!DebugModulesBuilder)
      llvm::sys::fs::remove_directories(Path);
    if (LockFD) {
      llvm::sys::fs::remove(llvm::Twine(Path) + LockExtension);
      llvm::sys::Process::SafelyCloseFileDescriptor(*LockFD);
    }
  }

  ModuleFilesDirectory(const ModuleFilesDirectory &) = delete;
  ModuleFilesDirectory &operator=(const ModuleFilesDirectory &) = delete;

  /// Creates a directory for the module file of \p ModuleUnit, with the path
  ///
  ///   {this directory}/{file name}{hash of the path}-%%-%%-%%-%%-%%-%%/
  ///
  /// where '%%' means random value: the module file is built again when the
  /// module unit changes, while the old one may be in use.
  llvm::SmallString<256> createSubdirectory(PathRef ModuleUnit) const {
    llvm::SmallString<256> Pattern(Path);
    // There might be multiple files with the same name in a project. So
    // appending the hash value of the full path to make sure they won't
    // conflict.
    llvm::sys::path::append(Pattern,
                            llvm::sys::path::filename(ModuleUnit) +
                                std::to_string(llvm::hash_value(ModuleUnit)) +
                                "-%%-%%-%%-%%-%%-%%");
    llvm::SmallString<256> Result;
    llvm::sys::fs::createUniquePath(Pattern, Result, /*MakeAbsolute=*/false);
    llvm::sys::fs::create_directories(Result);
    return Result;
  }

private:
  static constexpr llvm::StringLiteral LockExtension = ".lock";

  struct CurrentDirectory {
    std::mutex Mutex;
    std::weak_ptr<ModuleFilesDirectory> Directory;
  };
  static CurrentDirectory &getCurrent() {
    static CurrentDirectory Current;
    return Current;
  }

  static llvm::SmallString<256> getRoot() {
    llvm::SmallString<256> Root;
    llvm::sys::path::system_temp_directory(/*erasedOnReboot=*/true, Root);
    llvm::sys::path::append(Root, "clangd", "module_files");
    return Root;
  }

  /// Whether the file or directory belongs to the user of this process.
  static bool isOwnedByUser(const llvm::sys::fs::file_status &Status) {
#ifdef LLVM_ON_UNIX
    return Status.getUser() == ::geteuid();
#else
    return true; // The temporary directory is one of the user.
#endif
  }

  void createUnlocked(PathRef Root) {
    llvm::SmallString<256> Result;
    llvm::sys::fs::createUniquePath(Root + "/%%-%%-%%-%%-%%-%%", Result,
                                    /*MakeAbsolute=*/false);
    Path = Result.str().str();
    llvm::sys::fs::create_directories(Path);
  }

  bool createLocked(PathRef Root) {
    // The file gets the name that others look for when it is locked already.
    llvm::SmallString<256> NewFile;
    int FD;
    if (llvm::sys::fs::createUniqueFile(Root + "/%%-%%-%%-%%-%%-%%.new", FD,
                                        NewFile))
      return false;
    llvm::SmallString<256> Directory = NewFile;
    llvm::sys::path::replace_extension(Directory, "");
    // (Not every file system has locks.)
    if (llvm::sys::fs::tryLockFile(FD) ||
        llvm::sys::fs::rename(NewFile, Directory + LockExtension)) {
      llvm::sys::fs::remove(NewFile);
      llvm::sys::Process::SafelyCloseFileDescriptor(FD);
      return false;
    }
    LockFD = FD;
    Path = Directory.str().str();
    llvm::sys::fs::create_directories(Path);
    return true;
  }

  /// Removes the directories in \p Root of processes that have ended.
  /// \p OwnDirectory is the one of this process, if it has one.
  static void removeAbandoned(PathRef Root, PathRef OwnDirectory) {
    llvm::sys::fs::file_status RootStatus;
    // The temporary directory is shared by the users of the system: what is in
    // a directory of another user can change at any time.
    if (llvm::sys::fs::status(Root, RootStatus) || !isOwnedByUser(RootStatus))
      return;

    std::error_code EC;
    for (llvm::sys::fs::directory_iterator It(Root, EC, /*follow=*/false), End;
         !EC && It != End; It.increment(EC)) {
      PathRef LockFile = It->path();
      if (!LockFile.ends_with(LockExtension))
        continue;
      PathRef Directory = LockFile.drop_back(LockExtension.size());
      // A file with no name before the extension would stand for Root.
      if (Directory.empty() || llvm::sys::path::is_separator(Directory.back()))
        continue;
      // A lock file of this process must not even be opened: on POSIX, closing
      // it would unlock it.
      if (Directory == OwnDirectory)
        continue;

      int FD;
      if (llvm::sys::fs::openFile(LockFile, FD, llvm::sys::fs::CD_OpenExisting,
                                  llvm::sys::fs::FA_Read |
                                      llvm::sys::fs::FA_Write,
                                  llvm::sys::fs::OF_None))
        continue;
      if (!llvm::sys::fs::tryLockFile(FD)) {
        llvm::sys::fs::file_status Status;
        std::error_code StatusEC =
            llvm::sys::fs::status(Directory, Status, /*follow=*/false);
        if (!StatusEC && llvm::sys::fs::is_directory(Status) &&
            isOwnedByUser(Status)) {
          log("Removing the module files of a clangd that has ended: {0}",
              Directory);
          llvm::sys::fs::remove_directories(Directory);
          StatusEC = llvm::sys::fs::status(Directory, Status, /*follow=*/false);
        }
        // What could not be removed now can be removed later.
        if (StatusEC == std::errc::no_such_file_or_directory)
          llvm::sys::fs::remove(LockFile);
      }
      llvm::sys::Process::SafelyCloseFileDescriptor(FD);
    }
  }

  std::string Path;
  /// The open lock file. None if the directory has none.
  std::optional<int> LockFD;
};

// Get a unique module file path under \param ModuleFilesPrefix.
std::string getModuleFilePath(llvm::StringRef ModuleName,
                              PathRef ModuleFilesPrefix) {
  llvm::SmallString<256> ModuleFilePath(ModuleFilesPrefix);
  auto [PrimaryModuleName, PartitionName] = ModuleName.split(':');
  llvm::sys::path::append(ModuleFilePath, PrimaryModuleName);
  if (!PartitionName.empty()) {
    ModuleFilePath.append("-");
    ModuleFilePath.append(PartitionName);
  }

  ModuleFilePath.append(".pcm");
  return std::string(ModuleFilePath);
}

// FailedPrerequisiteModules - stands for the PrerequisiteModules which has
// errors happened during the building process.
class FailedPrerequisiteModules : public PrerequisiteModules {
public:
  ~FailedPrerequisiteModules() override = default;

  // We shouldn't adjust the compilation commands based on
  // FailedPrerequisiteModules.
  void adjustHeaderSearchOptions(HeaderSearchOptions &Options) const override {
  }

  // FailedPrerequisiteModules can never be reused.
  bool
  canReuse(const CompilerInvocation &CI,
           llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem>) const override {
    return false;
  }
};

/// Identifies the content of a module file by its size and modification time
/// (to the nanosecond). Empty when the file cannot be inspected.
std::string moduleFileStamp(PathRef Path) {
  llvm::sys::fs::file_status Status;
  if (llvm::sys::fs::status(Path, Status))
    return "";
  return llvm::formatv("{0}:{1}", Status.getSize(),
                       Status.getLastModificationTime()
                           .time_since_epoch()
                           .count())
      .str();
}

/// Represents a reference to a module file (*.pcm).
class ModuleFile {
protected:
  ModuleFile(StringRef ModuleName, PathRef ModuleFilePath)
      : ModuleName(ModuleName.str()), ModuleFilePath(ModuleFilePath.str()) {}

public:
  ModuleFile() = delete;

  ModuleFile(const ModuleFile &) = delete;
  ModuleFile operator=(const ModuleFile &) = delete;

  // The move constructor is needed for llvm::SmallVector.
  ModuleFile(ModuleFile &&Other)
      : ModuleName(std::move(Other.ModuleName)),
        ModuleFilePath(std::move(Other.ModuleFilePath)) {
    Other.ModuleName.clear();
    Other.ModuleFilePath.clear();
  }

  ModuleFile &operator=(ModuleFile &&Other) {
    if (this == &Other)
      return *this;

    this->~ModuleFile();
    new (this) ModuleFile(std::move(Other));
    return *this;
  }
  virtual ~ModuleFile() = default;

  StringRef getModuleName() const { return ModuleName; }

  StringRef getModuleFilePath() const { return ModuleFilePath; }

  /// Whether the file was written by a build system (it is not ours).
  virtual bool isPrebuilt() const { return false; }

  /// The module files that this one was built against: the modules that its
  /// unit imports and the files of them that were used. A module file refers
  /// to the declarations of the ones it imports by their position in them, so
  /// it can only be read with those same files: when one of them was built
  /// again, this one is built again too.
  /// A module file is identified by its path and by the stamp of its content:
  /// a build system writes a rebuilt module file to the same path, and a file
  /// built against the old one cannot be read with the new one.
  struct Import {
    std::string Name;
    std::string Path;
    std::string Stamp;
  };
  using ImportList = std::vector<Import>;
  const ImportList &getImports() const { return Imports; }

protected:
  std::string ModuleName;
  std::string ModuleFilePath;
  ImportList Imports;
};

/// Represents a prebuilt module file which is not owned by us.
class PrebuiltModuleFile : public ModuleFile {
private:
  // private class to make sure the class can only be constructed by member
  // functions.
  struct CtorTag {};

public:
  PrebuiltModuleFile(StringRef ModuleName, PathRef ModuleFilePath, CtorTag)
      : ModuleFile(ModuleName, ModuleFilePath) {}

  bool isPrebuilt() const override { return true; }

  static std::shared_ptr<PrebuiltModuleFile> make(StringRef ModuleName,
                                                  PathRef ModuleFilePath) {
    return std::make_shared<PrebuiltModuleFile>(ModuleName, ModuleFilePath,
                                                CtorTag{});
  }
};

/// Represents a module file built by us. We're responsible to remove it.
class BuiltModuleFile : public ModuleFile {
private:
  // private class to make sure the class can only be constructed by member
  // functions.
  struct CtorTag {};

public:
  BuiltModuleFile(StringRef ModuleName, PathRef ModuleFilePath,
                  std::shared_ptr<ModuleFilesDirectory> Directory, CtorTag)
      : ModuleFile(ModuleName, ModuleFilePath),
        Directory(std::move(Directory)) {}

  /// \p ModuleFilePath is in a directory of its own in \p Directory.
  static std::shared_ptr<BuiltModuleFile>
  make(StringRef ModuleName, PathRef ModuleFilePath,
       std::shared_ptr<ModuleFilesDirectory> Directory) {
    return std::make_shared<BuiltModuleFile>(ModuleName, ModuleFilePath,
                                             std::move(Directory), CtorTag{});
  }

  void setImports(ImportList List) { Imports = std::move(List); }

  virtual ~BuiltModuleFile() {
    if (!ModuleFilePath.empty() && !DebugModulesBuilder) {
      llvm::sys::fs::remove(ModuleFilePath);
      llvm::sys::fs::remove(llvm::sys::path::parent_path(ModuleFilePath));
    }
  }

private:
  std::shared_ptr<ModuleFilesDirectory> Directory;
};

// ReusablePrerequisiteModules - stands for PrerequisiteModules for which all
// the required modules are built successfully. All the module files
// are owned by the modules builder.
class ReusablePrerequisiteModules : public PrerequisiteModules {
public:
  ReusablePrerequisiteModules() = default;

  ReusablePrerequisiteModules(const ReusablePrerequisiteModules &Other) =
      default;
  ReusablePrerequisiteModules &
  operator=(const ReusablePrerequisiteModules &) = default;
  ReusablePrerequisiteModules(ReusablePrerequisiteModules &&) = delete;
  ReusablePrerequisiteModules
  operator=(ReusablePrerequisiteModules &&) = delete;

  ~ReusablePrerequisiteModules() override = default;

  void adjustHeaderSearchOptions(HeaderSearchOptions &Options) const override {
    // The module files that the compile command names and that cannot be used
    // would make the file fail to load them (a fatal error that ends the
    // parse), where an import that finds no module file is an ordinary error.
    for (const std::string &Name : StaleModuleNames)
      Options.PrebuiltModuleFiles.erase(Name);
    // Appending all built module files.
    for (const auto &RequiredModule : RequiredModules)
      Options.PrebuiltModuleFiles.insert_or_assign(
          RequiredModule->getModuleName().str(),
          RequiredModule->getModuleFilePath().str());
  }

  std::string getAsString() const {
    std::string Result;
    llvm::raw_string_ostream OS(Result);
    for (const auto &MF : RequiredModules) {
      OS << "-fmodule-file=" << MF->getModuleName() << "="
         << MF->getModuleFilePath() << " ";
    }
    return Result;
  }

  bool canReuse(const CompilerInvocation &CI,
                llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem>) const override;

  bool isModuleUnitBuilt(llvm::StringRef ModuleName) const {
    return BuiltModuleNames.contains(ModuleName);
  }

  /// The module file used for \param ModuleName, if there is one.
  std::optional<std::string> getModuleFilePath(llvm::StringRef ModuleName) const {
    for (const auto &MF : RequiredModules)
      if (MF->getModuleName() == ModuleName)
        return MF->getModuleFilePath().str();
    return std::nullopt;
  }

  /// Whether \param ModuleName is provided by a file of the build system.
  bool isModulePrebuilt(llvm::StringRef ModuleName) const {
    for (const auto &MF : RequiredModules)
      if (MF->getModuleName() == ModuleName)
        return MF->isPrebuilt();
    return false;
  }

  /// Whether the module files that \param MF was built against are the ones
  /// in use.
  bool importsUnchanged(const ModuleFile &MF) const {
    for (const auto &Import : MF.getImports()) {
      auto Current = getModuleFilePath(Import.Name);
      if (Current && (*Current != Import.Path ||
                      moduleFileStamp(*Current) != Import.Stamp))
        return false;
    }
    return true;
  }

  void addModuleFile(std::shared_ptr<const ModuleFile> MF) {
    BuiltModuleNames.insert(MF->getModuleName());
    RequiredModules.emplace_back(std::move(MF));
  }

  /// Names of module files in the compile command that must not be used.
  void setStaleModuleNames(std::vector<std::string> Names) {
    StaleModuleNames = std::move(Names);
  }

private:
  llvm::SmallVector<std::shared_ptr<const ModuleFile>, 8> RequiredModules;
  std::vector<std::string> StaleModuleNames;
  // A helper class to speedup the query if a module is built.
  llvm::StringSet<> BuiltModuleNames;
};

// PartialPrerequisiteModules - the module files that could be built when some of
// the required modules could not. They are used so that the file sees what
// exists, but the file is never considered up to date: the next update builds
// the preamble again, which finds a module that exists by then.
class PartialPrerequisiteModules : public PrerequisiteModules {
public:
  explicit PartialPrerequisiteModules(const ReusablePrerequisiteModules &Built)
      : Built(Built) {}

  void adjustHeaderSearchOptions(HeaderSearchOptions &Options) const override {
    Built.adjustHeaderSearchOptions(Options);
  }

  bool canReuse(const CompilerInvocation &CI,
                llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem>) const override {
    return false;
  }

private:
  ReusablePrerequisiteModules Built;
};

// BuildSystemPrerequisiteModules - the module files that the build system gave
// to the compiler (-fmodule-file=) and that were found usable: they exist, the
// compiler can read them and none of their inputs changed. clangd uses them as
// they are (the compile command already names them), but it keeps checking that
// they stay usable, since the build system may rebuild them or the user may edit
// the module units they were built from. A stale or missing module file is not
// trusted: clangd scans the project and builds its own module files then.
class BuildSystemPrerequisiteModules : public PrerequisiteModules {
public:
  /// Name is empty for -fmodule-file=<path>; Path is absolute.
  struct ModuleFileRef {
    std::string Name;
    std::string Path;
  };

  explicit BuildSystemPrerequisiteModules(std::vector<ModuleFileRef> ModuleFiles)
      : ModuleFiles(std::move(ModuleFiles)) {}

  void adjustHeaderSearchOptions(HeaderSearchOptions &Options) const override {
    // The compile command names them already (possibly relative to the working
    // directory); this makes the paths absolute.
    for (const ModuleFileRef &MF : ModuleFiles)
      if (!MF.Name.empty())
        Options.PrebuiltModuleFiles.insert_or_assign(MF.Name, MF.Path);
  }

  bool canReuse(const CompilerInvocation &CI,
                llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> VFS)
      const override;

  const std::vector<ModuleFileRef> &getModuleFiles() const { return ModuleFiles; }

  /// Whether every module in \param Names has a module file here. False if a
  /// module file has no name (-fmodule-file=<path>): what it provides is not
  /// known, so nothing is claimed missing and the caller keeps what the
  /// build system gave.
  bool providesAllOf(llvm::ArrayRef<std::string> Names) const {
    if (llvm::any_of(ModuleFiles,
                     [](const ModuleFileRef &MF) { return MF.Name.empty(); }))
      return true;
    return llvm::all_of(Names, [&](const std::string &Name) {
      return llvm::any_of(ModuleFiles, [&](const ModuleFileRef &MF) {
        return MF.Name == Name;
      });
    });
  }

private:
  std::vector<ModuleFileRef> ModuleFiles;
};

/// \param Read, when given, receives the files the check read: every module
/// file of the graph and the non-system inputs of each.
bool IsModuleFileUpToDate(PathRef ModuleFilePath,
                          const PrerequisiteModules &RequisiteModules,
                          llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> VFS,
                          std::vector<std::string> *Read = nullptr) {
  HeaderSearchOptions HSOpts;
  RequisiteModules.adjustHeaderSearchOptions(HSOpts);
  HSOpts.ForceCheckCXX20ModulesInputFiles = true;
  HSOpts.ValidateASTInputFilesContent = true;

  clang::clangd::IgnoreDiagnostics IgnoreDiags;
  DiagnosticOptions DiagOpts;
  IntrusiveRefCntPtr<DiagnosticsEngine> Diags =
      CompilerInstance::createDiagnostics(*VFS, DiagOpts, &IgnoreDiags,
                                          /*ShouldOwnClient=*/false);

  LangOptions LangOpts;
  LangOpts.SkipODRCheckInGMF = true;

  FileManager FileMgr(FileSystemOptions(), VFS);

  SourceManager SourceMgr(*Diags, FileMgr);

  HeaderSearch HeaderInfo(HSOpts, SourceMgr, *Diags, LangOpts,
                          /*Target=*/nullptr);

  PreprocessorOptions PPOpts;
  TrivialModuleLoader ModuleLoader;
  Preprocessor PP(PPOpts, *Diags, LangOpts, SourceMgr, HeaderInfo,
                  ModuleLoader);

  std::shared_ptr<ModuleCache> ModCache = createCrossProcessModuleCache();
  PCHContainerOperations PCHOperations;
  CodeGenOptions CodeGenOpts;
  // The reader compares the content of the input files with the hashes in the
  // module file only if it is asked to (HSOpts.ValidateASTInputFilesContent
  // alone is not enough): the size and the modification time, which is in
  // seconds, do not tell an edit that keeps the size within the same second.
  ASTReader Reader(PP, *ModCache, /*ASTContext=*/nullptr,
                   PCHOperations.getRawReader(), CodeGenOpts, {},
                   /*isysroot=*/"", DisableValidationForModuleKind::None,
                   /*AllowASTWithCompilerErrors=*/false,
                   /*AllowConfigurationMismatch=*/false,
                   /*ValidateSystemInputs=*/false,
                   /*ForceValidateUserInputs=*/true,
                   /*ValidateASTInputFilesContent=*/true);

  // We don't need any listener here. By default it will use a validator
  // listener.
  Reader.setListener(nullptr);

  if (auto Result = Reader.ReadAST(ModuleFilePath, serialization::MK_MainFile,
                                   SourceLocation(), ASTReader::ARR_None);
      Result != ASTReader::Success) {
    vlog("Module file {0} cannot be read (reader result {1})", ModuleFilePath,
         static_cast<int>(Result));
    return false;
  }

  bool UpToDate = true;
  Reader.getModuleManager().visit([&](serialization::ModuleFile &MF) -> bool {
    if (Read)
      Read->push_back(MF.FileName);
    Reader.visitInputFiles(
        MF, /*IncludeSystem=*/false, /*Complain=*/false,
        [&](const serialization::InputFile &IF, bool isSystem) {
          if (Read && IF.getFile())
            Read->push_back(IF.getFile()->getName().str());
          if (!IF.getFile() || IF.isOutOfDate()) {
            vlog("Module file {0} is out of date: input {1} of {2}",
                 ModuleFilePath,
                 IF.getFile() ? IF.getFile()->getName() : StringRef("<missing>"),
                 MF.FileName);
            UpToDate = false;
          }
        });
    if (!UpToDate || !MF.StandardCXXModule)
      return !UpToDate;
    // A named module records nothing about the module files it imports (no
    // signature, size or time) and refers to their declarations by position,
    // so one that is older than a module file it imports may have been built
    // against another build of it: the build system rebuilt the import and
    // stopped before it rebuilt this one (#543). The reader would then read
    // declarations of the wrong kind and assert. Such a module file is not
    // used; clangd builds the module itself. A build system that leaves an
    // importer alone because the rebuilt import did not change is also caught
    // here, which costs a rebuild but never a wrong read.
    auto Stamp = [&](const serialization::ModuleFile &File)
        -> std::optional<llvm::sys::TimePoint<>> {
      if (auto Status = VFS->status(File.FileName))
        return Status->getLastModificationTime();
      return std::nullopt;
    };
    auto Own = Stamp(MF);
    for (const serialization::ModuleFile *Import : MF.Imports) {
      if (!Import->StandardCXXModule)
        continue;
      auto Imported = Stamp(*Import);
      if (!Own || !Imported || *Imported > *Own) {
        vlog("Module file {0} is out of date: {1} is older than {2}, which "
             "it imports",
             ModuleFilePath, MF.FileName, Import->FileName);
        UpToDate = false;
        break;
      }
    }
    return !UpToDate;
  });
  return UpToDate;
}

bool IsModuleFilesUpToDate(
    llvm::SmallVector<PathRef> ModuleFilePaths,
    const PrerequisiteModules &RequisiteModules,
    llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> VFS) {
  return llvm::all_of(
      ModuleFilePaths, [&RequisiteModules, VFS](auto ModuleFilePath) {
        return IsModuleFileUpToDate(ModuleFilePath, RequisiteModules, VFS);
      });
}

/// Build a module file for module with `ModuleName`. The information of built
/// module file are stored in \param BuiltModuleFiles.
llvm::Expected<std::shared_ptr<BuiltModuleFile>> buildModuleFile(
    llvm::StringRef ModuleName, PathRef ModuleUnitFileName,
    const GlobalCompilationDatabase &CDB, const ThreadsafeFS &TFS,
    const ReusablePrerequisiteModules &BuiltModuleFiles,
    std::shared_ptr<ModuleFilesDirectory> Directory,
    std::optional<tooling::CompileCommand> CommandOverride = std::nullopt) {
  // Try cheap operation earlier to boil-out cheaply if there are problems.
  auto Cmd = CommandOverride ? std::move(CommandOverride)
                             : CDB.getCompileCommand(ModuleUnitFileName);
  if (!Cmd)
    return llvm::createStringError(
        llvm::formatv("No compile command for {0}", ModuleUnitFileName));

  llvm::SmallString<256> ModuleFilesPrefix =
      Directory->createSubdirectory(ModuleUnitFileName);
  // A module that does not compile leaves nothing behind.
  llvm::scope_exit RemovePrefix([&] {
    if (!DebugModulesBuilder)
      llvm::sys::fs::remove_directories(ModuleFilesPrefix);
  });

  Cmd->Output = getModuleFilePath(ModuleName, ModuleFilesPrefix);

  ParseInputs Inputs;
  Inputs.TFS = &TFS;
  Inputs.CompileCommand = std::move(*Cmd);

  IgnoreDiagnostics IgnoreDiags;
  auto CI = buildCompilerInvocation(Inputs, IgnoreDiags);
  if (!CI)
    return llvm::createStringError("Failed to build compiler invocation");

  auto FS = Inputs.TFS->view(Inputs.CompileCommand.Directory);
  auto Buf = FS->getBufferForFile(Inputs.CompileCommand.Filename);
  if (!Buf)
    return llvm::createStringError(
        llvm::formatv("Failed to create buffer for {0} (in {1}): {2}",
                      Inputs.CompileCommand.Filename,
                      Inputs.CompileCommand.Directory,
                      Buf.getError().message()));

  // In clang's driver, we will suppress the check for ODR violation in GMF.
  // See the implementation of RenderModulesOptions in Clang.cpp.
  CI->getLangOpts().SkipODRCheckInGMF = true;

  // Hash the contents of input files and store the hash value to the BMI files.
  // So that we can check if the files are still valid when we want to reuse the
  // BMI files.
  CI->getHeaderSearchOpts().ValidateASTInputFilesContent = true;

  BuiltModuleFiles.adjustHeaderSearchOptions(CI->getHeaderSearchOpts());

  CI->getFrontendOpts().OutputFile = Inputs.CompileCommand.Output;
  auto Clang =
      prepareCompilerInstance(std::move(CI), /*Preamble=*/nullptr,
                              std::move(*Buf), std::move(FS), IgnoreDiags);
  if (!Clang)
    return llvm::createStringError("Failed to prepare compiler instance");

  GenerateReducedModuleInterfaceAction Action;
  Clang->ExecuteAction(Action);

  if (Clang->getDiagnostics().hasErrorOccurred()) {
    std::string Cmds;
    for (const auto &Arg : Inputs.CompileCommand.CommandLine) {
      if (!Cmds.empty())
        Cmds += " ";
      Cmds += Arg;
    }

    clangd::vlog("Failed to compile {0} with command: {1}", ModuleUnitFileName,
                 Cmds);

    std::string BuiltModuleFilesStr = BuiltModuleFiles.getAsString();
    if (!BuiltModuleFilesStr.empty())
      clangd::vlog("The actual used module files built by clangd is {0}",
                   BuiltModuleFilesStr);

    return llvm::createStringError(
        llvm::formatv("Failed to compile {0}. Use '--log=verbose' to view "
                      "detailed failure reasons. It is helpful to use "
                      "'--debug-modules-builder' flag to keep the clangd's "
                      "built module files to reproduce the failure for "
                      "debugging. Remember to remove them after debugging.",
                      ModuleUnitFileName));
  }

  RemovePrefix.release();
  return BuiltModuleFile::make(ModuleName, Inputs.CompileCommand.Output,
                               std::move(Directory));
}

bool ReusablePrerequisiteModules::canReuse(
    const CompilerInvocation &CI,
    llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> VFS) const {
  if (RequiredModules.empty())
    return true;

  llvm::SmallVector<llvm::StringRef> BMIPaths;
  for (auto &MF : RequiredModules)
    BMIPaths.push_back(MF->getModuleFilePath());
  return IsModuleFilesUpToDate(BMIPaths, *this, VFS);
}

bool BuildSystemPrerequisiteModules::canReuse(
    const CompilerInvocation &CI,
    llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> VFS) const {
  // The module files import one another by the paths they were built with,
  // which are relative to the directory of the build system; the absolute paths
  // that the compile command names for them are used instead.
  return llvm::all_of(ModuleFiles, [&](const ModuleFileRef &MF) {
    return IsModuleFileUpToDate(MF.Path, *this, VFS);
  });
}

/// The module files that the compile command of \param Cmd asks for with
/// -fmodule-file=, if every one of them is usable. Returns null if there is
/// none or if one of them is not usable.
std::unique_ptr<BuildSystemPrerequisiteModules>
getUsableBuildSystemModules(const tooling::CompileCommand &Cmd,
                            const ThreadsafeFS &TFS) {
  ParseInputs Inputs;
  Inputs.TFS = &TFS;
  Inputs.CompileCommand = Cmd;
  IgnoreDiagnostics IgnoreDiags;
  auto CI = buildCompilerInvocation(Inputs, IgnoreDiags);
  if (!CI)
    return nullptr;

  std::vector<BuildSystemPrerequisiteModules::ModuleFileRef> Paths;
  auto Add = [&](llvm::StringRef Name, llvm::StringRef Path) {
    llvm::SmallString<256> Abs(Path);
    llvm::sys::path::make_absolute(Cmd.Directory, Abs);
    llvm::sys::path::remove_dots(Abs, /*remove_dot_dot=*/true);
    Paths.push_back({Name.str(), std::string(Abs)});
  };
  for (const auto &[Name, Path] : CI->getHeaderSearchOpts().PrebuiltModuleFiles)
    Add(Name, Path);
  for (const std::string &Path : CI->getFrontendOpts().ModuleFiles)
    Add("", Path);
  if (Paths.empty())
    return nullptr;

  auto Result = std::make_unique<BuildSystemPrerequisiteModules>(std::move(Paths));
  if (!Result->canReuse(*CI, TFS.view(Cmd.Directory))) {
    log("The module files that the build system gave for {0} are missing or "
        "out of date; clangd builds its own",
        Cmd.Filename);
    return nullptr;
  }
  return Result;
}

/// The names of the module files in the compile command of \param Cmd that are
/// not usable (see getUsableBuildSystemModules).
std::vector<std::string>
getUnusableBuildSystemModuleNames(const tooling::CompileCommand &Cmd,
                                  const ThreadsafeFS &TFS) {
  ParseInputs Inputs;
  Inputs.TFS = &TFS;
  Inputs.CompileCommand = Cmd;
  IgnoreDiagnostics IgnoreDiags;
  auto CI = buildCompilerInvocation(Inputs, IgnoreDiags);
  std::vector<std::string> Names;
  if (!CI)
    return Names;
  std::vector<BuildSystemPrerequisiteModules::ModuleFileRef> Refs;
  for (const auto &[Name, Path] : CI->getHeaderSearchOpts().PrebuiltModuleFiles) {
    llvm::SmallString<256> Abs(Path);
    llvm::sys::path::make_absolute(Cmd.Directory, Abs);
    llvm::sys::path::remove_dots(Abs, /*remove_dot_dot=*/true);
    Refs.push_back({Name, std::string(Abs)});
  }
  BuildSystemPrerequisiteModules All(Refs);
  for (const auto &Ref : Refs)
    if (!IsModuleFileUpToDate(Ref.Path, All, TFS.view(Cmd.Directory)))
      Names.push_back(Ref.Name);
  return Names;
}

class ModuleFileCache {
public:
  ModuleFileCache(const GlobalCompilationDatabase &CDB) : CDB(CDB) {}
  const GlobalCompilationDatabase &getCDB() const { return CDB; }

  std::shared_ptr<const ModuleFile> getModule(StringRef ModuleName);

  void add(StringRef ModuleName, std::shared_ptr<const ModuleFile> ModuleFile) {
    std::lock_guard<std::mutex> Lock(ModuleFilesMutex);

    ModuleFiles[ModuleName] = ModuleFile;
  }

  void remove(StringRef ModuleName);

private:
  const GlobalCompilationDatabase &CDB;

  llvm::StringMap<std::weak_ptr<const ModuleFile>> ModuleFiles;
  // Mutex to guard accesses to ModuleFiles.
  std::mutex ModuleFilesMutex;
};

std::shared_ptr<const ModuleFile>
ModuleFileCache::getModule(StringRef ModuleName) {
  std::lock_guard<std::mutex> Lock(ModuleFilesMutex);

  auto Iter = ModuleFiles.find(ModuleName);
  if (Iter == ModuleFiles.end())
    return nullptr;

  if (auto Res = Iter->second.lock())
    return Res;

  ModuleFiles.erase(Iter);
  return nullptr;
}

void ModuleFileCache::remove(StringRef ModuleName) {
  std::lock_guard<std::mutex> Lock(ModuleFilesMutex);

  ModuleFiles.erase(ModuleName);
}

class ModuleNameToSourceCache {
public:
  std::string getSourceForModuleName(llvm::StringRef ModuleName) {
    std::lock_guard<std::mutex> Lock(CacheMutex);
    auto Iter = ModuleNameToSourceCache.find(ModuleName);
    if (Iter != ModuleNameToSourceCache.end())
      return Iter->second;
    return "";
  }

  void addEntry(llvm::StringRef ModuleName, PathRef Source) {
    std::lock_guard<std::mutex> Lock(CacheMutex);
    ModuleNameToSourceCache[ModuleName] = Source.str();
  }

  void eraseEntry(llvm::StringRef ModuleName) {
    std::lock_guard<std::mutex> Lock(CacheMutex);
    ModuleNameToSourceCache.erase(ModuleName);
  }

private:
  std::mutex CacheMutex;
  llvm::StringMap<std::string> ModuleNameToSourceCache;
};

class CachingProjectModules : public ProjectModules {
public:
  CachingProjectModules(std::unique_ptr<ProjectModules> MDB,
                        ModuleNameToSourceCache &Cache)
      : MDB(std::move(MDB)), Cache(Cache) {
    assert(this->MDB && "CachingProjectModules should only be created with a "
                        "valid underlying ProjectModules");
  }

  std::vector<std::string> getRequiredModules(PathRef File) override {
    return MDB->getRequiredModules(File);
  }

  std::string getModuleNameForSource(PathRef File) override {
    return MDB->getModuleNameForSource(File);
  }

  std::optional<tooling::CompileCommand>
  getCompileCommandForSource(PathRef File) override {
    return MDB->getCompileCommandForSource(File);
  }

  std::string getSourceForModuleName(llvm::StringRef ModuleName,
                                     PathRef RequiredSrcFile) override {
    // The command to build a module of the standard library comes from the
    // unit that imports it (see ProjectModules): another importer, another
    // command, so the answer of an earlier request is not reused.
    if (ModuleName == "std" || ModuleName == "std.compat")
      return MDB->getSourceForModuleName(ModuleName, RequiredSrcFile);

    std::string CachedResult = Cache.getSourceForModuleName(ModuleName);

    // Verify Cached Result by seeing if the source declaring the same module
    // as we query.
    if (!CachedResult.empty()) {
      std::string ModuleNameOfCachedSource =
          MDB->getModuleNameForSource(CachedResult);
      if (ModuleNameOfCachedSource == ModuleName)
        return CachedResult;

      // Cached Result is invalid. Clear it.
      Cache.eraseEntry(ModuleName);
    }

    auto Result = MDB->getSourceForModuleName(ModuleName, RequiredSrcFile);
    Cache.addEntry(ModuleName, Result);

    return Result;
  }

  // Not cached: the files that declare a module can change with any scan.
  std::vector<std::string>
  getSourcesForModuleName(llvm::StringRef ModuleName,
                          PathRef RequiredSrcFile) override {
    return MDB->getSourcesForModuleName(ModuleName, RequiredSrcFile);
  }

private:
  std::unique_ptr<ProjectModules> MDB;
  ModuleNameToSourceCache &Cache;
};

/// Collect the directly and indirectly required module names for \param
/// ModuleName in topological order. The \param ModuleName is guaranteed to
/// be the last element in \param ModuleNames.
llvm::SmallVector<std::string> getAllRequiredModules(PathRef RequiredSource,
                                                     CachingProjectModules &MDB,
                                                     StringRef ModuleName) {
  llvm::SmallVector<std::string> ModuleNames;
  llvm::StringSet<> ModuleNamesSet;

  auto VisitDeps = [&](StringRef ModuleName, auto Visitor) -> void {
    ModuleNamesSet.insert(ModuleName);

    for (StringRef RequiredModuleName : MDB.getRequiredModules(
             MDB.getSourceForModuleName(ModuleName, RequiredSource)))
      if (ModuleNamesSet.insert(RequiredModuleName).second)
        Visitor(RequiredModuleName, Visitor);

    ModuleNames.push_back(ModuleName.str());
  };
  VisitDeps(ModuleName, VisitDeps);

  return ModuleNames;
}

} // namespace

class ModulesBuilder::ModulesBuilderImpl {
public:
  ModulesBuilderImpl(const GlobalCompilationDatabase &CDB,
                     std::shared_ptr<ModulesActivity> Activity)
      : Cache(CDB), Activity(std::move(Activity)) {}

  ModuleNameToSourceCache &getProjectModulesCache() {
    return ProjectModulesCache;
  }
  const GlobalCompilationDatabase &getCDB() const { return Cache.getCDB(); }

  /// The directory for the module files, which is kept from the first module
  /// file that is built.
  std::shared_ptr<ModuleFilesDirectory> getDirectory() {
    std::lock_guard<std::mutex> Lock(DirectoryMutex);
    if (!Directory)
      Directory = ModuleFilesDirectory::get();
    return Directory;
  }

  llvm::Error
  getOrBuildModuleFile(PathRef RequiredSource, StringRef ModuleName,
                       const ThreadsafeFS &TFS, CachingProjectModules &MDB,
                       ReusablePrerequisiteModules &BuiltModuleFiles);

private:
  /// Try to get prebuilt module files from the compilation database.
  void getPrebuiltModuleFile(StringRef ModuleName, PathRef ModuleUnitFileName,
                             CachingProjectModules &MDB,
                             const ThreadsafeFS &TFS,
                             ReusablePrerequisiteModules &BuiltModuleFiles);

  ModuleFileCache Cache;
  ModuleNameToSourceCache ProjectModulesCache;
  std::shared_ptr<ModulesActivity> Activity;
  std::mutex DirectoryMutex;
  std::shared_ptr<ModuleFilesDirectory> Directory;
};

void ModulesBuilder::ModulesBuilderImpl::getPrebuiltModuleFile(
    StringRef ModuleName, PathRef ModuleUnitFileName, CachingProjectModules &MDB,
    const ThreadsafeFS &TFS, ReusablePrerequisiteModules &BuiltModuleFiles) {
  auto Cmd = getCDB().getCompileCommand(ModuleUnitFileName);
  if (!Cmd)
    return;

  ParseInputs Inputs;
  Inputs.TFS = &TFS;
  Inputs.CompileCommand = std::move(*Cmd);

  IgnoreDiagnostics IgnoreDiags;
  auto CI = buildCompilerInvocation(Inputs, IgnoreDiags);
  if (!CI)
    return;

  // We don't need to check if the module files are in ModuleCache or adding
  // them to the module cache. As even if the module files are in the module
  // cache, we still need to validate them. And it looks not helpful to add them
  // to the module cache, since we may always try to get the prebuilt module
  // files before building the module files by ourselves.
  // A module file refers to the declarations of the modules it imports by
  // position, and the build system wrote it against its own files of them: it
  // is used only together with all of them. One that imports a module that we
  // build ourselves (std, when the build system's file is not usable) would be
  // read against another build of it. The files are taken in the order of
  // their imports.
  llvm::SmallString<256> Directory(Inputs.CompileCommand.Directory);
  bool Progress = true;
  while (Progress) {
    Progress = false;
    for (auto &[Name, ModuleFilePath] :
         CI->getHeaderSearchOpts().PrebuiltModuleFiles) {
      if (BuiltModuleFiles.isModuleUnitBuilt(Name))
        continue;
      std::string Source = MDB.getSourceForModuleName(Name, ModuleUnitFileName);
      bool ImportsAreUsable = true;
      if (!Source.empty())
        for (const std::string &Imported : MDB.getRequiredModules(Source))
          if (!BuiltModuleFiles.isModulePrebuilt(Imported))
            ImportsAreUsable = false;
      if (!ImportsAreUsable)
        continue;

      llvm::SmallString<256> AbsoluteModuleFilePath(ModuleFilePath);
      llvm::sys::path::make_absolute(Directory, AbsoluteModuleFilePath);
      if (IsModuleFileUpToDate(AbsoluteModuleFilePath, BuiltModuleFiles,
                               TFS.view(Inputs.CompileCommand.Directory))) {
        log("Reusing prebuilt module file {0} of module {1} for {2}",
            ModuleFilePath, Name, ModuleUnitFileName);
        BuiltModuleFiles.addModuleFile(
            PrebuiltModuleFile::make(Name, AbsoluteModuleFilePath));
        Progress = true;
      }
    }
  }}

llvm::Error ModulesBuilder::ModulesBuilderImpl::getOrBuildModuleFile(
    PathRef RequiredSource, StringRef ModuleName, const ThreadsafeFS &TFS,
    CachingProjectModules &MDB, ReusablePrerequisiteModules &BuiltModuleFiles) {
  if (BuiltModuleFiles.isModuleUnitBuilt(ModuleName))
    return llvm::Error::success();

  std::string ModuleUnitFileName =
      MDB.getSourceForModuleName(ModuleName, RequiredSource);
  /// It is possible that we're meeting third party modules (modules whose
  /// source are not in the project. e.g, the std module may be a third-party
  /// module for most project) or something wrong with the implementation of
  /// ProjectModules.
  /// FIXME: How should we treat third party modules here? If we want to ignore
  /// third party modules, we should return true instead of false here.
  /// Currently we simply bail out.
  if (ModuleUnitFileName.empty())
    return llvm::createStringError(
        llvm::formatv("Don't get the module unit for module {0}", ModuleName));

  /// Try to get prebuilt module files from the compilation database first. This
  /// helps to avoid building the module files that are already built by the
  /// compiler.
  getPrebuiltModuleFile(ModuleName, ModuleUnitFileName, MDB, TFS,
                        BuiltModuleFiles);

  // Get Required modules in topological order.
  auto ReqModuleNames = getAllRequiredModules(RequiredSource, MDB, ModuleName);
  // The modules that are reused are completed at once; the progress shows the
  // ones that are built (what a user waits for).
  ModulesActivity::Batch Progress(
      Activity.get(), ModulesActivity::Phase::Building,
      llvm::count_if(ReqModuleNames, [&](llvm::StringRef Name) {
        return !BuiltModuleFiles.isModuleUnitBuilt(Name);
      }));
  for (llvm::StringRef ReqModuleName : ReqModuleNames) {
    if (BuiltModuleFiles.isModuleUnitBuilt(ReqModuleName))
      continue;

    // A module of the standard library is built with the flags of the unit
    // that imports it, so the BMI of one importer is not the one of another
    // with other flags (two targets of a project): its cache entry is named by
    // the configuration it was built for.
    const bool IsStdModule = ReqModuleName == "std" || ReqModuleName == "std.compat";
    std::string ReqFileName;
    std::optional<tooling::CompileCommand> ReqCmd;
    std::string CacheKey = ReqModuleName.str();
    if (IsStdModule) {
      ReqFileName = MDB.getSourceForModuleName(ReqModuleName, RequiredSource);
      if (!ReqFileName.empty()) {
        ReqCmd = MDB.getCompileCommandForSource(ReqFileName);
        if (ReqCmd) {
          std::string Joined;
          for (const std::string &Arg : ReqCmd->CommandLine)
            Joined += Arg + '\n';
          CacheKey += llvm::formatv("@{0:x}", llvm::xxh3_64bits(Joined)).str();
        }
      }
    }

    if (auto Cached = Cache.getModule(CacheKey)) {
      if (BuiltModuleFiles.importsUnchanged(*Cached) &&
          IsModuleFileUpToDate(Cached->getModuleFilePath(), BuiltModuleFiles,
                               TFS.view(std::nullopt))) {
        log("Reusing module {0} from {1}", ReqModuleName,
            Cached->getModuleFilePath());
        BuiltModuleFiles.addModuleFile(std::move(Cached));
        Progress.done();
        continue;
      }
      Cache.remove(CacheKey);
    }

    if (!IsStdModule)
      ReqFileName = MDB.getSourceForModuleName(ReqModuleName, RequiredSource);
    // A required module whose unit cannot be found (a third-party module such
    // as std when its interface is not in the database or its toolchain was
    // removed) cannot be built; there is no source to ask a command for.
    if (ReqFileName.empty())
      return llvm::createStringError(llvm::formatv(
          "Don't get the module unit for module {0}", ReqModuleName));
    Progress.begin(ReqModuleName);
    llvm::Expected<std::shared_ptr<BuiltModuleFile>> MF = buildModuleFile(
        ReqModuleName, ReqFileName, getCDB(), TFS, BuiltModuleFiles,
        getDirectory(),
        IsStdModule ? std::move(ReqCmd)
                    : MDB.getCompileCommandForSource(ReqFileName));
    if (llvm::Error Err = MF.takeError())
      return Err;

    {
      // The module files it was built against (see ModuleFile::getImports).
      ModuleFile::ImportList Imports;
      for (llvm::StringRef Imported : MDB.getRequiredModules(ReqFileName))
        if (auto Path = BuiltModuleFiles.getModuleFilePath(Imported))
          Imports.push_back(
              {Imported.str(), *Path, moduleFileStamp(*Path)});
      (*MF)->setImports(std::move(Imports));
    }

    log("Built module {0} to {1}", ReqModuleName, (*MF)->getModuleFilePath());
    Cache.add(CacheKey, *MF);
    BuiltModuleFiles.addModuleFile(std::move(*MF));
    Progress.done();
  }

  return llvm::Error::success();
}

std::unique_ptr<PrerequisiteModules>
ModulesBuilder::buildPrerequisiteModulesFor(PathRef File,
                                            const ThreadsafeFS &TFS) {
  // Build systems may provide all module mappings directly. In that case the
  // compiler invocation already knows which BMIs to use, and rebuilding them
  // after globally scanning the project is both redundant and expensive. They
  // are only used while they are usable: a module file that is missing, was
  // written by another version of the compiler or is older than its sources
  // sends us down the scanning path below.
  std::vector<std::string> StaleModuleNames;
  std::unique_ptr<BuildSystemPrerequisiteModules> Provided;
  if (auto Cmd = Impl->getCDB().getCompileCommand(File)) {
    if (llvm::any_of(Cmd->CommandLine, [](llvm::StringRef Arg) {
          return Arg.starts_with("-fmodule-file=");
        })) {
      Provided = getUsableBuildSystemModules(*Cmd, TFS);
      if (!Provided)
        StaleModuleNames = getUnusableBuildSystemModuleNames(*Cmd, TFS);
    }
  }

  std::unique_ptr<ProjectModules> MDB = Impl->getCDB().getProjectModules(File);
  if (!MDB) {
    if (Provided)
      return Provided;
    elog("Failed to get Project Modules information for {0}", File);
    return std::make_unique<FailedPrerequisiteModules>();
  }
  MDB->setFileSystem(TFS);
  CachingProjectModules CachedMDB(std::move(MDB),
                                  Impl->getProjectModulesCache());

  std::vector<std::string> RequiredModuleNames =
      CachedMDB.getRequiredModules(File);
  // The module files of the build system are used for the modules it knows.
  // A file that imports a module it does not provide (a module unit that was
  // created or renamed after the build system last ran) gets that module from
  // the project's sources, which are looked up here: the shortcut above does
  // not see an import that the build system never heard of.
  if (Provided && Provided->providesAllOf(RequiredModuleNames))
    return Provided;
  if (RequiredModuleNames.empty()) {
    auto None = std::make_unique<ReusablePrerequisiteModules>();
    None->setStaleModuleNames(std::move(StaleModuleNames));
    return None;
  }

  auto RequiredModules = std::make_unique<ReusablePrerequisiteModules>();
  RequiredModules->setStaleModuleNames(std::move(StaleModuleNames));
  if (Provided)
    for (const auto &MF : Provided->getModuleFiles())
      if (!MF.Name.empty())
        RequiredModules->addModuleFile(PrebuiltModuleFile::make(MF.Name, MF.Path));
  bool AllBuilt = true;
  for (llvm::StringRef RequiredModuleName : RequiredModuleNames) {
    // A module that cannot be built does not stop the others: the file still
    // gets the module files that exist, and the diagnostics point at the
    // modules that are really missing.
    if (llvm::Error Err = Impl->getOrBuildModuleFile(
            File, RequiredModuleName, TFS, CachedMDB, *RequiredModules.get())) {
      elog("Failed to build module {0}; due to {1}", RequiredModuleName,
           toString(std::move(Err)));
      AllBuilt = false;
    }
  }

  if (!AllBuilt)
    return std::make_unique<PartialPrerequisiteModules>(*RequiredModules);
  return std::move(RequiredModules);
}

ModulesBuilder::KnownModules
ModulesBuilder::getKnownModules(PathRef File, const ThreadsafeFS &TFS) {
  KnownModules Result;
  std::set<std::string> Names;

  // What the build system gives the compile command (CMake lists every module
  // of the targets as -fmodule-file=<name>=<path>).
  if (auto Cmd = Impl->getCDB().getCompileCommand(File)) {
    ParseInputs Inputs;
    Inputs.TFS = &TFS;
    Inputs.CompileCommand = std::move(*Cmd);
    IgnoreDiagnostics IgnoreDiags;
    if (auto CI = buildCompilerInvocation(Inputs, IgnoreDiags))
      for (const auto &[Name, Path] : CI->getHeaderSearchOpts().PrebuiltModuleFiles)
        Names.insert(Name);
  }

  if (std::unique_ptr<ProjectModules> MDB = Impl->getCDB().getProjectModules(File)) {
    MDB->setFileSystem(TFS);
    Result.OwnModule = MDB->getModuleNameForSource(File);
    // The units of the database are scanned only if the build system did not
    // name its modules: a project of many files is not scanned for a
    // completion that the names of the build system answer.
    for (std::string &Name : MDB->getKnownModuleNames(File, Names.empty()))
      Names.insert(std::move(Name));
  }
  Result.Names.assign(Names.begin(), Names.end());
  return Result;
}

namespace {
/// The module files found usable by commandModuleFilesAreUsable, with the size
/// and modification time of every file their check read. The background index
/// checks the same module files for every file of a project: without this, each
/// file read every module file it names and hashed their sources again. Only
/// usable verdicts are kept: a module file that was not usable is checked
/// again, since what made it so may be a file the check did not get to read.
class UsableModuleFileCache {
public:
  /// Whether \param Key was found usable and none of the files read since
  /// changed.
  bool lookup(llvm::StringRef Key, llvm::vfs::FileSystem &FS) {
    std::vector<std::pair<std::string, std::string>> Stamps;
    {
      std::lock_guard<std::mutex> Lock(Mutex);
      auto It = Entries.find(Key);
      if (It == Entries.end())
        return false;
      Stamps = It->second;
    }
    return llvm::all_of(Stamps, [&](const auto &Stamp) {
      return stamp(Stamp.first, FS) == Stamp.second;
    });
  }

  void add(llvm::StringRef Key, llvm::ArrayRef<std::string> Read,
           llvm::vfs::FileSystem &FS) {
    std::vector<std::pair<std::string, std::string>> Stamps;
    for (const std::string &Path : Read) {
      std::string Stamp = stamp(Path, FS);
      if (Stamp.empty())
        return;
      Stamps.emplace_back(Path, std::move(Stamp));
    }
    std::lock_guard<std::mutex> Lock(Mutex);
    Entries[Key] = std::move(Stamps);
  }

private:
  static std::string stamp(llvm::StringRef Path, llvm::vfs::FileSystem &FS) {
    auto Status = FS.status(Path);
    if (!Status)
      return "";
    return llvm::formatv(
               "{0}:{1}", Status->getSize(),
               Status->getLastModificationTime().time_since_epoch().count())
        .str();
  }

  std::mutex Mutex;
  llvm::StringMap<std::vector<std::pair<std::string, std::string>>> Entries;
};
} // namespace

bool ModulesBuilder::commandModuleFilesAreUsable(
    const tooling::CompileCommand &Cmd, const ThreadsafeFS &TFS) {
  if (llvm::none_of(Cmd.CommandLine, [](llvm::StringRef Arg) {
        return Arg.starts_with("-fmodule-file=");
      }))
    return true;
  ParseInputs Inputs;
  Inputs.TFS = &TFS;
  Inputs.CompileCommand = Cmd;
  IgnoreDiagnostics IgnoreDiags;
  auto CI = buildCompilerInvocation(Inputs, IgnoreDiags);
  if (!CI)
    return false;
  std::vector<BuildSystemPrerequisiteModules::ModuleFileRef> Refs;
  auto Add = [&](llvm::StringRef Name, llvm::StringRef Path) {
    llvm::SmallString<256> Abs(Path);
    llvm::sys::path::make_absolute(Cmd.Directory, Abs);
    llvm::sys::path::remove_dots(Abs, /*remove_dot_dot=*/true);
    Refs.push_back({Name.str(), std::string(Abs)});
  };
  for (const auto &[Name, Path] : CI->getHeaderSearchOpts().PrebuiltModuleFiles)
    Add(Name, Path);
  for (const std::string &Path : CI->getFrontendOpts().ModuleFiles)
    Add("", Path);

  // A module file is read with the others as the imports it names, so its
  // verdict holds for this set of module files only.
  std::vector<std::string> Mapping;
  for (const auto &Ref : Refs)
    Mapping.push_back(Ref.Name + "=" + Ref.Path);
  llvm::sort(Mapping);
  std::string Set = llvm::join(Mapping, "\n");

  static UsableModuleFileCache Cache;
  BuildSystemPrerequisiteModules All(Refs);
  auto VFS = TFS.view(Cmd.Directory);
  for (const auto &Ref : Refs) {
    std::string Key = Ref.Path + "\n" + Set;
    if (Cache.lookup(Key, *VFS))
      continue;
    std::vector<std::string> Read{Ref.Path};
    if (!IsModuleFileUpToDate(Ref.Path, All, VFS, &Read))
      return false;
    Cache.add(Key, Read, *VFS);
  }
  return true;
}

ModulesBuilder::ModulesBuilder(const GlobalCompilationDatabase &CDB,
                               std::shared_ptr<ModulesActivity> Activity) {
  ModuleFilesDirectory::removeAbandoned();
  Impl = std::make_unique<ModulesBuilderImpl>(CDB, std::move(Activity));
}

ModulesBuilder::~ModulesBuilder() {}

} // namespace clangd
} // namespace clang

namespace clang {
namespace clangd {
std::vector<std::string>
ModulesBuilder::locateModuleUnits(PathRef File, llvm::StringRef ModuleName,
                                  const ThreadsafeFS &TFS) {
  std::unique_ptr<ProjectModules> MDB = Impl->getCDB().getProjectModules(File);
  if (!MDB)
    return {};
  MDB->setFileSystem(TFS);
  std::vector<std::string> Units = MDB->getSourcesForModuleName(ModuleName, File);
  // A compilation database may list a file relative to the directory of its
  // command.
  if (auto Cmd = Impl->getCDB().getCompileCommand(File))
    for (std::string &Unit : Units)
      if (!llvm::sys::path::is_absolute(Unit)) {
        llvm::SmallString<256> Absolute(Cmd->Directory);
        llvm::sys::path::append(Absolute, Unit);
        llvm::sys::path::remove_dots(Absolute, /*remove_dot_dot=*/true);
        Unit = std::string(Absolute);
      }
  // The same file named by a relative and an absolute path is one file.
  std::vector<std::string> Distinct;
  for (std::string &Unit : Units)
    if (!llvm::is_contained(Distinct, Unit))
      Distinct.push_back(std::move(Unit));
  return Distinct;
}

std::vector<std::string>
ModulesBuilder::getProjectSourceFiles(PathRef File, const ThreadsafeFS &TFS) {
  if (std::unique_ptr<ProjectModules> MDB = Impl->getCDB().getProjectModules(File)) {
    MDB->setFileSystem(TFS);
    return MDB->getSourceFiles();
  }
  return {};
}

std::vector<std::string>
ModulesBuilder::getProjectSourceDirectories(PathRef File,
                                            const ThreadsafeFS &TFS) {
  if (std::unique_ptr<ProjectModules> MDB = Impl->getCDB().getProjectModules(File)) {
    MDB->setFileSystem(TFS);
    return MDB->getSourceDirectories();
  }
  return {};
}
} // namespace clangd
} // namespace clang
