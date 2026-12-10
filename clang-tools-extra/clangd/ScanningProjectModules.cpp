//===------------------ ProjectModules.h -------------------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ModulesActivity.h"
#include "ProjectModules.h"
#include "ScanningProjectModules.h"
#include "support/Logger.h"
#include "clang/DependencyScanning/DependencyScanningService.h"
#include "clang/Tooling/DependencyScanningTool.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/JSON.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Program.h"
#include "llvm/Support/Regex.h"
#include "llvm/Support/VirtualFileSystem.h"
#include <chrono>
#include <deque>
#include <thread>
#include <mutex>
#include <optional>
#include <set>

namespace clang::clangd {

/// What the scans of one compilation database found, kept across requests. An
/// entry for a file is used while the file (its size and modification time) and
/// the command it is scanned with stay the same; everything else is rescanned.
class ModuleScanCache {
public:
  struct FileScan {
    llvm::sys::TimePoint<> ModificationTime;
    uint64_t Size = 0;
    size_t CommandHash = 0;
    bool Succeeded = false;
    std::optional<std::string> ModuleName;
    std::vector<std::string> RequiredModules;
  };

  std::mutex Mu;
  llvm::StringMap<FileScan> Files;
  // Map module name to source file path.
  llvm::StringMap<std::string> ModuleNameToSource;
  // Commands for module units that are not in the compilation database.
  llvm::StringMap<tooling::CompileCommand> ExtraCommands;
  // When the directories of the project were last searched for module units
  // that the database does not list.
  std::optional<std::chrono::steady_clock::time_point> LastDiscovery;
  // The module units that the last search found, which the database does not
  // list.
  std::vector<std::string> UnlistedFiles;
  // The directories of the files that asked for a module: searched first.
  std::set<std::string> ImporterDirectories;
  // Told about the scans that take time (see ModulesActivity).
  std::shared_ptr<ModulesActivity> Activity;
  // The driver of the toolchain to look for the modules of libc++ in after the
  // toolchain of the command and the one of clangd (see
  // fallbackToolchainDriver()).
  std::string FallbackDriver;
};

std::shared_ptr<ModuleScanCache>
createModuleScanCache(std::shared_ptr<ModulesActivity> Activity,
                      std::string FallbackDriver) {
  auto Cache = std::make_shared<ModuleScanCache>();
  Cache->Activity = std::move(Activity);
  Cache->FallbackDriver = std::move(FallbackDriver);
  return Cache;
}

namespace {
/// A file system whose files hand out buffers that own their text. The buffer
/// of a file of an in-memory file system (the unsaved text of the editor) is a
/// view into that file system, and the scanner keeps what it read for longer
/// than the file system lives.
class OwningBufferFS : public llvm::vfs::ProxyFileSystem {
  class File : public llvm::vfs::File {
  public:
    File(std::unique_ptr<llvm::vfs::File> Underlying)
        : Underlying(std::move(Underlying)) {}
    llvm::ErrorOr<llvm::vfs::Status> status() override {
      return Underlying->status();
    }
    llvm::ErrorOr<std::string> getName() override {
      return Underlying->getName();
    }
    llvm::ErrorOr<std::unique_ptr<llvm::MemoryBuffer>>
    getBuffer(const llvm::Twine &Name, int64_t FileSize,
              bool RequiresNullTerminator, bool IsVolatile) override {
      auto Buffer = Underlying->getBuffer(Name, FileSize, RequiresNullTerminator,
                                          IsVolatile);
      if (!Buffer)
        return Buffer;
      return llvm::MemoryBuffer::getMemBufferCopy(
          (*Buffer)->getBuffer(), (*Buffer)->getBufferIdentifier());
    }
    std::error_code close() override { return Underlying->close(); }

  private:
    std::unique_ptr<llvm::vfs::File> Underlying;
  };

public:
  explicit OwningBufferFS(llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> FS)
      : ProxyFileSystem(std::move(FS)) {}

  llvm::ErrorOr<std::unique_ptr<llvm::vfs::File>>
  openFileForRead(const llvm::Twine &Path) override {
    auto Opened = ProxyFileSystem::openFileForRead(Path);
    if (!Opened)
      return Opened;
    return std::unique_ptr<llvm::vfs::File>(new File(std::move(*Opened)));
  }
};
} // namespace

/// The flags that select the libc++ that is installed below \param BinDir's
/// parent ("<BinDir>/../include/<triple>/c++/v1" with its __config_site, and
/// "<BinDir>/../include/c++/v1"); none if there is no libc++.
std::vector<std::string> libcxxFlagsOfToolchain(llvm::StringRef BinDir) {
  llvm::SmallString<256> Include(BinDir);
  llvm::sys::path::append(Include, "..", "include");
  llvm::sys::path::remove_dots(Include, /*remove_dot_dot=*/true);
  llvm::SmallVector<std::string, 4> Dirs;
  std::error_code IncludeEC;
  for (llvm::sys::fs::directory_iterator It(Include, IncludeEC), End;
       !IncludeEC && It != End; It.increment(IncludeEC)) {
    llvm::SmallString<256> Triple(It->path());
    llvm::sys::path::append(Triple, "c++", "v1");
    if (llvm::sys::fs::exists(Triple))
      Dirs.push_back(std::string(Triple)); // has __config_site
  }
  llvm::SmallString<256> Generic(Include);
  llvm::sys::path::append(Generic, "c++", "v1");
  if (llvm::sys::fs::exists(Generic))
    Dirs.push_back(std::string(Generic));
  std::vector<std::string> Flags;
  if (!Dirs.empty()) {
    Flags.push_back("-stdlib=libc++");
    Flags.push_back("-nostdinc++");
    for (const std::string &D : Dirs) {
      Flags.push_back("-isystem");
      Flags.push_back(D);
    }
  }
  return Flags;
}

std::vector<std::string> ownLibcxxFlags() {
  static const std::vector<std::string> Flags = [] {
    std::string Self = llvm::sys::fs::getMainExecutable(nullptr, nullptr);
    if (Self.empty())
      return std::vector<std::string>();
    return libcxxFlagsOfToolchain(llvm::sys::path::parent_path(Self));
  }();
  return Flags;
}

namespace {
/// Whether the toolchain whose driver is in \param BinDir has the manifest of
/// the modules of libc++ (lib/libc++.modules.json or lib/<triple>/...).
bool hasLibcxxModules(llvm::StringRef BinDir) {
  llvm::SmallString<256> LibDir(BinDir);
  llvm::sys::path::append(LibDir, "..", "lib");
  llvm::sys::path::remove_dots(LibDir, /*remove_dot_dot=*/true);
  llvm::SmallString<256> Direct(LibDir);
  llvm::sys::path::append(Direct, "libc++.modules.json");
  if (llvm::sys::fs::exists(Direct))
    return true;
  std::error_code EC;
  for (llvm::sys::fs::directory_iterator It(LibDir, EC), End; !EC && It != End;
       It.increment(EC)) {
    llvm::SmallString<256> InTriple(It->path());
    llvm::sys::path::append(InTriple, "libc++.modules.json");
    if (llvm::sys::fs::exists(InTriple))
      return true;
  }
  return false;
}
} // namespace

std::string fallbackToolchainDriver(llvm::ArrayRef<std::string> QueryDrivers) {
  std::string Self = llvm::sys::fs::getMainExecutable(nullptr, nullptr);
  if (!Self.empty() && hasLibcxxModules(llvm::sys::path::parent_path(Self)))
    return {};
  for (const std::string &Driver : QueryDrivers) {
    // A glob names no single toolchain.
    if (Driver.find_first_of("*?[{") != std::string::npos ||
        !llvm::sys::path::is_absolute(Driver) ||
        !llvm::sys::fs::can_execute(Driver))
      continue;
    if (hasLibcxxModules(llvm::sys::path::parent_path(Driver)))
      return Driver;
  }
  return {};
}

namespace {

/// Find the module unit of a module of the standard library (std, std.compat)
/// with the manifest libc++ installs next to its libraries
/// (lib/<triple>/libc++.modules.json) and make the command to build it from the
/// command of a file that imports it: the same flags, a different input.
/// The manifest of the toolchain the command names is used if that toolchain
/// exists; a project database may name a toolchain that was replaced or removed
/// since the build system generated it, so the toolchain that clangd itself
/// belongs to is the fallback.
std::optional<tooling::CompileCommand>
resolveStandardLibraryModule(llvm::StringRef ModuleName,
                             const tooling::CompileCommand &Importer,
                             std::string &SourcePath,
                             llvm::StringRef FallbackDriver) {
  llvm::SmallVector<std::string, 2> BinDirs;
  if (!Importer.CommandLine.empty()) {
    llvm::StringRef Compiler = Importer.CommandLine.front();
    if (llvm::sys::path::has_parent_path(Compiler))
      BinDirs.push_back(llvm::sys::path::parent_path(Compiler).str());
  }
  std::string Self = llvm::sys::fs::getMainExecutable(nullptr, nullptr);
  if (!Self.empty())
    BinDirs.push_back(llvm::sys::path::parent_path(Self).str());
  // The toolchain that the user told clangd to trust: a clangd of a build tree
  // has no libc++ next to it, and a command that names "clang" no toolchain.
  if (!FallbackDriver.empty())
    BinDirs.push_back(llvm::sys::path::parent_path(FallbackDriver).str());

  for (const std::string &BinDir : BinDirs) {
    llvm::SmallString<256> LibDir(BinDir);
    llvm::sys::path::append(LibDir, "..", "lib");
    llvm::sys::path::remove_dots(LibDir, /*remove_dot_dot=*/true);
    llvm::SmallVector<std::string, 4> Manifests;
    llvm::SmallString<256> Direct(LibDir);
    llvm::sys::path::append(Direct, "libc++.modules.json");
    Manifests.push_back(std::string(Direct));
    std::error_code EC;
    for (llvm::sys::fs::directory_iterator It(LibDir, EC), End;
         !EC && It != End; It.increment(EC)) {
      llvm::SmallString<256> InTriple(It->path());
      llvm::sys::path::append(InTriple, "libc++.modules.json");
      Manifests.push_back(std::string(InTriple));
    }
    for (const std::string &Manifest : Manifests) {
      auto Buf = llvm::MemoryBuffer::getFile(Manifest);
      if (!Buf)
        continue;
      auto Parsed = llvm::json::parse((*Buf)->getBuffer());
      if (!Parsed) {
        llvm::consumeError(Parsed.takeError());
        continue;
      }
      const llvm::json::Object *Root = Parsed->getAsObject();
      const llvm::json::Array *Modules = Root ? Root->getArray("modules") : nullptr;
      if (!Modules)
        continue;
      for (const llvm::json::Value &M : *Modules) {
        const llvm::json::Object *Obj = M.getAsObject();
        if (!Obj || Obj->getString("logical-name") != ModuleName)
          continue;
        auto Rel = Obj->getString("source-path");
        if (!Rel)
          continue;
        // The paths of the manifest are relative to where the manifest really
        // is: a toolchain directory may expose lib/<triple> as a symlink to the
        // library directory of another tree (a development build of libc++),
        // and the manifest there names its sources from its own location. The
        // location it is reached at is the fallback.
        llvm::SmallString<256> ManifestDir;
        llvm::SmallString<256> Source;
        {
          llvm::SmallVector<std::string, 2> Locations;
          llvm::SmallString<256> Real;
          if (!llvm::sys::fs::real_path(Manifest, Real))
            Locations.push_back(std::string(Real));
          Locations.push_back(Manifest);
          for (const std::string &Location : Locations) {
            llvm::SmallString<256> Dir(Location);
            llvm::sys::path::remove_filename(Dir);
            llvm::SmallString<256> Candidate(*Rel);
            llvm::sys::path::make_absolute(Dir, Candidate);
            llvm::sys::path::remove_dots(Candidate, /*remove_dot_dot=*/true);
            if (llvm::sys::fs::exists(Candidate)) {
              ManifestDir = Dir;
              Source = Candidate;
              break;
            }
          }
        }
        if (Source.empty())
          continue;

        tooling::CompileCommand Out = Importer;
        Out.Filename = std::string(Source);
        Out.CommandLine.clear();
        llvm::StringRef ImporterFile = llvm::sys::path::filename(Importer.Filename);
        for (size_t I = 0; I < Importer.CommandLine.size(); ++I) {
          llvm::StringRef Arg = Importer.CommandLine[I];
          if (I > 0 && (Arg == "-o" || Arg == "--")) {
            if (Arg == "-o")
              ++I;
            continue;
          }
          if (Arg == "-x") {
            ++I; // the language of the importer is not the one of the module unit
            continue;
          }
          if (Arg.size() > 2 && Arg.starts_with("-x"))
            continue; // the same, in one argument (-xobjective-c++-header)
          if (Arg.starts_with("-fmodule-output") ||
              Arg.starts_with("-fmodule-file=std=") ||
              Arg.starts_with("-fmodule-file=std.compat="))
            continue;
          if (I > 0 && !Arg.starts_with("-") &&
              llvm::sys::path::filename(Arg) == ImporterFile)
            continue;
          Out.CommandLine.push_back(Importer.CommandLine[I]);
        }
        // A file without a command in a database (the fallback command names
        // no toolchain) is built with the libc++ that clangd belongs to, with
        // the headers next to the library of the manifest.
        if (Importer.Heuristic == "clangd fallback" &&
            !llvm::is_contained(Out.CommandLine, "-nostdinc++"))
          for (std::string &Flag : libcxxFlagsOfToolchain(BinDir))
            Out.CommandLine.push_back(std::move(Flag));
        if (const llvm::json::Object *Local = Obj->getObject("local-arguments"))
          if (const llvm::json::Array *Dirs =
                  Local->getArray("system-include-directories"))
            for (const llvm::json::Value &D : *Dirs)
              if (auto DirStr = D.getAsString()) {
                llvm::SmallString<256> Dir(*DirStr);
                llvm::sys::path::make_absolute(ManifestDir, Dir);
                llvm::sys::path::remove_dots(Dir, /*remove_dot_dot=*/true);
                Out.CommandLine.push_back("-isystem");
                Out.CommandLine.push_back(std::string(Dir));
              }
        Out.CommandLine.push_back(std::string(Source));
        SourcePath = std::string(Source);
        return Out;
      }
    }
  }
  return std::nullopt;
}

/// The database of a project that has none (or none that lists files): the
/// commands of the database if it has them, the fallback command otherwise.
class TreeCompilationDatabase : public tooling::CompilationDatabase {
public:
  TreeCompilationDatabase(
      std::shared_ptr<const tooling::CompilationDatabase> Base,
      ProjectTree Tree)
      : Base(std::move(Base)), Tree(std::move(Tree)) {}

  std::vector<tooling::CompileCommand>
  getCompileCommands(StringRef FilePath) const override {
    if (Base) {
      auto Cmds = Base->getCompileCommands(FilePath);
      if (!Cmds.empty())
        return Cmds;
    }
    if (!Tree.FallbackCommand)
      return {};
    return {Tree.FallbackCommand(FilePath)};
  }
  std::vector<std::string> getAllFiles() const override {
    return Base ? Base->getAllFiles() : std::vector<std::string>();
  }
  std::vector<tooling::CompileCommand> getAllCompileCommands() const override {
    return Base ? Base->getAllCompileCommands()
                : std::vector<tooling::CompileCommand>();
  }

private:
  std::shared_ptr<const tooling::CompilationDatabase> Base;
  ProjectTree Tree;
};

/// A scanner to query the dependency information for C++20 Modules.
///
/// The scanner can scan a single file with `scan(PathRef)` member function
/// or scan the whole project with `globalScan(vector<PathRef>)` member
/// function. See the comments of `globalScan` to see the details.
///
/// The ModuleDependencyScanner can get the directly required module names for a
/// specific source file. Also the ModuleDependencyScanner can get the source
/// file declaring the primary module interface for a specific module name.
///
/// IMPORTANT NOTE: we assume that every module unit is only declared once in a
/// source file in the project. But the assumption is not strictly true even
/// besides the invalid projects. The language specification requires that every
/// module unit should be unique in a valid program. But a project can contain
/// multiple programs. Then it is valid that we can have multiple source files
/// declaring the same module in a project as long as these source files don't
/// interfere with each other.
class ModuleDependencyScanner {
public:
  ModuleDependencyScanner(
      std::shared_ptr<const clang::tooling::CompilationDatabase> CDB,
      const ThreadsafeFS &TFS, std::shared_ptr<ModuleScanCache> Cache,
      std::string TreeRoot = {})
      : CDB(CDB), TFS(&TFS), TreeRoot(std::move(TreeRoot)), Cache(std::move(Cache)),
        Service(dependencies::ScanningMode::CanonicalPreprocessing,
                dependencies::ScanningOutputFormat::P1689) {}

  /// The scanned modules dependency information for a specific source file.
  struct ModuleDependencyInfo {
    /// The name of the module if the file is a module unit.
    std::optional<std::string> ModuleName;
    /// A list of names for the modules that the file directly depends.
    std::vector<std::string> RequiredModules;
  };

  /// The files are read through \param FS from now on (the editor's unsaved
  /// buffers are part of it).
  void setFileSystem(const ThreadsafeFS &FS) { TFS = &FS; }

  /// Scanning the single file specified by \param FilePath.
  /// A scan that is not served by the cache is reported to \param Progress.
  std::optional<ModuleDependencyInfo>
  scan(PathRef FilePath, const ProjectModules::CommandMangler &Mangler,
       ModulesActivity::Batch *Progress = nullptr);

  /// Look for module units that the compilation database does not list (a
  /// file the build system has not seen yet) in the directories that contain
  /// the files it does list, and add them to the <module-name> to
  /// <module-unit-source> map. See the comments of globalScan.
  /// The directories of the files that import modules are searched first
  /// (\param ImportingFile is one of them, if given): the neighbours of a file
  /// are the modules it is most likely to name, and the search is bounded.
  void discoverUnlistedModules(const ProjectModules::CommandMangler &Mangler,
                               bool WaitForInterval,
                               PathRef ImportingFile = {});

  void listedFilesAndDirectories(std::set<std::string> &Listed,
                                 std::set<std::string> &Roots) const;

  /// The files of the database and the module units that it does not list
  /// (searched for first).
  std::vector<std::string>
  getSourceFiles(const ProjectModules::CommandMangler &Mangler);
  std::vector<std::string> getSourceDirectories() const;

  /// The module names that are known without a global scan (see
  /// ProjectModules::getKnownModuleNames).
  std::vector<std::string>
  getKnownModuleNames(PathRef ImportingFile, bool ScanProject,
                      const ProjectModules::CommandMangler &Mangler);

  /// Scanning every source file in the current project to get the
  /// <module-name> to <module-unit-source> map.
  /// TODO: We should find an efficient method to get the <module-name>
  /// to <module-unit-source> map. We can make it either by providing
  /// a global module dependency scanner to monitor every file. Or we
  /// can simply require the build systems (or even the end users)
  /// to provide the map.
  void globalScan(const ProjectModules::CommandMangler &Mangler);

  /// Get the source file from the module name. Note that the language
  /// guarantees all the module names are unique in a valid program.
  /// Finds the modules of the standard library too, which are not part of the
  /// project, with the flags of \param ImportingFile.
  ///
  /// TODO: We should handle the case that there are multiple source files
  /// declaring the same module.
  std::string getSourceForModuleName(llvm::StringRef ModuleName,
                                     PathRef ImportingFile,
                                     const ProjectModules::CommandMangler &Mangler);

  /// Every source that declares \param ModuleName: the one that
  /// getSourceForModuleName finds, then the others the scan saw (sorted). For
  /// std and std.compat, then the other module of the two.
  std::vector<std::string>
  getSourcesForModuleName(llvm::StringRef ModuleName, PathRef ImportingFile,
                          const ProjectModules::CommandMangler &Mangler);

  /// The command registered for a source that is not in the project's
  /// compilation database (see getSourceForModuleName).
  std::optional<tooling::CompileCommand>
  getCompileCommandForSource(PathRef File,
                             const ProjectModules::CommandMangler &Mangler) const;

  /// Return the direct required modules. Indirect required modules are not
  /// included.
  std::vector<std::string>
  getRequiredModules(PathRef File,
                     const ProjectModules::CommandMangler &Mangler);

private:
  std::shared_ptr<const clang::tooling::CompilationDatabase> CDB;
  const ThreadsafeFS *TFS;

  // The directory to search for the sources of a project whose database lists
  // none.
  std::string TreeRoot;

  // Whether the scanner has scanned the project globally.
  bool GlobalScanned = false;

  // The results of the scans of earlier requests.
  std::shared_ptr<ModuleScanCache> Cache;

  // The scanner's own view of the file system (its cache of file contents)
  // lives as long as the scanner: a new request sees the files as they are.
  clang::dependencies::DependencyScanningService Service;

  /// The path in the cache for \param ModuleName, if the file still declares
  /// that module. A path whose file changed or disappeared is dropped.
  std::optional<std::string>
  validatedSourceForModuleName(llvm::StringRef ModuleName,
                               const ProjectModules::CommandMangler &Mangler);
};

std::optional<ModuleDependencyScanner::ModuleDependencyInfo>
ModuleDependencyScanner::scan(PathRef FilePath,
                              const ProjectModules::CommandMangler &Mangler,
                              ModulesActivity::Batch *Progress) {
  // No file (the source of a module that no unit declares): nothing to scan.
  if (FilePath.empty())
    return std::nullopt;
  std::vector<tooling::CompileCommand> Candidates;
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    if (auto It = Cache->ExtraCommands.find(FilePath);
        It != Cache->ExtraCommands.end())
      Candidates.push_back(It->second);
  }
  if (Candidates.empty())
    Candidates = CDB->getCompileCommands(FilePath);
  if (Candidates.empty())
    return std::nullopt;

  // Choose the first candidates as the compile commands as the file.
  // Following the same logic with
  // DirectoryBasedGlobalCompilationDatabase::getCompileCommand.
  tooling::CompileCommand Cmd = std::move(Candidates.front());

  if (Mangler)
    Mangler(Cmd, FilePath);

  using namespace clang::tooling;

  // The result of an earlier scan stands while neither the file nor the command
  // changed. Files that cannot be examined (relative paths of a test database)
  // are scanned every time.
  ModuleScanCache::FileScan Key;
  Key.CommandHash = llvm::hash_combine_range(Cmd.CommandLine.begin(),
                                             Cmd.CommandLine.end());
  Key.CommandHash = llvm::hash_combine(Key.CommandHash, Cmd.Directory);
  bool CanCache = false;
  if (llvm::sys::path::is_absolute(FilePath))
    if (auto Status = TFS->view(std::nullopt)->status(FilePath)) {
      Key.ModificationTime = Status->getLastModificationTime();
      Key.Size = Status->getSize();
      CanCache = true;
    }
  auto ToInfo = [](const ModuleScanCache::FileScan &Scan)
      -> std::optional<ModuleDependencyInfo> {
    if (!Scan.Succeeded)
      return std::nullopt;
    return ModuleDependencyInfo{Scan.ModuleName, Scan.RequiredModules};
  };
  // A file that is scanned again changed since (or its command did): what the
  // scanner's service kept of it is out of date, so it is scanned with a
  // service of its own.
  bool Rescan = false;
  if (CanCache) {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    auto It = Cache->Files.find(FilePath);
    if (It != Cache->Files.end() &&
        It->second.ModificationTime == Key.ModificationTime &&
        It->second.Size == Key.Size && It->second.CommandHash == Key.CommandHash)
      return ToInfo(It->second);
    Rescan = It != Cache->Files.end();
  }

  if (Progress)
    Progress->begin(llvm::sys::path::filename(FilePath));

  llvm::SmallString<128> FilePathDir(FilePath);
  llvm::sys::path::remove_filename(FilePathDir);
  std::optional<dependencies::DependencyScanningService> OwnService;
  if (Rescan)
    OwnService.emplace(dependencies::ScanningMode::CanonicalPreprocessing,
                       dependencies::ScanningOutputFormat::P1689);
  DependencyScanningTool ScanningTool(
      Rescan ? *OwnService : Service,
      llvm::makeIntrusiveRefCnt<OwningBufferFS>(TFS->view(FilePathDir)));

  std::string S;
  llvm::raw_string_ostream OS(S);
  DiagnosticOptions DiagOpts;
  DiagOpts.ShowCarets = false;
  TextDiagnosticPrinter DiagConsumer(OS, DiagOpts);

  std::optional<P1689Rule> ScanningResult =
      ScanningTool.getP1689ModuleDependencyFile(Cmd, Cmd.Directory,
                                                DiagConsumer);

  ModuleScanCache::FileScan Scan = Key;
  if (!ScanningResult) {
    elog("Scanning modules dependencies for {0} failed: {1}", FilePath, S);
  } else {
    Scan.Succeeded = true;
    if (ScanningResult->Provides)
      Scan.ModuleName = ScanningResult->Provides->ModuleName;
    for (auto &Required : ScanningResult->Requires)
      Scan.RequiredModules.push_back(Required.ModuleName);
  }

  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    // A file that stopped declaring the module it used to declare no longer
    // provides it.
    if (CanCache) {
      auto It = Cache->Files.find(FilePath);
      if (It != Cache->Files.end() && It->second.ModuleName &&
          It->second.ModuleName != Scan.ModuleName) {
        auto Old = Cache->ModuleNameToSource.find(*It->second.ModuleName);
        if (Old != Cache->ModuleNameToSource.end() && Old->second == FilePath)
          Cache->ModuleNameToSource.erase(Old);
      }
      Cache->Files[FilePath] = Scan;
    }
    if (Scan.ModuleName) {
      auto [Iter, Inserted] =
          Cache->ModuleNameToSource.try_emplace(*Scan.ModuleName, FilePath);

      if (!Inserted && Iter->second != FilePath) {
        elog("Detected multiple source files ({0}, {1}) declaring the same "
             "module: '{2}'. "
             "Now clangd may find the wrong source in such case.",
             Iter->second, FilePath, *Scan.ModuleName);
      }
    }
  }
  return ToInfo(Scan);
}

namespace {
bool hasModuleUnitExtension(llvm::StringRef Path) {
  llvm::StringRef Ext = llvm::sys::path::extension(Path);
  return Ext == ".ixx" || Ext == ".cppm" || Ext == ".cxxm" || Ext == ".c++m";
}

bool hasSourceExtension(llvm::StringRef Path) {
  llvm::StringRef Ext = llvm::sys::path::extension(Path);
  return Ext == ".cpp" || Ext == ".cc" || Ext == ".cxx" || Ext == ".c++";
}
} // namespace

namespace {
// Keep the outermost directories only: they are walked recursively.
std::vector<std::string> outermostDirectories(const std::set<std::string> &Roots) {
  std::vector<std::string> Outer;
  for (const std::string &Root : Roots) {
    bool Covered = false;
    for (llvm::StringRef Parent = llvm::sys::path::parent_path(Root);
         !Parent.empty(); Parent = llvm::sys::path::parent_path(Parent))
      if (Roots.count(Parent.str())) {
        Covered = true;
        break;
      }
    if (!Covered)
      Outer.push_back(Root);
  }
  return Outer;
}
} // namespace

void ModuleDependencyScanner::listedFilesAndDirectories(
    std::set<std::string> &Listed, std::set<std::string> &Roots) const {
  for (const std::string &File : CDB->getAllFiles()) {
    llvm::SmallString<256> Abs(File);
    if (!llvm::sys::path::is_absolute(Abs)) {
      // The database lists the file relative to the directory of its command.
      auto Cmds = CDB->getCompileCommands(File);
      if (Cmds.empty())
        continue;
      llvm::sys::path::make_absolute(Cmds.front().Directory, Abs);
    }
    llvm::sys::path::remove_dots(Abs, /*remove_dot_dot=*/true);
    Listed.insert(std::string(Abs));
    llvm::StringRef Dir = llvm::sys::path::parent_path(Abs);
    if (!Dir.empty())
      Roots.insert(Dir.str());
  }
  if (Listed.empty() && !TreeRoot.empty())
    Roots.insert(TreeRoot);
}

std::vector<std::string> ModuleDependencyScanner::getSourceDirectories() const {
  std::set<std::string> Listed, Roots;
  listedFilesAndDirectories(Listed, Roots);
  return outermostDirectories(Roots);
}

std::vector<std::string> ModuleDependencyScanner::getSourceFiles(
    const ProjectModules::CommandMangler &Mangler) {
  discoverUnlistedModules(Mangler, /*WaitForInterval=*/true);
  std::set<std::string> Listed, Roots;
  listedFilesAndDirectories(Listed, Roots);
  std::vector<std::string> Result(Listed.begin(), Listed.end());
  std::lock_guard<std::mutex> Lock(Cache->Mu);
  Result.insert(Result.end(), Cache->UnlistedFiles.begin(),
                Cache->UnlistedFiles.end());
  return Result;
}

void ModuleDependencyScanner::discoverUnlistedModules(
    const ProjectModules::CommandMangler &Mangler, bool WaitForInterval,
    PathRef ImportingFile) {
  // The search is not repeated for every lookup of a module that does not
  // exist; what it found stays in the cache. A lookup that found nothing waits
  // for the end of the interval instead of giving up: the unit it looks for may
  // have been created or renamed just after the last search (nothing asks the
  // file again later).
  constexpr auto MinInterval = std::chrono::seconds(1);
  std::chrono::steady_clock::time_point Start;
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    if (llvm::sys::path::is_absolute(ImportingFile))
      Cache->ImporterDirectories.insert(
          llvm::sys::path::parent_path(ImportingFile).str());
    auto Now = std::chrono::steady_clock::now();
    Start = Now;
    if (Cache->LastDiscovery && Now - *Cache->LastDiscovery < MinInterval) {
      if (!WaitForInterval)
        return;
      Start = *Cache->LastDiscovery + MinInterval;
    }
    Cache->LastDiscovery = Start;
  }
  if (WaitForInterval)
    std::this_thread::sleep_until(Start);

  constexpr unsigned MaxDepth = 8;
  constexpr unsigned MaxDirectories = 4000;
  constexpr unsigned MaxContentProbes = 2000;

  std::set<std::string> Listed, Roots;
  listedFilesAndDirectories(Listed, Roots);
  std::vector<std::string> Outer = outermostDirectories(Roots);

  auto FS = TFS->view(std::nullopt);
  // The unit of a module declaration in a file that does not have one of the
  // extensions of module units: "export module X;" or "module X;".
  llvm::Regex ModuleDeclaration(
      "^[ \\t]*(export[ \\t]+)?module[ \\t]+[A-Za-z_][A-Za-z0-9_.:]*[ \\t]*;",
      llvm::Regex::Newline);

  std::vector<std::string> Found;
  unsigned Directories = 0, Probes = 0;
  // The directories are searched level by level (a bounded search must reach
  // the shallow directories of the whole tree before the deep ones of the
  // first), the directories of the importing files before the roots.
  std::deque<std::pair<std::string, unsigned>> Queue;
  std::set<std::string> Visited;
  auto Enqueue = [&](llvm::StringRef Dir) {
    if (Visited.insert(Dir.str()).second)
      Queue.emplace_back(Dir.str(), 0);
  };
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    for (const std::string &Dir : Cache->ImporterDirectories)
      Enqueue(Dir);
  }
  for (const std::string &Root : Outer)
    Enqueue(Root);
  while (!Queue.empty()) {
    auto [Dir, Depth] = std::move(Queue.front());
    Queue.pop_front();
    if (Depth > MaxDepth || ++Directories > MaxDirectories)
      continue;
    std::error_code EC;
    for (llvm::vfs::directory_iterator It = FS->dir_begin(Dir, EC), End;
         !EC && It != End; It.increment(EC)) {
      llvm::StringRef Path = It->path();
      llvm::StringRef Name = llvm::sys::path::filename(Path);
      if (It->type() == llvm::sys::fs::file_type::directory_file) {
        if (!isIgnoredProjectDirectory(Name) &&
            Visited.insert(Path.str()).second)
          Queue.emplace_back(Path.str(), Depth + 1);
        continue;
      }
      if (It->type() != llvm::sys::fs::file_type::regular_file)
        continue;
      if (Listed.count(Path.str()))
        continue;
      if (hasModuleUnitExtension(Path)) {
        Found.push_back(Path.str());
      } else if (hasSourceExtension(Path) && Probes < MaxContentProbes) {
        ++Probes;
        auto Buf = FS->getBufferForFile(Path, /*FileSize=*/64 * 1024);
        if (Buf && ModuleDeclaration.match((*Buf)->getBuffer()))
          Found.push_back(Path.str());
      }
    }
  }

  std::sort(Found.begin(), Found.end());
  vlog("Module discovery: {0} directories, {1} units found", Directories,
       Found.size());
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    Cache->UnlistedFiles = Found;
  }
  ModulesActivity::Batch Progress(Cache->Activity.get(),
                                  ModulesActivity::Phase::Scanning,
                                  Found.size());
  for (const std::string &File : Found) {
    scan(File, Mangler, &Progress);
    Progress.done();
  }
}

void ModuleDependencyScanner::globalScan(
    const ProjectModules::CommandMangler &Mangler) {
  if (GlobalScanned)
    return;

  std::vector<std::string> Files = CDB->getAllFiles();
  ModulesActivity::Batch Progress(Cache->Activity.get(),
                                  ModulesActivity::Phase::Scanning,
                                  Files.size());
  for (auto &File : Files) {
    scan(File, Mangler, &Progress);
    Progress.done();
  }

  GlobalScanned = true;
}

std::optional<std::string> ModuleDependencyScanner::validatedSourceForModuleName(
    llvm::StringRef ModuleName, const ProjectModules::CommandMangler &Mangler) {
  std::string Source;
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    auto It = Cache->ModuleNameToSource.find(ModuleName);
    if (It == Cache->ModuleNameToSource.end())
      return std::nullopt;
    Source = It->second;
  }
  // The file may have changed or disappeared since it was scanned.
  auto Info = scan(Source, Mangler);
  if (Info && Info->ModuleName == ModuleName)
    return Source;
  std::lock_guard<std::mutex> Lock(Cache->Mu);
  auto It = Cache->ModuleNameToSource.find(ModuleName);
  if (It != Cache->ModuleNameToSource.end() && It->second == Source)
    Cache->ModuleNameToSource.erase(It);
  return std::nullopt;
}

std::string ModuleDependencyScanner::getSourceForModuleName(
    llvm::StringRef ModuleName, PathRef ImportingFile,
    const ProjectModules::CommandMangler &Mangler) {
  globalScan(Mangler);

  // A module of the standard library is built with the flags of the unit that
  // imports it: a build system may list several commands for the same
  // std.cppm (one per target, differing in -std= for
  // instance), and a BMI built with other flags is rejected as a configuration
  // mismatch by every unit that imports it.
  const bool IsStdModule = ModuleName == "std" || ModuleName == "std.compat";
  auto SourceFromImporter = [&]() -> std::string {
    auto Candidates = CDB->getCompileCommands(ImportingFile);
    if (Candidates.empty())
      return {};
    tooling::CompileCommand Importer = std::move(Candidates.front());
    if (Mangler)
      Mangler(Importer, ImportingFile);
    std::string Source;
    auto Cmd = resolveStandardLibraryModule(ModuleName, Importer, Source,
                                              Cache->FallbackDriver);
    if (!Cmd)
      return {};
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    Cache->ModuleNameToSource[ModuleName] = Source;
    Cache->ExtraCommands[Source] = std::move(*Cmd);
    return Source;
  };
  if (IsStdModule)
    if (std::string Source = SourceFromImporter(); !Source.empty())
      return Source;

  if (auto Source = validatedSourceForModuleName(ModuleName, Mangler))
    return *Source;

  // The file that declared the module is gone or declares something else now:
  // another file may declare it.
  if (GlobalScanned) {
    GlobalScanned = false;
    globalScan(Mangler);
    if (auto Source = validatedSourceForModuleName(ModuleName, Mangler))
      return *Source;
  }

  // A module unit that the database does not know about yet.
  discoverUnlistedModules(Mangler, /*WaitForInterval=*/true, ImportingFile);
  if (auto Source = validatedSourceForModuleName(ModuleName, Mangler))
    return *Source;

  return {};
}

std::vector<std::string> ModuleDependencyScanner::getSourcesForModuleName(
    llvm::StringRef ModuleName, PathRef ImportingFile,
    const ProjectModules::CommandMangler &Mangler) {
  std::vector<std::string> Result;
  auto Add = [&](std::string Source) {
    if (!Source.empty() && !llvm::is_contained(Result, Source))
      Result.push_back(std::move(Source));
  };
  Add(getSourceForModuleName(ModuleName, ImportingFile, Mangler));
  if (ModuleName == "std" || ModuleName == "std.compat") {
    Add(getSourceForModuleName(ModuleName == "std" ? "std.compat" : "std",
                               ImportingFile, Mangler));
    return Result;
  }
  std::vector<std::string> Others;
  std::vector<std::string> NotKept;
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    for (const auto &Entry : Cache->Files)
      if (Entry.getValue().ModuleName == ModuleName)
        Others.push_back(Entry.getKey().str());
    // A file that cannot be examined (a relative path of a test database) is
    // scanned every time and has no entry.
    for (const std::string &Listed : CDB->getAllFiles())
      if (!Cache->Files.contains(Listed))
        NotKept.push_back(Listed);
  }
  for (const std::string &File : NotKept)
    if (auto Info = scan(File, Mangler); Info && Info->ModuleName == ModuleName)
      Others.push_back(File);
  llvm::sort(Others);
  for (std::string &Other : Others)
    Add(std::move(Other));
  return Result;
}

std::vector<std::string> ModuleDependencyScanner::getKnownModuleNames(
    PathRef ImportingFile, bool ScanProject,
    const ProjectModules::CommandMangler &Mangler) {
  if (ScanProject)
    globalScan(Mangler);
  // A module unit that the build system has not seen yet is found by the
  // search for unlisted units (throttled, and bounded by its limits).
  discoverUnlistedModules(Mangler, /*WaitForInterval=*/false, ImportingFile);

  std::set<std::string> Names;
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    for (const auto &Entry : Cache->ModuleNameToSource)
      Names.insert(Entry.getKey().str());
  }
  auto Candidates = CDB->getCompileCommands(ImportingFile);
  if (!Candidates.empty()) {
    tooling::CompileCommand Importer = std::move(Candidates.front());
    if (Mangler)
      Mangler(Importer, ImportingFile);
    for (llvm::StringRef Std : {"std", "std.compat"}) {
      std::string Source;
      if (resolveStandardLibraryModule(Std, Importer, Source,
                                       Cache->FallbackDriver))
        Names.insert(Std.str());
    }
  }
  return std::vector<std::string>(Names.begin(), Names.end());
}

std::optional<tooling::CompileCommand>
ModuleDependencyScanner::getCompileCommandForSource(
    PathRef File, const ProjectModules::CommandMangler &Mangler) const {
  {
    std::lock_guard<std::mutex> Lock(Cache->Mu);
    if (auto It = Cache->ExtraCommands.find(File);
        It != Cache->ExtraCommands.end())
      return It->second;
  }
  // A project without a database has the fallback command for every source.
  if (!TreeRoot.empty()) {
    auto Cmds = CDB->getCompileCommands(File);
    if (!Cmds.empty()) {
      tooling::CompileCommand Cmd = std::move(Cmds.front());
      if (Mangler)
        Mangler(Cmd, File);
      return Cmd;
    }
  }
  return std::nullopt;
}

std::vector<std::string> ModuleDependencyScanner::getRequiredModules(
    PathRef File, const ProjectModules::CommandMangler &Mangler) {
  auto ScanningResult = scan(File, Mangler);
  if (!ScanningResult)
    return {};

  return ScanningResult->RequiredModules;
}
} // namespace

/// TODO: The existing `ScanningAllProjectModules` is not efficient. See the
/// comments in ModuleDependencyScanner for detail.
///
/// In the future, we wish the build system can provide a well design
/// compilation database for modules then we can query that new compilation
/// database directly. Or we need to have a global long-live scanner to detect
/// the state of each file.
class ScanningAllProjectModules : public ProjectModules {
public:
  ScanningAllProjectModules(
      std::shared_ptr<const clang::tooling::CompilationDatabase> CDB,
      const ThreadsafeFS &TFS, std::shared_ptr<ModuleScanCache> Cache,
      std::string TreeRoot = {})
      : Scanner(CDB, TFS, std::move(Cache), std::move(TreeRoot)) {}

  ~ScanningAllProjectModules() override = default;

  std::vector<std::string> getRequiredModules(PathRef File) override {
    return Scanner.getRequiredModules(File, Mangler);
  }

  void setCommandMangler(CommandMangler Mangler) override {
    this->Mangler = std::move(Mangler);
  }

  void setFileSystem(const ThreadsafeFS &FS) override {
    Scanner.setFileSystem(FS);
  }

  /// RequiredSourceFile is not used intentionally. See the comments of
  /// ModuleDependencyScanner for detail.
  std::string getSourceForModuleName(llvm::StringRef ModuleName,
                                     PathRef RequiredSourceFile) override {
    return Scanner.getSourceForModuleName(ModuleName, RequiredSourceFile,
                                          Mangler);
  }

  std::vector<std::string>
  getSourcesForModuleName(llvm::StringRef ModuleName,
                          PathRef RequiredSourceFile) override {
    return Scanner.getSourcesForModuleName(ModuleName, RequiredSourceFile,
                                           Mangler);
  }

  std::optional<tooling::CompileCommand>
  getCompileCommandForSource(PathRef File) override {
    return Scanner.getCompileCommandForSource(File, Mangler);
  }

  std::vector<std::string> getKnownModuleNames(PathRef ImportingFile,
                                               bool ScanProject) override {
    return Scanner.getKnownModuleNames(ImportingFile, ScanProject, Mangler);
  }

  std::vector<std::string> getSourceFiles() override {
    return Scanner.getSourceFiles(Mangler);
  }

  std::vector<std::string> getSourceDirectories() override {
    return Scanner.getSourceDirectories();
  }

  std::string getModuleNameForSource(PathRef File) override {
    auto ScanningResult = Scanner.scan(File, Mangler);
    if (!ScanningResult || !ScanningResult->ModuleName)
      return {};

    return *ScanningResult->ModuleName;
  }

private:
  ModuleDependencyScanner Scanner;
  CommandMangler Mangler;
};

std::unique_ptr<ProjectModules> scanningProjectModules(
    std::shared_ptr<const clang::tooling::CompilationDatabase> CDB,
    const ThreadsafeFS &TFS, std::shared_ptr<ModuleScanCache> Cache,
    std::optional<ProjectTree> Tree) {
  if (!Cache)
    Cache = createModuleScanCache();
  std::string TreeRoot;
  if (Tree) {
    TreeRoot = Tree->Root;
    CDB = std::make_shared<TreeCompilationDatabase>(std::move(CDB),
                                                    std::move(*Tree));
  }
  return std::make_unique<ScanningAllProjectModules>(
      CDB, TFS, std::move(Cache), std::move(TreeRoot));
}

// Directories that hold build products or third-party code rather than the
// project's own sources.
bool isIgnoredProjectDirectory(llvm::StringRef Name) {
  return Name.starts_with(".") || Name.starts_with("build") ||
         Name.starts_with("cmake-build") || Name == "CMakeFiles" ||
         Name == "node_modules" || Name == "vcpkg_installed" || Name == "_deps" ||
         Name == "out";
}

} // namespace clang::clangd
