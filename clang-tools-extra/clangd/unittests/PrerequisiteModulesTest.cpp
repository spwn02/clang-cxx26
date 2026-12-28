//===--------------- PrerequisiteModulesTests.cpp -------------------*- C++
//-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

/// FIXME: Skip testing on windows temporarily due to the different escaping
/// code mode.
#ifndef _WIN32

#include "Annotations.h"
#include "CodeComplete.h"
#include "Compiler.h"
#include "ClangdServer.h"
#include "ModulesActivity.h"
#include "ModulesBuilder.h"
#include "ScanningProjectModules.h"
#include "SyncAPI.h"
#include "TestTU.h"
#include "support/ThreadsafeFS.h"
#include "support/Path.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Chrono.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/MemoryBuffer.h"
#include "llvm/Support/VirtualFileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"
#include "llvm/Support/raw_ostream.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include <chrono>
#include <mutex>
#include <set>
#include <thread>
#if defined(__linux__)
#include <fcntl.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

namespace clang::clangd {
namespace {

class GlobalScanningCounterProjectModules : public ProjectModules {
public:
  GlobalScanningCounterProjectModules(
      std::unique_ptr<ProjectModules> Underlying, std::atomic<unsigned> &Count)
      : Underlying(std::move(Underlying)), Count(Count) {}

  std::vector<std::string> getRequiredModules(PathRef File) override {
    return Underlying->getRequiredModules(File);
  }

  std::string getModuleNameForSource(PathRef File) override {
    return Underlying->getModuleNameForSource(File);
  }

  void setCommandMangler(CommandMangler Mangler) override {
    Underlying->setCommandMangler(std::move(Mangler));
  }

  void setFileSystem(const ThreadsafeFS &TFS) override {
    Underlying->setFileSystem(TFS);
  }

  std::vector<std::string> getSourceFiles() override {
    return Underlying->getSourceFiles();
  }

  std::optional<tooling::CompileCommand>
  getCompileCommandForSource(PathRef File) override {
    return Underlying->getCompileCommandForSource(File);
  }

  std::vector<std::string> getKnownModuleNames(PathRef ImportingFile,
                                               bool ScanProject) override {
    return Underlying->getKnownModuleNames(ImportingFile, ScanProject);
  }

  std::string getSourceForModuleName(llvm::StringRef ModuleName,
                                     PathRef RequiredSrcFile) override {
    Count++;
    return Underlying->getSourceForModuleName(ModuleName, RequiredSrcFile);
  }

  std::vector<std::string>
  getSourcesForModuleName(llvm::StringRef ModuleName,
                          PathRef RequiredSrcFile) override {
    return Underlying->getSourcesForModuleName(ModuleName, RequiredSrcFile);
  }

private:
  std::unique_ptr<ProjectModules> Underlying;
  std::atomic<unsigned> &Count;
};

// The files of the real file system, with the unsaved text of some of them on
// top: what clangd reads for a file that is open in an editor.
class FileSystemWithDrafts : public ThreadsafeFS {
public:
  FileSystemWithDrafts(const ThreadsafeFS &Base) : Base(Base) {}
  void setDraft(llvm::StringRef Path, llvm::StringRef Contents) {
    Drafts[Path] = Contents.str();
  }

private:
  llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> viewImpl() const override {
    auto OFS = llvm::makeIntrusiveRefCnt<llvm::vfs::OverlayFileSystem>(
        Base.view(std::nullopt));
    auto Mem = llvm::makeIntrusiveRefCnt<llvm::vfs::InMemoryFileSystem>();
    for (const auto &Draft : Drafts)
      Mem->addFile(Draft.getKey(), time_t(Drafts.size() + Draft.getValue().size()),
                   llvm::MemoryBuffer::getMemBufferCopy(Draft.getValue()));
    OFS->pushOverlay(Mem);
    return OFS;
  }

  const ThreadsafeFS &Base;
  llvm::StringMap<std::string> Drafts;
};

class MockDirectoryCompilationDatabase : public MockCompilationDatabase {
public:
  MockDirectoryCompilationDatabase(StringRef TestDir, const ThreadsafeFS &TFS)
      : MockCompilationDatabase(TestDir),
        MockedCDBPtr(std::make_shared<MockClangCompilationDatabase>(*this)),
        TFS(TFS), GlobalScanningCount(0) {
    this->ExtraClangFlags.push_back("-std=c++20");
    this->ExtraClangFlags.push_back("-c");
  }

  void addFile(llvm::StringRef Path, llvm::StringRef Contents);

  // Write a file to the working testing directory that the compilation
  // database does not list (a file the build system has not seen yet).
  void addUnlistedFile(llvm::StringRef Path, llvm::StringRef Contents);

  // The program name in the compile commands, if not "clang".
  std::string FakeCompiler;

  // Flags that only the commands of the files with this suffix carry (the
  // commands of the targets of a build system differ in such flags).
  llvm::StringMap<std::string> FlagOfFileSuffix;

  std::optional<tooling::CompileCommand>
  getCompileCommand(PathRef File) const override {
    // The real database requires a real file name (it asserts on a relative one).
    assert(!File.empty() && "no file to ask a compile command for");
    auto Cmd = MockCompilationDatabase::getCompileCommand(File);
    if (!Cmd)
      return Cmd;
    // Like a real database, name the file by its path relative to the working
    // directory of the command, which differs from the file name in a
    // subdirectory.
    if (llvm::sys::path::is_absolute(File) && File.starts_with(Cmd->Directory))
      Cmd->Filename = llvm::sys::path::relative_path(
                          File.drop_front(Cmd->Directory.size())).str();
    if (!FakeCompiler.empty())
      Cmd->CommandLine.front() = FakeCompiler;
    for (const auto &Entry : FlagOfFileSuffix)
      if (File.ends_with(Entry.getKey()))
        Cmd->CommandLine.insert(Cmd->CommandLine.begin() + 1, Entry.getValue());
    return Cmd;
  }

  std::unique_ptr<ProjectModules> getProjectModules(PathRef) const override {
    return std::make_unique<GlobalScanningCounterProjectModules>(
        scanningProjectModules(MockedCDBPtr, TFS, ScanCache),
        GlobalScanningCount);
  }

  unsigned getGlobalScanningCount() const { return GlobalScanningCount; }

private:
  class MockClangCompilationDatabase : public tooling::CompilationDatabase {
  public:
    MockClangCompilationDatabase(MockDirectoryCompilationDatabase &MCDB)
        : MCDB(MCDB) {}

    std::vector<tooling::CompileCommand>
    getCompileCommands(StringRef FilePath) const override {
      std::optional<tooling::CompileCommand> Cmd =
          MCDB.getCompileCommand(FilePath);
      EXPECT_TRUE(Cmd);
      return {*Cmd};
    }

    std::vector<std::string> getAllFiles() const override { return Files; }

    void AddFile(StringRef File) { Files.push_back(File.str()); }

  private:
    MockDirectoryCompilationDatabase &MCDB;
    std::vector<std::string> Files;
  };

  std::shared_ptr<MockClangCompilationDatabase> MockedCDBPtr;
  const ThreadsafeFS &TFS;
  // Shared by the requests, like the one of the directory-based database.
  std::shared_ptr<ModuleScanCache> ScanCache = createModuleScanCache();

  mutable std::atomic<unsigned> GlobalScanningCount;
};

void MockDirectoryCompilationDatabase::addUnlistedFile(
    llvm::StringRef Path, llvm::StringRef Contents) {
  ASSERT_FALSE(llvm::sys::path::is_absolute(Path));

  SmallString<256> AbsPath(Directory);
  llvm::sys::path::append(AbsPath, Path);

  ASSERT_FALSE(
      llvm::sys::fs::create_directories(llvm::sys::path::parent_path(AbsPath)));

  std::error_code EC;
  llvm::raw_fd_ostream OS(AbsPath, EC);
  ASSERT_FALSE(EC);
  OS << Contents;
}

// Add files to the working testing directory and the compilation database.
void MockDirectoryCompilationDatabase::addFile(llvm::StringRef Path,
                                               llvm::StringRef Contents) {
  ASSERT_FALSE(llvm::sys::path::is_absolute(Path));

  SmallString<256> AbsPath(Directory);
  llvm::sys::path::append(AbsPath, Path);

  ASSERT_FALSE(
      llvm::sys::fs::create_directories(llvm::sys::path::parent_path(AbsPath)));

  std::error_code EC;
  llvm::raw_fd_ostream OS(AbsPath, EC);
  ASSERT_FALSE(EC);
  OS << Contents;

  MockedCDBPtr->AddFile(Path);
}

class PrerequisiteModulesTests : public ::testing::Test {
protected:
  void SetUp() override {
    ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("modules-test", TestDir));
  }

  void TearDown() override {
    ASSERT_FALSE(llvm::sys::fs::remove_directories(TestDir));
  }

public:
  // Get the absolute path for file specified by Path under testing working
  // directory.
  std::string getFullPath(llvm::StringRef Path) {
    SmallString<128> Result(TestDir);
    llvm::sys::path::append(Result, Path);
    EXPECT_TRUE(llvm::sys::fs::exists(Result.str()));
    return Result.str().str();
  }

  ParseInputs getInputs(llvm::StringRef FileName,
                        const GlobalCompilationDatabase &CDB) {
    std::string FullPathName = getFullPath(FileName);

    ParseInputs Inputs;
    std::optional<tooling::CompileCommand> Cmd =
        CDB.getCompileCommand(FullPathName);
    EXPECT_TRUE(Cmd);
    Inputs.CompileCommand = std::move(*Cmd);
    Inputs.TFS = &FS;

    if (auto Contents = FS.view(TestDir)->getBufferForFile(FullPathName))
      Inputs.Contents = Contents->get()->getBuffer().str();

    return Inputs;
  }

  // What completing at the ^ of \param Contents (the contents of \param File)
  // offers in the project of \param CDB, with the modules manager \param
  // Builder (none: modules support is off).
  std::vector<CodeCompletion> completeAt(MockDirectoryCompilationDatabase &CDB,
                                         ModulesBuilder *Builder,
                                         llvm::StringRef File,
                                         llvm::StringRef Contents,
                                         Range *TokenRange = nullptr) {
    Annotations Test(Contents);
    CDB.addFile(File, Test.code());
    ParseInputs Inputs = getInputs(File, CDB);
    Inputs.ModulesManager = Builder;
    auto Result = codeComplete(getFullPath(File), Test.point(),
                               /*Preamble=*/nullptr, Inputs, {});
    if (TokenRange && !Result.Completions.empty())
      *TokenRange = Result.Completions.front().CompletionTokenRange;
    return Result.Completions;
  }

  static std::set<std::string> moduleNames(const std::vector<CodeCompletion> &Cs) {
    std::set<std::string> Names;
    for (const CodeCompletion &C : Cs)
      if (C.Kind == CompletionItemKind::Module)
        Names.insert(C.Name);
    return Names;
  }

  SmallString<256> TestDir;
  // FIXME: It will be better to use the MockFS if the scanning process and
  // build module process doesn't depend on reading real IO.
  RealThreadsafeFS FS;

  DiagnosticConsumer DiagConsumer;
};

TEST_F(PrerequisiteModulesTests, NonModularTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("foo.h", R"cpp(
inline void foo() {}
  )cpp");

  CDB.addFile("NonModular.cpp", R"cpp(
#include "foo.h"
void use() {
  foo();
}
  )cpp");

  ModulesBuilder Builder(CDB);

  // NonModular.cpp is not related to modules. So nothing should be built.
  auto NonModularInfo =
      Builder.buildPrerequisiteModulesFor(getFullPath("NonModular.cpp"), FS);
  EXPECT_TRUE(NonModularInfo);

  HeaderSearchOptions HSOpts;
  NonModularInfo->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.empty());

  auto Invocation =
      buildCompilerInvocation(getInputs("NonModular.cpp", CDB), DiagConsumer);
  EXPECT_TRUE(NonModularInfo->canReuse(*Invocation, FS.view(TestDir)));
}

// Writes M.cppm and Use.cpp ("import M;") into the directory of the CDB and
// returns the path of a module file for M that the compiler can use.
class BuiltModuleForM {
public:
  BuiltModuleForM(PrerequisiteModulesTests &T, const ThreadsafeFS &FS,
                  llvm::StringRef Contents = "export module M;\n")
      : CDB(T.TestDir, FS), Builder(CDB) {
    CDB.addFile("M.cppm", Contents);
    CDB.addFile("Use.cpp", "import M;\n");
    Info = Builder.buildPrerequisiteModulesFor(T.getFullPath("Use.cpp"), FS);
    HeaderSearchOptions HS(T.TestDir);
    Info->adjustHeaderSearchOptions(HS);
    Path = HS.PrebuiltModuleFiles["M"];
  }
  // The module file stays on disk while this object lives.
  std::string Path;

private:
  MockDirectoryCompilationDatabase CDB;
  ModulesBuilder Builder;
  std::unique_ptr<PrerequisiteModules> Info;
};

TEST_F(PrerequisiteModulesTests, BuildSystemProvidedModules) {
  BuiltModuleForM Built(*this, FS);
  ASSERT_FALSE(Built.Path.empty());

  // The build system gives a module file that is usable: clangd uses it as it
  // is and does not scan the project.
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-fmodule-file=M=" + Built.Path);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  EXPECT_EQ(CDB.getGlobalScanningCount(), 0u);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_EQ(HSOpts.PrebuiltModuleFiles["M"], Built.Path);
  auto Invocation =
      buildCompilerInvocation(getInputs("Use.cpp", CDB), DiagConsumer);
  EXPECT_TRUE(Info->canReuse(*Invocation, FS.view(TestDir)));
}

TEST_F(PrerequisiteModulesTests, BuildSystemModulesAndAModuleUnitThatItDoesNotKnow) {
  BuiltModuleForM Built(*this, FS);
  ASSERT_FALSE(Built.Path.empty());

  // The build system gives a usable module file of M, and the file imports M
  // and a module unit that was created after the build system ran: the module
  // file of M is used as it is, and Fresh is built from its source.
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-fmodule-file=M=" + Built.Path);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\nimport Fresh;\n");
  CDB.addUnlistedFile("Fresh.cppm", "export module Fresh;\nexport int fresh() { return 7; }\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_EQ(HSOpts.PrebuiltModuleFiles["M"], Built.Path);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Fresh"));

  // A module unit that is renamed afterwards: the old name is gone, the new one
  // is found (the search for module units the database does not list is not
  // repeated within a second).
  std::this_thread::sleep_for(std::chrono::milliseconds(1100));
  CDB.addUnlistedFile("Fresh.cppm", "export module Fresh2;\nexport int fresh() { return 8; }\n");
  CDB.addFile("Use.cpp", "import M;\nimport Fresh2;\n");
  auto Info2 = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info2);
  HeaderSearchOptions HSOpts2(TestDir);
  Info2->adjustHeaderSearchOptions(HSOpts2);
  EXPECT_EQ(HSOpts2.PrebuiltModuleFiles["M"], Built.Path);
  EXPECT_TRUE(HSOpts2.PrebuiltModuleFiles.count("Fresh2"));
  EXPECT_FALSE(HSOpts2.PrebuiltModuleFiles.count("Fresh"));
}

TEST_F(PrerequisiteModulesTests, AModuleUnitRenamedRightAfterTheLastSearch) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Use.cpp", "import Fresh;\n");
  CDB.addUnlistedFile("Fresh.cppm", "export module Fresh;\n");

  ModulesBuilder Builder(CDB);
  ASSERT_TRUE(Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS));

  // No pause: the search for unlisted units ran a moment ago, and nothing asks
  // for the file again, so the lookup waits for the next search.
  CDB.addUnlistedFile("Fresh.cppm", "export module Fresh2;\n");
  CDB.addFile("Use.cpp", "import Fresh2;\n");
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Fresh2"));
}

TEST_F(PrerequisiteModulesTests, AModuleUnitThatIsOpenInTheEditorAndNotSaved) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Use.cpp", "import Fresh;\n");
  // The file on disk does not declare the module yet: the declaration was typed
  // in the editor and not saved.
  CDB.addUnlistedFile("Fresh.cppm", "");

  FileSystemWithDrafts Dirty(FS);
  Dirty.setDraft(getFullPath("Fresh.cppm"),
                 "export module Fresh;\nexport int fresh() { return 7; }\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), Dirty);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Fresh"));
}

TEST_F(PrerequisiteModulesTests, AModuleUnitThatIsEditedRepeatedlyInTheEditor) {
  // The text of an open file lives in a file system that is gone after each
  // request, and the scanner keeps what it read: a later scan of the same file
  // must read its new text, not the text of the earlier one (it crashed with
  // "Buffer is not null terminated").
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Use.cpp", "import Fresh;\n");
  SmallString<256> Fresh(TestDir);
  llvm::sys::path::append(Fresh, "Fresh.cppm");

  FileSystemWithDrafts Dirty(FS);
  auto MDB = CDB.getProjectModules(getFullPath("Use.cpp"));
  ASSERT_TRUE(MDB);
  MDB->setFileSystem(Dirty);
  for (unsigned I = 0; I < 12; ++I) {
    std::string Name = "Fresh" + std::to_string(I);
    Dirty.setDraft(Fresh, "export module " + Name + ";\n" +
                              std::string(I * 37, '\n') + "export int f();\n");
    EXPECT_EQ(MDB->getModuleNameForSource(Fresh), Name);
  }
}

TEST_F(PrerequisiteModulesTests, AModuleUnitThatExistsOnlyInTheEditor) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Use.cpp", "import Fresh;\n");

  // A new file that was not saved yet: it is not on disk at all.
  FileSystemWithDrafts Dirty(FS);
  SmallString<256> Fresh(TestDir);
  llvm::sys::path::append(Fresh, "Fresh.cppm");
  Dirty.setDraft(Fresh,
                 "export module Fresh;\nexport int fresh() { return 7; }\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), Dirty);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Fresh"));
}

TEST_F(PrerequisiteModulesTests, BuildSystemModulesThatAreMissingAreNotUsed) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-fmodule-file=M=/nonexistent/M.pcm");
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  // clangd scanned the project and built M itself.
  EXPECT_GT(CDB.getGlobalScanningCount(), 0u);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(StringRef(HSOpts.PrebuiltModuleFiles["M"]).ends_with(".pcm"));
  EXPECT_NE(HSOpts.PrebuiltModuleFiles["M"], "/nonexistent/M.pcm");
}

TEST_F(PrerequisiteModulesTests, BuildSystemModulesInAnUnreadableFormatAreNotUsed) {
  // A module file written by another version of the compiler cannot be read.
  SmallString<256> Bad(TestDir);
  llvm::sys::path::append(Bad, "bad.pcm");
  {
    std::error_code EC;
    llvm::raw_fd_ostream OS(Bad, EC);
    ASSERT_FALSE(EC);
    OS << "this is not a module file";
  }
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-fmodule-file=M=" + Bad.str().str());
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  EXPECT_GT(CDB.getGlobalScanningCount(), 0u);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_NE(HSOpts.PrebuiltModuleFiles["M"], Bad.str().str());
}

TEST_F(PrerequisiteModulesTests, BuildSystemModulesOlderThanTheirSourcesAreNotUsed) {
  BuiltModuleForM Built(*this, FS);
  ASSERT_FALSE(Built.Path.empty());

  // The module unit changes after the build system built its module file.
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-fmodule-file=M=" + Built.Path);
  CDB.addFile("M.cppm", "export module M;\nexport int changed();\n");
  CDB.addFile("Use.cpp", "import M;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  EXPECT_GT(CDB.getGlobalScanningCount(), 0u);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_NE(HSOpts.PrebuiltModuleFiles["M"], Built.Path);
}

// A do expression (P2806) in a module file: the module is built with the
// feature, the importer reads the function from the module file (as AST read
// from a file, with the do expression in its body) and uses its own do
// expressions next to it, without a diagnostic.
TEST_F(PrerequisiteModulesTests, ModuleWithADoExpression) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-std=c++29");
  CDB.addFile("M.cppm", R"cpp(export module M;
export inline int twice(int x) {
  return do [t = x] -> int {
    if (t < 0)
      do_return 0;
    do_return t * 2;
  };
}
)cpp");
  CDB.addFile("Use.cpp", R"cpp(import M;
int g(int n) { return twice(n) + do { do_return n; }; }
)cpp");

  ModulesBuilder Builder(CDB);
  ParseInputs Inputs = getInputs("Use.cpp", CDB);
  Inputs.ModulesManager = &Builder;
  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Inputs, DiagConsumer);
  ASSERT_TRUE(CI);
  auto Preamble = buildPreamble(getFullPath("Use.cpp"), *CI, Inputs,
                                /*InMemory=*/true, /*Callback=*/nullptr);
  ASSERT_TRUE(Preamble);
  ASSERT_TRUE(Preamble->RequiredModules);
  auto AST = ParsedAST::build(getFullPath("Use.cpp"), Inputs, std::move(CI), {},
                              Preamble);
  ASSERT_TRUE(AST);
  EXPECT_TRUE(findDecl(*AST, "twice").isFromASTFile());
  for (const auto &D : AST->getDiagnostics())
    EXPECT_NE(D.Severity, DiagnosticsEngine::Error) << D.Message;
}

TEST_F(PrerequisiteModulesTests, StandardLibraryModulesFromTheManifest) {
  // A toolchain with the manifest libc++ installs; the project does not have
  // the module unit of std in its compilation database.
  SmallString<256> ToolchainDir;
  ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("modules-toolchain", ToolchainDir));
  auto Cleanup = llvm::make_scope_exit(
      [&] { llvm::sys::fs::remove_directories(ToolchainDir); });
  auto Write = [&](llvm::StringRef Rel, llvm::StringRef Contents) {
    SmallString<256> Abs(ToolchainDir);
    llvm::sys::path::append(Abs, Rel);
    ASSERT_FALSE(llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Abs)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(Abs, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  Write("tc/lib/libc++.modules.json", R"json({
  "version": 1, "revision": 1,
  "modules": [
    {"logical-name": "std", "source-path": "../share/std.cppm", "is-std-library": true},
    {"logical-name": "std.compat", "source-path": "../share/std.compat.cppm", "is-std-library": true}
  ]
})json");
  Write("tc/share/std.cppm", "export module std;\nexport namespace std { inline int one() { return 1; } }\n");
  Write("tc/share/std.compat.cppm", "export module std.compat;\nexport import std;\n");

  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  SmallString<256> Compiler(ToolchainDir);
  llvm::sys::path::append(Compiler, "tc", "bin", "clang++");
  CDB.FakeCompiler = std::string(Compiler);
  CDB.addFile("Use.cpp", "import std.compat;\nint f() { return std::one(); }\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("std"));
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("std.compat"));

  auto Inputs = getInputs("Use.cpp", CDB);
  auto Invocation = buildCompilerInvocation(Inputs, DiagConsumer);
  EXPECT_TRUE(Info->canReuse(*Invocation, FS.view(TestDir)));
}

TEST_F(PrerequisiteModulesTests, StandardLibraryManifestBehindASymlink) {
  // lib/<triple> of the toolchain is a symlink to the library directory of
  // another tree (a development build of libc++), whose manifest names its
  // sources relative to where it really is: '../share' there, which is not the
  // sibling 'share' of the symlink's location.
  SmallString<256> ToolchainDir;
  ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("modules-toolchain", ToolchainDir));
  auto Cleanup = llvm::make_scope_exit(
      [&] { llvm::sys::fs::remove_directories(ToolchainDir); });
  auto Write = [&](llvm::StringRef Rel, llvm::StringRef Contents) {
    SmallString<256> Abs(ToolchainDir);
    llvm::sys::path::append(Abs, Rel);
    ASSERT_FALSE(llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Abs)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(Abs, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  Write("real/lib/libc++.modules.json", R"json({
  "version": 1, "revision": 1,
  "modules": [
    {"logical-name": "std", "source-path": "../share/std.cppm", "is-std-library": true}
  ]
})json");
  Write("real/share/std.cppm", "export module std;\nexport namespace std { inline int one() { return 1; } }\n");
  SmallString<256> RealLib(ToolchainDir), TripleLink(ToolchainDir);
  llvm::sys::path::append(RealLib, "real", "lib");
  llvm::sys::path::append(TripleLink, "tc", "lib");
  ASSERT_FALSE(llvm::sys::fs::create_directories(TripleLink));
  llvm::sys::path::append(TripleLink, "x86_64-unknown-linux-gnu");
  ASSERT_FALSE(llvm::sys::fs::create_link(RealLib, TripleLink));

  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  SmallString<256> Compiler(ToolchainDir);
  llvm::sys::path::append(Compiler, "tc", "bin", "clang++");
  CDB.FakeCompiler = std::string(Compiler);
  CDB.addFile("Use.cpp", "import std;\nint f() { return std::one(); }\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("std"));
}

TEST_F(PrerequisiteModulesTests, StandardLibraryModulesAreBuiltWithTheFlagsOfTheImporter) {
  // The module unit of std is listed by the project's own build system with
  // other flags than the unit that imports it (a build system keeps one
  // command per target; the one of the importer has -DFLAVOR): the BMI of std
  // must be built with the flags of the importer, or it is rejected there.
  SmallString<256> ToolchainDir;
  ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("modules-toolchain", ToolchainDir));
  auto Cleanup = llvm::make_scope_exit(
      [&] { llvm::sys::fs::remove_directories(ToolchainDir); });
  auto Write = [&](llvm::StringRef Rel, llvm::StringRef Contents) {
    SmallString<256> Abs(ToolchainDir);
    llvm::sys::path::append(Abs, Rel);
    ASSERT_FALSE(llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Abs)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(Abs, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  Write("tc/lib/libc++.modules.json", R"json({
  "version": 1, "revision": 1,
  "modules": [
    {"logical-name": "std", "source-path": "../share/std.cppm", "is-std-library": true}
  ]
})json");
  // Only a build with the flag of the importer declares the module with the
  // function the importer calls.
  Write("tc/share/std.cppm",
        "export module std;\n#ifdef FLAVOR\nexport namespace std { inline int one() { return 1; } }\n#endif\n");

  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  SmallString<256> Compiler(ToolchainDir);
  llvm::sys::path::append(Compiler, "tc", "bin", "clang++");
  CDB.FakeCompiler = std::string(Compiler);
  // The database lists std.cppm of the toolchain too, without the flag.
  CDB.addFile("tc/share/std.cppm", "export module std;\n");
  CDB.FlagOfFileSuffix["Use.cpp"] = "-DFLAVOR";
  CDB.addFile("Use.cpp", "import std;\nint f() { return std::one(); }\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("std"));

  auto Inputs = getInputs("Use.cpp", CDB);
  auto Invocation = buildCompilerInvocation(Inputs, DiagConsumer);
  EXPECT_TRUE(Info->canReuse(*Invocation, FS.view(TestDir)));
}

TEST_F(PrerequisiteModulesTests, StandardLibraryModulesOfImportersWithDifferentFlags) {
  // Two units that import std with different flags (two targets of a project)
  // share one ModulesBuilder: each one must get a BMI of std that its own
  // invocation can use, whatever order they are asked in.
  SmallString<256> ToolchainDir;
  ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("modules-toolchain", ToolchainDir));
  auto Cleanup = llvm::make_scope_exit(
      [&] { llvm::sys::fs::remove_directories(ToolchainDir); });
  auto Write = [&](llvm::StringRef Rel, llvm::StringRef Contents) {
    SmallString<256> Abs(ToolchainDir);
    llvm::sys::path::append(Abs, Rel);
    ASSERT_FALSE(llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Abs)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(Abs, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  Write("tc/lib/libc++.modules.json", R"json({
  "version": 1, "revision": 1,
  "modules": [
    {"logical-name": "std", "source-path": "../share/std.cppm", "is-std-library": true}
  ]
})json");
  Write("tc/share/std.cppm",
        "export module std;\n#ifdef FLAVOR\nexport namespace std { inline int one() { return 1; } }\n"
        "#else\nexport namespace std { inline int two() { return 2; } }\n#endif\n");

  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  SmallString<256> Compiler(ToolchainDir);
  llvm::sys::path::append(Compiler, "tc", "bin", "clang++");
  CDB.FakeCompiler = std::string(Compiler);
  CDB.FlagOfFileSuffix["UseA.cpp"] = "-DFLAVOR";
  CDB.addFile("UseA.cpp", "import std;\nint f() { return std::one(); }\n");
  CDB.addFile("UseB.cpp", "import std;\nint g() { return std::two(); }\n");

  ModulesBuilder Builder(CDB);
  for (llvm::StringRef Name : {"UseA.cpp", "UseB.cpp", "UseA.cpp", "UseB.cpp"}) {
    ParseInputs Inputs = getInputs(Name, CDB);
    Inputs.ModulesManager = &Builder;
    std::unique_ptr<CompilerInvocation> CI =
        buildCompilerInvocation(Inputs, DiagConsumer);
    ASSERT_TRUE(CI) << Name.str();
    auto Preamble = buildPreamble(getFullPath(Name), *CI, Inputs,
                                  /*InMemory=*/true, /*Callback=*/nullptr);
    ASSERT_TRUE(Preamble) << Name.str();
    ASSERT_TRUE(Preamble->RequiredModules) << Name.str();
    auto AST = ParsedAST::build(getFullPath(Name), Inputs, std::move(CI), {}, Preamble);
    ASSERT_TRUE(AST) << Name.str();
    // The importer sees the function that its own flags select in std, and
    // its file has no error (a BMI built with the other flags would reject
    // the import, or lack the function).
    const bool IsA = Name == "UseA.cpp";
    EXPECT_TRUE(findDecl(*AST, IsA ? "std::one" : "std::two").isFromASTFile()) << Name.str();
    for (const auto &D : AST->getDiagnostics())
      EXPECT_NE(D.Severity, DiagnosticsEngine::Error) << Name.str() << ": " << D.Message;
  }
}

TEST_F(PrerequisiteModulesTests, CompleteTheNameOfAModuleInAnImport) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Miracle.cppm", "export module Miracle;\n");
  CDB.addFile("Meta.cppm", "export module Miracle.Meta;\nexport import :Access;\n");
  CDB.addFile("Alpha.cppm", "export module Alpha;\n");
  CDB.addUnlistedFile("Fresh.cppm", "export module Fresh;\n");
  ModulesBuilder Builder(CDB);

  using Names = std::set<std::string>;
  // The prefix: modules that match it, the unlisted unit included.
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "A.cpp", "import Mir^;\n")),
            (Names{"Miracle", "Miracle.Meta"}));
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "B.cpp", "import Fre^\n")),
            (Names{"Fresh"}));
  // Nothing typed yet, after `export`, and indented: every module.
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "C.cpp", "import ^\n")),
            (Names{"Alpha", "Fresh", "Miracle", "Miracle.Meta"}));
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "D.cpp", "export import Alp^\n")),
            (Names{"Alpha"}));
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "E.cpp", "  \t import Alp^\n")),
            (Names{"Alpha"}));
  // A dotted name replaces everything typed, from the first character of the name.
  Range Token;
  auto Dotted = completeAt(CDB, &Builder, "F.cpp", "import Miracle.Me^\n", &Token);
  EXPECT_EQ(moduleNames(Dotted), (Names{"Miracle.Meta"}));
  EXPECT_EQ(Token.start.line, 0);
  EXPECT_EQ(Token.start.character, 7);
  EXPECT_EQ(Token.end.character, 17);
  // On the second line, after other code.
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "G.cpp", "import Alpha;\nimport Mi^\n")),
            (Names{"Miracle", "Miracle.Meta"}));
}

TEST_F(PrerequisiteModulesTests, CompleteTheNameOfAPartitionInAnImport) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Part.cppm", "export module Miracle:Access;\n");
  CDB.addFile("Part2.cppm", "export module Miracle:Alloc;\n");
  CDB.addFile("Other.cppm", "export module Other:Thing;\n");
  ModulesBuilder Builder(CDB);

  using Names = std::set<std::string>;
  // In a unit of Miracle: the partitions of Miracle, without the module name,
  // replacing what comes after the colon.
  Range Token;
  auto In = completeAt(CDB, &Builder, "Unit.cppm",
                       "export module Miracle;\nexport import :Al^;\n", &Token);
  EXPECT_EQ(moduleNames(In), (Names{"Alloc"}));
  EXPECT_EQ(Token.start.line, 1);
  EXPECT_EQ(Token.start.character, 15); // after the colon
  EXPECT_EQ(moduleNames(completeAt(CDB, &Builder, "Unit2.cppm",
                                   "export module Miracle;\nimport :^;\n")),
            (Names{"Access", "Alloc"}));
  // The partitions are not offered as modules, and the unit does not import itself.
  EXPECT_TRUE(moduleNames(completeAt(CDB, &Builder, "Unit3.cppm",
                                     "export module Miracle;\nimport ^;\n")).empty());
  // Outside a module unit there is no module to name partitions of.
  EXPECT_TRUE(moduleNames(completeAt(CDB, &Builder, "Plain.cpp", "import :^\n")).empty());
}

TEST_F(PrerequisiteModulesTests, NoModuleNamesOutsideAnImportName) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Miracle.cppm", "export module Miracle;\n");
  ModulesBuilder Builder(CDB);

  // A header unit, a mid-line import, a comment, an identifier that only starts
  // like the keyword, the cursor in the keyword: not the name of a module.
  for (llvm::StringRef Contents :
       {"import <Mir^>\n", "import \"Mir^\"\n", "int x; import Mir^\n", "// import Mir^\n",
        "importer Mir^\n", "impor^\n", "import^\n", "int importMir^\n",
        "module Mir^;\n", "int y = import Mir^\n"})
    EXPECT_TRUE(moduleNames(completeAt(CDB, &Builder, "H.cpp", Contents)).empty())
        << Contents.str();
  // A line that continues the previous one is not a directive.
  EXPECT_TRUE(moduleNames(completeAt(CDB, &Builder, "I.cpp", "#define X \\\nimport Mir^\n")).empty());
  // Without the modules manager there is nothing to offer.
  EXPECT_TRUE(moduleNames(completeAt(CDB, nullptr, "J.cpp", "import Mir^\n")).empty());
}

TEST_F(PrerequisiteModulesTests, ModuleUnitsThatTheDatabaseDoesNotList) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  // The build system has not seen these yet: a module unit next to the listed
  // files and one in a directory below, and an interface unit in a .cpp file.
  CDB.addFile("Use.cpp", "import Fresh;\nimport Fresh.Part;\nimport InCpp;\n");
  CDB.addUnlistedFile("Fresh.cppm", "export module Fresh;\nexport import Fresh.Part;\n");
  CDB.addUnlistedFile("sub/Part.ixx", "export module Fresh.Part;\n");
  CDB.addUnlistedFile("InCpp.cpp", "// comment\nexport module InCpp;\n");
  // Not a module unit, and a build directory: ignored.
  CDB.addUnlistedFile("plain.cpp", "int x;\n");
  CDB.addUnlistedFile("build/Stale.cppm", "export module Fresh;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Fresh"));
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Fresh.Part"));
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("InCpp"));
}

TEST_F(PrerequisiteModulesTests, ScansOfUnchangedFilesAreKeptBetweenRequests) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");

  ModulesBuilder Builder(CDB);
  {
    auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
    HeaderSearchOptions HSOpts(TestDir);
    Info->adjustHeaderSearchOptions(HSOpts);
    EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("M"));
  }

  // The module unit now declares another module and the importer follows: the
  // cached scan of M.cppm must not be used for the old name.
  CDB.addFile("M.cppm", "export module M2;\n");
  CDB.addFile("Use.cpp", "import M2;\n");
  {
    auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
    ASSERT_TRUE(Info);
    HeaderSearchOptions HSOpts(TestDir);
    Info->adjustHeaderSearchOptions(HSOpts);
    EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("M2"));
    EXPECT_FALSE(HSOpts.PrebuiltModuleFiles.count("M"));
  }

  // A module unit that appears after an earlier request is found.
  CDB.addUnlistedFile("sub/Late.cppm", "export module Late;\n");
  CDB.addFile("Use.cpp", "import M2;\nimport Late;\n");
  {
    auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
    ASSERT_TRUE(Info);
    HeaderSearchOptions HSOpts(TestDir);
    Info->adjustHeaderSearchOptions(HSOpts);
    EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Late"));
  }

  // And one that is deleted is not used any more.
  llvm::sys::fs::remove(getFullPath("sub/Late.cppm"));
  CDB.addFile("Use.cpp", "import Late;\n");
  {
    auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
    ASSERT_TRUE(Info);
    HeaderSearchOptions HSOpts(TestDir);
    Info->adjustHeaderSearchOptions(HSOpts);
    EXPECT_FALSE(HSOpts.PrebuiltModuleFiles.count("Late"));
  }
}

// The module files that take time to build are reported (to be shown as the
// progress of the language server); the ones that are reused are not.
TEST_F(PrerequisiteModulesTests, BuildingModuleFilesIsReported) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB.addFile("Use.cpp", "import N;\n");

  auto Activity = std::make_shared<ModulesActivity>();
  std::mutex Mu;
  std::vector<std::pair<ModulesActivity::Phase, ModulesActivity::State>> Events;
  Activity->setListener(
      [&](ModulesActivity::Phase P, const ModulesActivity::State &S) {
        std::lock_guard<std::mutex> Lock(Mu);
        Events.emplace_back(P, S);
      });

  ModulesBuilder Builder(CDB, Activity);
  // The module files live as long as their users hold them.
  auto Held = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Held);
  {
    std::lock_guard<std::mutex> Lock(Mu);
    // One report when a module starts to build, one when it is built: M, then N.
    ASSERT_EQ(Events.size(), 4u);
    std::set<std::string> Built;
    for (const auto &[P, S] : Events) {
      EXPECT_EQ(P, ModulesActivity::Phase::Building);
      EXPECT_EQ(S.Enqueued, 2u);
      Built.insert(S.Current);
    }
    EXPECT_EQ(Built, (std::set<std::string>{"M", "N"}));
    EXPECT_EQ(Events[0].second.Completed, 0u);
    EXPECT_EQ(Events[0].second.Current, "M");
    EXPECT_FALSE(Events[0].second.idle());
    // The last one ends the progress.
    EXPECT_TRUE(Events.back().second.idle());
    EXPECT_EQ(Events.back().second.Completed, 2u);
    Events.clear();
  }

  // Nothing is built again, so nothing is reported.
  ASSERT_TRUE(Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS));
  std::lock_guard<std::mutex> Lock(Mu);
  EXPECT_TRUE(Events.empty());
}

// Records the errors of the last diagnostics of each file.
class ErrorRecorder : public ClangdServer::Callbacks {
public:
  void onDiagnosticsReady(PathRef File, llvm::StringRef Version,
                          llvm::ArrayRef<Diag> Diagnostics) override {
    std::lock_guard<std::mutex> Lock(Mutex);
    std::vector<std::string> &Errors = Last[File];
    Errors.clear();
    for (const Diag &D : Diagnostics)
      if (D.Severity >= DiagnosticsEngine::Error)
        Errors.push_back(D.Message);
  }

  std::vector<std::string> errors(PathRef File) {
    std::lock_guard<std::mutex> Lock(Mutex);
    return Last[File];
  }

private:
  std::mutex Mutex;
  llvm::StringMap<std::vector<std::string>> Last;
};

TEST_F(PrerequisiteModulesTests, EditsOfAModuleUnitReachItsOpenImporters) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\nexport int g();\n");
  CDB.addFile("Use.cpp", "import M;\nint f() { return g(); }\n");

  ModulesBuilder Builder(CDB);
  ClangdServer::Options Opts = ClangdServer::optsForTest();
  Opts.ModulesManager = &Builder;
  ErrorRecorder Recorder;
  ClangdServer Server(CDB, FS, Opts, &Recorder);

  std::string UsePath = getFullPath("Use.cpp");
  runAddDocument(Server, UsePath, "import M;\nint f() { return g(); }\n");
  EXPECT_THAT(Recorder.errors(UsePath), ::testing::IsEmpty());

  // The module unit is edited on disk (and saved by the editor): g is gone. The
  // file keeps its size, so that only its time tells that it changed.
  CDB.addFile("M.cppm", "export module M;\nexport int h();\n");
  Server.reparseOpenFilesIfNeeded([](llvm::StringRef) { return true; });
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Recorder.errors(UsePath), ::testing::Not(::testing::IsEmpty()));

  // A change that the editor reports as a file event (another tool, a branch
  // switch) reaches the importer too.
  CDB.addFile("M.cppm", "export module M;\nexport int g();\nexport int h2();\n");
  DidChangeWatchedFilesParams Event;
  Event.changes.push_back(
      {URIForFile::canonicalize(getFullPath("M.cppm"), TestDir),
       FileChangeType::Changed});
  Server.onFileEvent(Event);
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Recorder.errors(UsePath), ::testing::IsEmpty());
}

TEST_F(PrerequisiteModulesTests, ModulesThatExistAreUsedWhenAnotherIsMissing) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\nimport Missing;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  // M is available, so that the only error is the module that does not exist.
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("M"));
  EXPECT_FALSE(HSOpts.PrebuiltModuleFiles.count("Missing"));
  // The preamble is built again next time: the missing module may exist then.
  auto Invocation =
      buildCompilerInvocation(getInputs("Use.cpp", CDB), DiagConsumer);
  EXPECT_FALSE(Info->canReuse(*Invocation, FS.view(TestDir)));
}

TEST_F(PrerequisiteModulesTests, ModuleThatImportsAMissingModuleIsNotBuilt) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  // M exists, but a module that it needs does not (a third-party module whose
  // interface is not in the database, e.g. std of a removed toolchain). This used
  // to ask the database for the command of an empty file name.
  CDB.addFile("M.cppm", "export module M;\nimport Missing;\n");
  CDB.addFile("Use.cpp", "import M;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  if (Info) {
    HeaderSearchOptions HSOpts(TestDir);
    Info->adjustHeaderSearchOptions(HSOpts);
    EXPECT_FALSE(HSOpts.PrebuiltModuleFiles.count("Missing"));
  }
}

TEST_F(PrerequisiteModulesTests, UnsavedEditsOfAModuleUnitReachItsOpenImporters) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\nexport int g();\n");
  CDB.addFile("Use.cpp", "import M;\nint f() { return g(); }\n");

  ModulesBuilder Builder(CDB);
  ClangdServer::Options Opts = ClangdServer::optsForTest();
  Opts.ModulesManager = &Builder;
  ErrorRecorder Recorder;
  ClangdServer Server(CDB, FS, Opts, &Recorder);

  std::string UsePath = getFullPath("Use.cpp");
  std::string MPath = getFullPath("M.cppm");
  runAddDocument(Server, MPath, "export module M;\nexport int g();\n");
  runAddDocument(Server, UsePath, "import M;\nint f() { return g(); }\n");
  EXPECT_THAT(Recorder.errors(UsePath), ::testing::IsEmpty());

  // The edit is only in the editor's buffer: the file on disk still declares g.
  runAddDocument(Server, MPath, "export module M;\nexport int h();\n");
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Recorder.errors(UsePath), ::testing::Not(::testing::IsEmpty()));

  runAddDocument(Server, MPath, "export module M;\nexport int g();\nexport int k();\n");
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Recorder.errors(UsePath), ::testing::IsEmpty());
}

// A directory with module units and no compilation database at all (a scratch
// project, an example): the units are found below the workspace and parsed
// with the fallback command.
TEST_F(PrerequisiteModulesTests, ModulesOfAProjectWithoutACompilationDatabase) {
  auto Write = [&](llvm::StringRef Path, llvm::StringRef Contents) {
    SmallString<256> AbsPath(TestDir);
    llvm::sys::path::append(AbsPath, Path);
    ASSERT_FALSE(llvm::sys::fs::create_directories(
        llvm::sys::path::parent_path(AbsPath)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(AbsPath, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  Write("lib/M.cppm", "export module M;\nexport import :P;\n");
  Write("lib/MP.cppm", "export module M:P;\nexport int g();\n");
  Write("app/Use.cpp", "import M;\nint f() { return g(); }\n");

  DirectoryBasedGlobalCompilationDatabase::Options CDBOpts(FS);
  CDBOpts.WorkspaceRoot = TestDir.str().str();
  DirectoryBasedGlobalCompilationDatabase CDB(CDBOpts);
  ModulesBuilder Builder(CDB);

  std::string UsePath = getFullPath("app/Use.cpp");
  auto Known = Builder.getKnownModules(UsePath, FS);
  EXPECT_THAT(Known.Names, ::testing::IsSupersetOf({"M", "M:P"}));
  EXPECT_THAT(Builder.getProjectSourceDirectories(UsePath, FS),
              ::testing::Contains(std::string(TestDir)));
  EXPECT_THAT(Builder.getProjectSourceFiles(UsePath, FS),
              ::testing::IsSupersetOf({getFullPath("lib/M.cppm"),
                                       getFullPath("lib/MP.cppm")}));

  // The file imports M: its module file is built with the fallback command.
  auto Info = Builder.buildPrerequisiteModulesFor(UsePath, FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("M"));
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("M:P"));
}

// The search for module units that the database does not list is bounded: the
// neighbours of the importing file are found even when the workspace is a tree
// of more directories than the search visits.
TEST_F(PrerequisiteModulesTests, NeighboursAreFoundInAHugeWorkspace) {
  auto Write = [&](llvm::StringRef Path, llvm::StringRef Contents) {
    SmallString<256> AbsPath(TestDir);
    llvm::sys::path::append(AbsPath, Path);
    ASSERT_FALSE(llvm::sys::fs::create_directories(
        llvm::sys::path::parent_path(AbsPath)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(AbsPath, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  // More directories at the first level than the search visits: the level of
  // the importing file (the second) is never reached by a search from the root.
  for (unsigned I = 0; I != 4100; ++I) {
    SmallString<256> Dir(TestDir);
    llvm::sys::path::append(Dir, llvm::formatv("d{0:4}", I).str());
    ASSERT_FALSE(llvm::sys::fs::create_directory(Dir));
  }
  Write("zz/sub/Near.cppm", "export module Near;\nexport int near();\n");
  Write("zz/sub/Use.cpp", "import Near;\nint f() { return near(); }\n");

  DirectoryBasedGlobalCompilationDatabase::Options CDBOpts(FS);
  CDBOpts.WorkspaceRoot = TestDir.str().str();
  DirectoryBasedGlobalCompilationDatabase CDB(CDBOpts);
  ModulesBuilder Builder(CDB);

  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("zz/sub/Use.cpp"), FS);
  ASSERT_TRUE(Info);
  HeaderSearchOptions HSOpts(TestDir);
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("Near"));
}

// A clangd of a build tree has no libc++ next to it: the toolchain the user
// told it to trust (--query-driver) is the one of a file without a compilation
// database, for its includes as for `import std;`.
TEST_F(PrerequisiteModulesTests, FallbackToolchainIsTheTrustedDriverWithLibcxx) {
  auto Touch = [&](llvm::StringRef Path, bool Executable) {
    SmallString<256> AbsPath(TestDir);
    llvm::sys::path::append(AbsPath, Path);
    ASSERT_FALSE(llvm::sys::fs::create_directories(
        llvm::sys::path::parent_path(AbsPath)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(AbsPath, EC);
    ASSERT_FALSE(EC);
    OS << "{}\n";
    OS.close();
    if (Executable)
      ASSERT_FALSE(llvm::sys::fs::setPermissions(
          AbsPath, llvm::sys::fs::perms::all_all));
  };
  // A toolchain with libc++ and its modules, and one without.
  Touch("with/bin/clang++", true);
  Touch("with/lib/libc++.modules.json", false);
  Touch("with/include/c++/v1/vector", false);
  Touch("without/bin/clang++", true);
  std::string With = getFullPath("with/bin/clang++");
  std::string Without = getFullPath("without/bin/clang++");

  EXPECT_EQ(fallbackToolchainDriver({"/usr/bin/**/clang-*", Without, With}),
            With);
  EXPECT_EQ(fallbackToolchainDriver({"/usr/bin/**/clang-*", Without}), "");
  EXPECT_EQ(fallbackToolchainDriver({}), "");

  DirectoryBasedGlobalCompilationDatabase::Options CDBOpts(FS);
  CDBOpts.FallbackDriver = With;
  DirectoryBasedGlobalCompilationDatabase CDB(CDBOpts);
  tooling::CompileCommand Cmd = CDB.getFallbackCommand((TestDir + "/a.cpp").str());
  ASSERT_FALSE(Cmd.CommandLine.empty());
  EXPECT_EQ(Cmd.CommandLine.front(), With);
  EXPECT_THAT(Cmd.CommandLine, ::testing::Contains("-stdlib=libc++"));
  EXPECT_THAT(Cmd.CommandLine,
              ::testing::Contains(getFullPath("with/include/c++/v1")));
}

TEST_F(PrerequisiteModulesTests, UnusableBuildSystemModulesAreDroppedFromTheInvocation) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  // A module file that is not usable and a module that clangd cannot build.
  CDB.ExtraClangFlags.push_back("-fmodule-file=Gone=/nonexistent/Gone.pcm");
  CDB.addFile("Use.cpp", "import Gone;\n");

  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info);
  // The file must not load the stale module file (that is a fatal error): the
  // import finds no module, which is an ordinary error.
  HeaderSearchOptions HSOpts(TestDir);
  HSOpts.PrebuiltModuleFiles["Gone"] = "/nonexistent/Gone.pcm";
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_FALSE(HSOpts.PrebuiltModuleFiles.count("Gone"));
}

TEST_F(PrerequisiteModulesTests, ModuleWithoutDepTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("foo.h", R"cpp(
inline void foo() {}
  )cpp");

  CDB.addFile("M.cppm", R"cpp(
module;
#include "foo.h"
export module M;
  )cpp");

  ModulesBuilder Builder(CDB);

  auto MInfo = Builder.buildPrerequisiteModulesFor(getFullPath("M.cppm"), FS);
  EXPECT_TRUE(MInfo);

  // Nothing should be built since M doesn't dependent on anything.
  HeaderSearchOptions HSOpts;
  MInfo->adjustHeaderSearchOptions(HSOpts);
  EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.empty());

  auto Invocation =
      buildCompilerInvocation(getInputs("M.cppm", CDB), DiagConsumer);
  EXPECT_TRUE(MInfo->canReuse(*Invocation, FS.view(TestDir)));
}

TEST_F(PrerequisiteModulesTests, ModuleWithArgumentPatch) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.ExtraClangFlags.push_back("-invalid-unknown-flag");

  CDB.addFile("Dep.cppm", R"cpp(
export module Dep;
  )cpp");

  CDB.addFile("M.cppm", R"cpp(
export module M;
import Dep;
  )cpp");

  // An invalid flag will break the module compilation and the
  // getRequiredModules would return an empty array
  auto ProjectModules = CDB.getProjectModules(getFullPath("M.cppm"));
  EXPECT_TRUE(
      ProjectModules->getRequiredModules(getFullPath("M.cppm")).empty());

  // Set the mangler to filter out the invalid flag
  ProjectModules->setCommandMangler([](tooling::CompileCommand &Command,
                                       PathRef) {
    auto const It = llvm::find(Command.CommandLine, "-invalid-unknown-flag");
    Command.CommandLine.erase(It);
  });

  // And now it returns a non-empty list of required modules since the
  // compilation succeeded
  EXPECT_FALSE(
      ProjectModules->getRequiredModules(getFullPath("M.cppm")).empty());
}

TEST_F(PrerequisiteModulesTests, ModuleWithDepTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("foo.h", R"cpp(
inline void foo() {}
  )cpp");

  CDB.addFile("M.cppm", R"cpp(
module;
#include "foo.h"
export module M;
  )cpp");

  CDB.addFile("N.cppm", R"cpp(
export module N;
import :Part;
import M;
  )cpp");

  CDB.addFile("N-part.cppm", R"cpp(
// Different module name with filename intentionally.
export module N:Part;
  )cpp");

  ModulesBuilder Builder(CDB);

  auto NInfo = Builder.buildPrerequisiteModulesFor(getFullPath("N.cppm"), FS);
  EXPECT_TRUE(NInfo);

  ParseInputs NInput = getInputs("N.cppm", CDB);
  std::unique_ptr<CompilerInvocation> Invocation =
      buildCompilerInvocation(NInput, DiagConsumer);
  // Test that `PrerequisiteModules::canReuse` works basically.
  EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

  {
    // Check that
    // `PrerequisiteModules::adjustHeaderSearchOptions(HeaderSearchOptions&)`
    // can appending HeaderSearchOptions correctly.
    HeaderSearchOptions HSOpts;
    NInfo->adjustHeaderSearchOptions(HSOpts);

    EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("M"));
    EXPECT_TRUE(HSOpts.PrebuiltModuleFiles.count("N:Part"));
  }

  {
    // Check that
    // `PrerequisiteModules::adjustHeaderSearchOptions(HeaderSearchOptions&)`
    // can replace HeaderSearchOptions correctly.
    HeaderSearchOptions HSOpts;
    HSOpts.PrebuiltModuleFiles["M"] = "incorrect_path";
    HSOpts.PrebuiltModuleFiles["N:Part"] = "incorrect_path";
    NInfo->adjustHeaderSearchOptions(HSOpts);

    EXPECT_TRUE(StringRef(HSOpts.PrebuiltModuleFiles["M"]).ends_with(".pcm"));
    EXPECT_TRUE(
        StringRef(HSOpts.PrebuiltModuleFiles["N:Part"]).ends_with(".pcm"));
  }
}

TEST_F(PrerequisiteModulesTests, ReusabilityTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("foo.h", R"cpp(
inline void foo() {}
  )cpp");

  CDB.addFile("M.cppm", R"cpp(
module;
#include "foo.h"
export module M;
  )cpp");

  CDB.addFile("N.cppm", R"cpp(
export module N;
import :Part;
import M;
  )cpp");

  CDB.addFile("N-part.cppm", R"cpp(
// Different module name with filename intentionally.
export module N:Part;
  )cpp");

  ModulesBuilder Builder(CDB);

  auto NInfo = Builder.buildPrerequisiteModulesFor(getFullPath("N.cppm"), FS);
  EXPECT_TRUE(NInfo);
  EXPECT_TRUE(NInfo);

  ParseInputs NInput = getInputs("N.cppm", CDB);
  std::unique_ptr<CompilerInvocation> Invocation =
      buildCompilerInvocation(NInput, DiagConsumer);
  EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

  // Test that we can still reuse the NInfo after we touch a unrelated file.
  {
    CDB.addFile("L.cppm", R"cpp(
module;
#include "foo.h"
export module L;
export int ll = 43;
  )cpp");
    EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

    CDB.addFile("bar.h", R"cpp(
inline void bar() {}
inline void bar(int) {}
  )cpp");
    EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));
  }

  // Test that we can't reuse the NInfo after we touch a related file.
  {
    CDB.addFile("M.cppm", R"cpp(
module;
#include "foo.h"
export module M;
export int mm = 44;
  )cpp");
    EXPECT_FALSE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

    NInfo = Builder.buildPrerequisiteModulesFor(getFullPath("N.cppm"), FS);
    EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

    CDB.addFile("foo.h", R"cpp(
inline void foo() {}
inline void foo(int) {}
  )cpp");
    EXPECT_FALSE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

    NInfo = Builder.buildPrerequisiteModulesFor(getFullPath("N.cppm"), FS);
    EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));
  }

  CDB.addFile("N-part.cppm", R"cpp(
export module N:Part;
// Intentioned to make it uncompilable.
export int NPart = 4LIdjwldijaw
  )cpp");
  EXPECT_FALSE(NInfo->canReuse(*Invocation, FS.view(TestDir)));
  NInfo = Builder.buildPrerequisiteModulesFor(getFullPath("N.cppm"), FS);
  EXPECT_TRUE(NInfo);
  EXPECT_FALSE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

  CDB.addFile("N-part.cppm", R"cpp(
export module N:Part;
export int NPart = 43;
  )cpp");
  EXPECT_TRUE(NInfo);
  EXPECT_FALSE(NInfo->canReuse(*Invocation, FS.view(TestDir)));
  NInfo = Builder.buildPrerequisiteModulesFor(getFullPath("N.cppm"), FS);
  EXPECT_TRUE(NInfo);
  EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

  // Test that if we changed the modification time of the file, the module files
  // info is still reusable if its content doesn't change.
  CDB.addFile("N-part.cppm", R"cpp(
export module N:Part;
export int NPart = 43;
  )cpp");
  EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));

  CDB.addFile("N.cppm", R"cpp(
export module N;
import :Part;
import M;

export int nn = 43;
  )cpp");
  // NInfo should be reusable after we change its content.
  EXPECT_TRUE(NInfo->canReuse(*Invocation, FS.view(TestDir)));
}

// An End-to-End test for modules.
TEST_F(PrerequisiteModulesTests, ParsedASTTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("A.cppm", R"cpp(
export module A;
export void printA();
  )cpp");

  CDB.addFile("Use.cpp", R"cpp(
import A;
)cpp");

  ModulesBuilder Builder(CDB);

  ParseInputs Use = getInputs("Use.cpp", CDB);
  Use.ModulesManager = &Builder;

  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Use, DiagConsumer);
  EXPECT_TRUE(CI);

  auto Preamble =
      buildPreamble(getFullPath("Use.cpp"), *CI, Use, /*InMemory=*/true,
                    /*Callback=*/nullptr);
  EXPECT_TRUE(Preamble);
  EXPECT_TRUE(Preamble->RequiredModules);

  auto AST = ParsedAST::build(getFullPath("Use.cpp"), Use, std::move(CI), {},
                              Preamble);
  EXPECT_TRUE(AST);

  const NamedDecl &D = findDecl(*AST, "printA");
  EXPECT_TRUE(D.isFromASTFile());
}

// An end to end test for code complete in modules
TEST_F(PrerequisiteModulesTests, CodeCompleteTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("A.cppm", R"cpp(
export module A;
export void printA();
  )cpp");

  llvm::StringLiteral UserContents = R"cpp(
import A;
void func() {
  print^
}
)cpp";

  CDB.addFile("Use.cpp", UserContents);
  Annotations Test(UserContents);

  ModulesBuilder Builder(CDB);

  ParseInputs Use = getInputs("Use.cpp", CDB);
  Use.ModulesManager = &Builder;

  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Use, DiagConsumer);
  EXPECT_TRUE(CI);

  auto Preamble =
      buildPreamble(getFullPath("Use.cpp"), *CI, Use, /*InMemory=*/true,
                    /*Callback=*/nullptr);
  EXPECT_TRUE(Preamble);
  EXPECT_TRUE(Preamble->RequiredModules);

  auto Result = codeComplete(getFullPath("Use.cpp"), Test.point(),
                             Preamble.get(), Use, {});
  EXPECT_FALSE(Result.Completions.empty());
  EXPECT_EQ(Result.Completions[0].Name, "printA");
}

TEST_F(PrerequisiteModulesTests, SignatureHelpTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("A.cppm", R"cpp(
export module A;
export void printA(int a);
  )cpp");

  llvm::StringLiteral UserContents = R"cpp(
import A;
void func() {
  printA(^);
}
)cpp";

  CDB.addFile("Use.cpp", UserContents);
  Annotations Test(UserContents);

  ModulesBuilder Builder(CDB);

  ParseInputs Use = getInputs("Use.cpp", CDB);
  Use.ModulesManager = &Builder;

  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Use, DiagConsumer);
  EXPECT_TRUE(CI);

  auto Preamble =
      buildPreamble(getFullPath("Use.cpp"), *CI, Use, /*InMemory=*/true,
                    /*Callback=*/nullptr);
  EXPECT_TRUE(Preamble);
  EXPECT_TRUE(Preamble->RequiredModules);

  auto Result = signatureHelp(getFullPath("Use.cpp"), Test.point(), *Preamble,
                              Use, MarkupKind::PlainText);
  EXPECT_FALSE(Result.signatures.empty());
  EXPECT_EQ(Result.signatures[0].label, "printA(int a) -> void");
  EXPECT_EQ(Result.signatures[0].parameters[0].labelString, "int a");
}

#if defined(__linux__)
// What clangd has in the temporary directory for the module files it builds.
class ModuleFilesDirectoryTests : public PrerequisiteModulesTests {
protected:
  void SetUp() override {
    PrerequisiteModulesTests::SetUp();
    if (const char *Old = ::getenv("TMPDIR"))
      OldTemporary = Old;
    Temporary = (TestDir + "/tmp").str();
    ::setenv("TMPDIR", Temporary.c_str(), /*overwrite=*/1);
    Root = Temporary + "/clangd/module_files";
    ASSERT_FALSE(llvm::sys::fs::create_directories(Root));
  }

  void TearDown() override {
    if (OldTemporary)
      ::setenv("TMPDIR", OldTemporary->c_str(), /*overwrite=*/1);
    else
      ::unsetenv("TMPDIR");
    PrerequisiteModulesTests::TearDown();
  }

  void addToRoot(llvm::StringRef Path, llvm::StringRef Contents = "") {
    std::string File = Root + "/" + Path.str();
    ASSERT_FALSE(
        llvm::sys::fs::create_directories(llvm::sys::path::parent_path(File)));
    std::error_code EC;
    llvm::raw_fd_ostream(File, EC) << Contents;
    ASSERT_FALSE(EC);
  }

  bool isInRoot(llvm::StringRef Path) {
    return llvm::sys::fs::exists(Root + "/" + Path);
  }

  // The entries of the directory, or all that is below it.
  std::vector<std::string> entries(llvm::StringRef Extension = "") {
    std::vector<std::string> Result;
    std::error_code EC;
    for (llvm::sys::fs::recursive_directory_iterator It(Root, EC), End;
         !EC && It != End; It.increment(EC))
      if (llvm::StringRef(It->path()).ends_with(Extension))
        Result.push_back(It->path());
    return Result;
  }

  // Another process, that has locked a file until it is killed.
  pid_t lockInAnotherProcess(llvm::StringRef Path) {
    std::string File = Root + "/" + Path.str();
    int Ready[2];
    if (::pipe(Ready))
      return -1;
    pid_t Child = ::fork();
    if (Child == 0) {
      struct flock Lock = {};
      Lock.l_type = F_WRLCK;
      Lock.l_whence = SEEK_SET;
      int FD = ::open(File.c_str(), O_RDWR);
      if (FD < 0 || ::fcntl(FD, F_SETLK, &Lock) ||
          ::write(Ready[1], "x", 1) != 1)
        ::_exit(1);
      while (true)
        ::pause();
    }
    ::close(Ready[1]);
    char Byte;
    bool Locked = ::read(Ready[0], &Byte, 1) == 1;
    ::close(Ready[0]);
    return Locked ? Child : -1;
  }

  // Whether another process finds the file locked.
  static bool isLockedForOthers(const std::string &File) {
    pid_t Child = ::fork();
    if (Child == 0) {
      struct flock Lock = {};
      Lock.l_type = F_WRLCK;
      Lock.l_whence = SEEK_SET;
      int FD = ::open(File.c_str(), O_RDWR);
      if (FD < 0)
        ::_exit(2);
      ::_exit(::fcntl(FD, F_SETLK, &Lock) == 0 ? 0 : 1);
    }
    int Status;
    return ::waitpid(Child, &Status, 0) == Child && WIFEXITED(Status) &&
           WEXITSTATUS(Status) == 1;
  }

  // Names of the kind that clangd gives its directories.
  const std::string EndedDir = "00-00-00-00-00-0e";
  const std::string EndedWithoutDirectoryDir = "00-00-00-00-00-ed";
  const std::string RunningDir = "00-00-00-00-00-0a";
  const std::string WithoutLockDir = "00-00-00-00-00-01";
  const std::string LinkDir = "00-00-00-00-00-02";

  std::string Temporary;
  std::string Root;
  std::optional<std::string> OldTemporary;
};

TEST_F(ModuleFilesDirectoryTests, NothingIsLeft) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB.addFile("Bad.cppm", "export module Bad;\nint Error = ;\n");
  CDB.addFile("Use.cpp", "import N;\n");
  CDB.addFile("UseBad.cpp", "import Bad;\n");
  {
    ModulesBuilder Builder(CDB);
    // The module that does not compile has no file and no directory.
    auto Bad =
        Builder.buildPrerequisiteModulesFor(getFullPath("UseBad.cpp"), FS);
    EXPECT_THAT(entries(), testing::SizeIs(2)) << "a directory and its lock";
    {
      auto Info =
          Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
      EXPECT_THAT(entries(".pcm"), testing::SizeIs(2));
      ASSERT_THAT(entries(".lock"), testing::SizeIs(1));
      // This is what tells other processes that the files are in use.
      EXPECT_TRUE(isLockedForOthers(entries(".lock").front()));

      // Another builder of this process does not take the files for abandoned,
      // and does not unlock the file when it looks for those that are.
      ModulesBuilder Other(CDB);
      auto OtherInfo =
          Other.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
      EXPECT_THAT(entries(".pcm"), testing::SizeIs(4));
      ASSERT_THAT(entries(".lock"), testing::SizeIs(1));
      EXPECT_TRUE(isLockedForOthers(entries(".lock").front()));
    }
    // The directory of a module file goes with the file.
    EXPECT_THAT(entries(), testing::SizeIs(2)) << "a directory and its lock";
  }
  EXPECT_THAT(entries(), testing::IsEmpty());
}

TEST_F(ModuleFilesDirectoryTests, FilesOfProcessesThatHaveEndedAreRemoved) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");

  // The process has ended.
  addToRoot(EndedDir + ".lock");
  addToRoot(EndedDir + "/M.cppm123-01/M.pcm", "content");
  addToRoot(EndedWithoutDirectoryDir + ".lock");
  // The process is running.
  addToRoot(RunningDir + ".lock");
  addToRoot(RunningDir + "/M.cppm123-01/M.pcm", "content");
  pid_t Running = lockInAnotherProcess(RunningDir + ".lock");
  ASSERT_GT(Running, 0);
  // Nothing tells whether the process is running.
  addToRoot(WithoutLockDir + "/M.pcm", "content");
  // Not a directory that clangd has created.
  addToRoot("../precious/file", "content");
  addToRoot(LinkDir + ".lock");
  ASSERT_FALSE(
      llvm::sys::fs::create_link(Root + "/../precious", Root + "/" + LinkDir));
  // Not lock files of a clangd. The first ones would stand for the directory
  // that has all of these, and for the one above it.
  addToRoot(".lock");
  addToRoot("..lock");
  addToRoot("...lock");
  addToRoot("Cargo.lock");
  addToRoot("Cargo/file", "content");

  {
    // There may be no room for a module file, nor for the preamble that is
    // built before it, until this is done.
    ModulesBuilder Builder(CDB);
    EXPECT_FALSE(isInRoot(EndedDir));
    EXPECT_FALSE(isInRoot(EndedDir + ".lock"));
    EXPECT_FALSE(isInRoot(EndedWithoutDirectoryDir + ".lock"));
    EXPECT_TRUE(isInRoot(RunningDir + "/M.cppm123-01/M.pcm"));
    EXPECT_TRUE(isInRoot(RunningDir + ".lock"));
    EXPECT_TRUE(isInRoot(WithoutLockDir + "/M.pcm"));
    EXPECT_TRUE(isInRoot("../precious/file"));
    EXPECT_TRUE(isInRoot("Cargo/file"));

    auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
    EXPECT_THAT(entries(".pcm"), testing::SizeIs(3))
        << "M, running and without-lock";
  }

  // The system unlocks the file of a process that is killed.
  ::kill(Running, SIGKILL);
  int Status;
  ASSERT_EQ(Running, ::waitpid(Running, &Status, 0));
  ModulesBuilder Builder(CDB);
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  EXPECT_FALSE(isInRoot(RunningDir));
  EXPECT_FALSE(isInRoot(RunningDir + ".lock"));
  EXPECT_THAT(entries(".pcm"), testing::SizeIs(2)) << "M and without-lock";
}

TEST_F(ModuleFilesDirectoryTests, WhatCannotBeRemovedIsRemovedLater) {
  if (::geteuid() == 0)
    GTEST_SKIP() << "nothing is protected from this user";
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  addToRoot(EndedDir + ".lock");
  addToRoot(EndedDir + "/M.cppm123-01/M.pcm", "content");
  std::string Protected = Root + "/" + EndedDir + "/M.cppm123-01";
  ASSERT_EQ(0, ::chmod(Protected.c_str(), 0500));
  { ModulesBuilder Builder(CDB); }
  EXPECT_TRUE(isInRoot(EndedDir + "/M.cppm123-01/M.pcm"));
  EXPECT_TRUE(isInRoot(EndedDir + ".lock"));

  ASSERT_EQ(0, ::chmod(Protected.c_str(), 0700));
  { ModulesBuilder Builder(CDB); }
  EXPECT_THAT(entries(), testing::IsEmpty());
}

// Another user can own the directories above the one that is looked at, and put
// a link to a directory of this user there.
TEST_F(ModuleFilesDirectoryTests, NothingIsRemovedThroughALink) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  addToRoot(EndedDir + ".lock");
  addToRoot(EndedDir + "/file", "content");
  std::string Project = (TestDir + "/project").str();
  for (std::string Link : {Root, Temporary + "/clangd"}) {
    ASSERT_FALSE(llvm::sys::fs::rename(Link, Project));
    ASSERT_FALSE(llvm::sys::fs::create_link(Project, Link));
    {
      ModulesBuilder Builder(CDB);
    }
    EXPECT_TRUE(isInRoot(EndedDir + "/file"));
    ASSERT_FALSE(llvm::sys::fs::remove(Link));
    ASSERT_FALSE(llvm::sys::fs::rename(Project, Link));
  }
  {
    ModulesBuilder Builder(CDB);
  }
  EXPECT_FALSE(isInRoot(EndedDir + "/file"));
}

TEST_F(ModuleFilesDirectoryTests, NoDirectoryAtFirst) {
  if (::geteuid() == 0)
    GTEST_SKIP() << "nothing is protected from this user";
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");
  ModulesBuilder Builder(CDB);
  // As when the file system is full.
  ASSERT_EQ(0, ::chmod(Root.c_str(), 0500));
  auto Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_EQ(0, ::chmod(Root.c_str(), 0700));
  EXPECT_THAT(entries(), testing::IsEmpty());
  // Nor was the module file stored anywhere else.
  HeaderSearchOptions HSOpts;
  Info->adjustHeaderSearchOptions(HSOpts);
  EXPECT_THAT(HSOpts.PrebuiltModuleFiles, testing::IsEmpty());

  Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  EXPECT_THAT(entries(".pcm"), testing::SizeIs(1));
  ASSERT_THAT(entries(".lock"), testing::SizeIs(1));
  EXPECT_TRUE(isLockedForOthers(entries(".lock").front()));

  // As when somebody has cleaned the temporary directory.
  ASSERT_FALSE(llvm::sys::fs::remove_directories(Temporary + "/clangd"));
  Info = Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  EXPECT_THAT(entries(".pcm"), testing::SizeIs(1));
  ASSERT_THAT(entries(".lock"), testing::SizeIs(1));
  EXPECT_TRUE(isLockedForOthers(entries(".lock").front()));
}

// The preambles are stored the same way.
class PreambleDirectoryTests : public ModuleFilesDirectoryTests {
protected:
  void SetUp() override {
    ModuleFilesDirectoryTests::SetUp();
    ASSERT_FALSE(llvm::sys::fs::remove_directories(Temporary + "/clangd"));
    Root = Temporary + "/clangd/preambles";
  }

  std::shared_ptr<const PreambleData> build(bool StoreInMemory) {
    MockDirectoryCompilationDatabase CDB(TestDir, FS);
    CDB.addFile("Header.h", "int f();\n");
    CDB.addFile("Use.cpp", "#include \"Header.h\"\nint X = f();\n");
    ParseInputs Use = getInputs("Use.cpp", CDB);
    std::unique_ptr<CompilerInvocation> CI =
        buildCompilerInvocation(Use, DiagConsumer);
    return CI ? buildPreamble(getFullPath("Use.cpp"), *CI, Use, StoreInMemory,
                              /*Callback=*/nullptr)
              : nullptr;
  }

  // The preambles that are in the temporary directory itself.
  std::vector<std::string> outsideOfRoot() {
    std::vector<std::string> Result;
    std::error_code EC;
    for (llvm::sys::fs::directory_iterator It(Temporary, EC), End;
         !EC && It != End; It.increment(EC))
      if (llvm::StringRef(It->path()).ends_with(".pch"))
        Result.push_back(It->path());
    return Result;
  }
};

TEST_F(PreambleDirectoryTests, NothingIsLeft) {
  auto Preamble = build(/*StoreInMemory=*/false);
  ASSERT_TRUE(Preamble);
  EXPECT_THAT(entries(".pch"), testing::SizeIs(1));
  EXPECT_THAT(outsideOfRoot(), testing::IsEmpty());
  ASSERT_THAT(entries(".lock"), testing::SizeIs(1));
  EXPECT_TRUE(isLockedForOthers(entries(".lock").front()));

  // The next preamble of the file is made while the last one is in use.
  auto Next = build(/*StoreInMemory=*/false);
  ASSERT_TRUE(Next);
  EXPECT_THAT(entries(".pch"), testing::SizeIs(2));
  EXPECT_THAT(entries(".lock"), testing::SizeIs(1));
  Preamble = nullptr;
  EXPECT_THAT(entries(".pch"), testing::SizeIs(1));
  Next = nullptr;
  EXPECT_THAT(entries(), testing::IsEmpty());
}

TEST_F(PreambleDirectoryTests, FilesOfProcessesThatHaveEndedAreRemoved) {
  addToRoot(EndedDir + ".lock");
  addToRoot(EndedDir + "/preamble-012345.pch", "content");
  addToRoot(RunningDir + ".lock");
  addToRoot(RunningDir + "/preamble-012345.pch", "content");
  pid_t Running = lockInAnotherProcess(RunningDir + ".lock");
  ASSERT_GT(Running, 0);

  auto Preamble = build(/*StoreInMemory=*/false);
  EXPECT_TRUE(Preamble);
  EXPECT_FALSE(isInRoot(EndedDir));
  EXPECT_FALSE(isInRoot(EndedDir + ".lock"));
  EXPECT_TRUE(isInRoot(RunningDir + "/preamble-012345.pch"));
  EXPECT_TRUE(isInRoot(RunningDir + ".lock"));

  ::kill(Running, SIGKILL);
  int Status;
  ASSERT_EQ(Running, ::waitpid(Running, &Status, 0));
  Preamble = nullptr;
  Preamble = build(/*StoreInMemory=*/false);
  EXPECT_TRUE(Preamble);
  EXPECT_FALSE(isInRoot(RunningDir));
  EXPECT_FALSE(isInRoot(RunningDir + ".lock"));
}

TEST_F(PreambleDirectoryTests, DirectoryOfAnotherUser) {
  // What another user of the system has there can be anything.
  auto MakeFile = [](const std::string &File) {
    std::error_code EC;
    llvm::raw_fd_ostream(File, EC) << "not a directory of this user";
    ASSERT_FALSE(EC);
  };
  MakeFile(Temporary + "/clangd");
  auto Preamble = build(/*StoreInMemory=*/false);
  EXPECT_TRUE(Preamble);
  EXPECT_THAT(outsideOfRoot(), testing::IsEmpty());
  std::string Own = Temporary + "/clangd-" + std::to_string(::geteuid());
  Root = Own + "/preambles";
  EXPECT_THAT(entries(".pch"), testing::SizeIs(1));
  EXPECT_THAT(entries(".lock"), testing::SizeIs(1));
  Preamble = nullptr;
  EXPECT_THAT(entries(), testing::IsEmpty());

  // The last resort is the temporary directory itself.
  ASSERT_FALSE(llvm::sys::fs::remove_directories(Own));
  MakeFile(Own);
  Preamble = build(/*StoreInMemory=*/false);
  EXPECT_TRUE(Preamble);
  EXPECT_THAT(outsideOfRoot(), testing::SizeIs(1));
  Preamble = nullptr;
  EXPECT_THAT(outsideOfRoot(), testing::IsEmpty());
}

TEST_F(PreambleDirectoryTests, InMemory) {
  EXPECT_TRUE(build(/*StoreInMemory=*/true));
  EXPECT_FALSE(llvm::sys::fs::exists(Temporary + "/clangd"));
}
#endif

TEST_F(PrerequisiteModulesTests, ReusablePrerequisiteModulesTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("M.cppm", R"cpp(
export module M;
export int M = 43;
  )cpp");
  CDB.addFile("A.cppm", R"cpp(
export module A;
import M;
export int A = 43 + M;
  )cpp");
  CDB.addFile("B.cppm", R"cpp(
export module B;
import M;
export int B = 44 + M;
  )cpp");

  ModulesBuilder Builder(CDB);

  auto AInfo = Builder.buildPrerequisiteModulesFor(getFullPath("A.cppm"), FS);
  EXPECT_TRUE(AInfo);
  auto BInfo = Builder.buildPrerequisiteModulesFor(getFullPath("B.cppm"), FS);
  EXPECT_TRUE(BInfo);
  HeaderSearchOptions HSOptsA(TestDir);
  HeaderSearchOptions HSOptsB(TestDir);
  AInfo->adjustHeaderSearchOptions(HSOptsA);
  BInfo->adjustHeaderSearchOptions(HSOptsB);

  EXPECT_FALSE(HSOptsA.PrebuiltModuleFiles.empty());
  EXPECT_FALSE(HSOptsB.PrebuiltModuleFiles.empty());

  // Check that we're reusing the module files.
  EXPECT_EQ(HSOptsA.PrebuiltModuleFiles, HSOptsB.PrebuiltModuleFiles);

  // Update M.cppm to check if the modules builder can update correctly.
  CDB.addFile("M.cppm", R"cpp(
export module M;
export constexpr int M = 43;
  )cpp");

  ParseInputs AUse = getInputs("A.cppm", CDB);
  AUse.ModulesManager = &Builder;
  std::unique_ptr<CompilerInvocation> AInvocation =
      buildCompilerInvocation(AUse, DiagConsumer);
  EXPECT_FALSE(AInfo->canReuse(*AInvocation, FS.view(TestDir)));

  ParseInputs BUse = getInputs("B.cppm", CDB);
  AUse.ModulesManager = &Builder;
  std::unique_ptr<CompilerInvocation> BInvocation =
      buildCompilerInvocation(BUse, DiagConsumer);
  EXPECT_FALSE(BInfo->canReuse(*BInvocation, FS.view(TestDir)));

  auto NewAInfo =
      Builder.buildPrerequisiteModulesFor(getFullPath("A.cppm"), FS);
  auto NewBInfo =
      Builder.buildPrerequisiteModulesFor(getFullPath("B.cppm"), FS);
  EXPECT_TRUE(NewAInfo);
  EXPECT_TRUE(NewBInfo);
  HeaderSearchOptions NewHSOptsA(TestDir);
  HeaderSearchOptions NewHSOptsB(TestDir);
  NewAInfo->adjustHeaderSearchOptions(NewHSOptsA);
  NewBInfo->adjustHeaderSearchOptions(NewHSOptsB);

  EXPECT_FALSE(NewHSOptsA.PrebuiltModuleFiles.empty());
  EXPECT_FALSE(NewHSOptsB.PrebuiltModuleFiles.empty());

  EXPECT_EQ(NewHSOptsA.PrebuiltModuleFiles, NewHSOptsB.PrebuiltModuleFiles);
  // Check that we didn't reuse the old and stale module files.
  EXPECT_NE(NewHSOptsA.PrebuiltModuleFiles, HSOptsA.PrebuiltModuleFiles);
}

TEST_F(PrerequisiteModulesTests, ScanningCacheTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("M.cppm", R"cpp(
export module M;
  )cpp");
  CDB.addFile("A.cppm", R"cpp(
export module A;
import M;
  )cpp");
  CDB.addFile("B.cppm", R"cpp(
export module B;
import M;
  )cpp");

  ModulesBuilder Builder(CDB);

  Builder.buildPrerequisiteModulesFor(getFullPath("A.cppm"), FS);
  Builder.buildPrerequisiteModulesFor(getFullPath("B.cppm"), FS);
  EXPECT_EQ(CDB.getGlobalScanningCount(), 1u);
}

TEST_F(PrerequisiteModulesTests, ModuleBuiltAgainstAPrebuiltModuleThatWasRebuilt) {
  BuiltModuleForM Built(*this, FS);
  ASSERT_FALSE(Built.Path.empty());

  // The build system gives the module file of M, clangd builds N against it.
  // The build system then writes M again to the same path: the module file of
  // N refers to the declarations of M by position, so it cannot be read with
  // the new file and must be built again.
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.ExtraClangFlags.push_back("-fmodule-file=M=" + Built.Path);
  CDB.addFile("M.cppm", "export module M;\n");
  CDB.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB.addFile("Use.cpp", "import N;\n");

  ModulesBuilder Builder(CDB);
  // The module files stay cached while an open file uses them.
  std::vector<std::unique_ptr<PrerequisiteModules>> Alive;
  auto pathOfN = [&] {
    Alive.push_back(
        Builder.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS));
    EXPECT_TRUE(Alive.back());
    HeaderSearchOptions HSOpts(TestDir);
    if (Alive.back())
      Alive.back()->adjustHeaderSearchOptions(HSOpts);
    return HSOpts.PrebuiltModuleFiles["N"];
  };
  std::string First = pathOfN();
  ASSERT_FALSE(First.empty());
  // Nothing changed: the module file of N is reused.
  EXPECT_EQ(pathOfN(), First);

  std::this_thread::sleep_for(std::chrono::milliseconds(20));
  {
    int FD;
    ASSERT_FALSE(llvm::sys::fs::openFileForReadWrite(
        Built.Path, FD, llvm::sys::fs::CD_OpenExisting, llvm::sys::fs::OF_None));
    auto Later = std::chrono::time_point_cast<std::chrono::nanoseconds>(
        std::chrono::system_clock::now() + std::chrono::seconds(5));
    EXPECT_FALSE(llvm::sys::fs::setLastAccessAndModificationTime(FD, Later, Later));
    llvm::sys::fs::file_t F = llvm::sys::fs::convertFDToNativeFile(FD);
    llvm::sys::fs::closeFile(F);
  }
  std::string Second = pathOfN();
  ASSERT_FALSE(Second.empty());
  EXPECT_NE(Second, First);
}

TEST_F(PrerequisiteModulesTests, PrebuiltModuleFileIsNotUsedWithAnotherBuildOfItsImport) {
  // The build system built M and N (N imports M) and names only N. clangd
  // builds M itself, and N refers to the declarations of M by position: it must
  // not be read with that build of M.
  MockDirectoryCompilationDatabase CDB1(TestDir, FS);
  CDB1.addFile("M.cppm", "export module M;\nexport int m();\n");
  CDB1.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB1.addFile("Use.cpp", "import N;\n");
  ModulesBuilder Builder1(CDB1);
  auto Info1 = Builder1.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info1);
  HeaderSearchOptions HS1(TestDir);
  Info1->adjustHeaderSearchOptions(HS1);
  std::string NPath = HS1.PrebuiltModuleFiles["N"];
  ASSERT_FALSE(NPath.empty());

  MockDirectoryCompilationDatabase CDB2(TestDir, FS);
  CDB2.ExtraClangFlags.push_back("-fmodule-file=N=" + NPath);
  CDB2.addFile("M.cppm", "export module M;\nexport int m();\n");
  CDB2.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB2.addFile("Use.cpp", "import M;\nimport N;\n");
  ModulesBuilder Builder2(CDB2);
  auto Info2 = Builder2.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info2);
  HeaderSearchOptions HS2(TestDir);
  Info2->adjustHeaderSearchOptions(HS2);
  EXPECT_FALSE(HS2.PrebuiltModuleFiles["N"].empty());
  EXPECT_NE(HS2.PrebuiltModuleFiles["N"], NPath);
}

TEST_F(PrerequisiteModulesTests, PrebuiltModuleFileOlderThanItsImportIsNotUsed) {
  // The build system rebuilt M and stopped before it rebuilt N, which imports
  // it (#543): N is up to date with its own sources, but it refers to the
  // declarations of the previous build of M by position. A named module
  // records nothing about the module files it imports, so N being older than
  // M is all that tells it. clangd must build N itself, and may still use M.
  MockDirectoryCompilationDatabase CDB1(TestDir, FS);
  CDB1.addFile("M.cppm", "export module M;\nexport int m();\n");
  CDB1.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB1.addFile("Use.cpp", "import N;\n");
  ModulesBuilder Builder1(CDB1);
  auto Info1 = Builder1.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info1);
  HeaderSearchOptions HS1(TestDir);
  Info1->adjustHeaderSearchOptions(HS1);
  std::string MPath = HS1.PrebuiltModuleFiles["M"];
  std::string NPath = HS1.PrebuiltModuleFiles["N"];
  ASSERT_FALSE(MPath.empty());
  ASSERT_FALSE(NPath.empty());

  auto Touch = [](llvm::StringRef Path, std::chrono::seconds Ahead) {
    int FD;
    ASSERT_FALSE(llvm::sys::fs::openFileForReadWrite(
        Path, FD, llvm::sys::fs::CD_OpenExisting, llvm::sys::fs::OF_None));
    auto Close = llvm::make_scope_exit(
        [&] { llvm::sys::Process::SafelyCloseFileDescriptor(FD); });
    auto Time = std::chrono::system_clock::now() + Ahead;
    ASSERT_FALSE(llvm::sys::fs::setLastAccessAndModificationTime(
        FD, llvm::sys::toTimePoint(std::chrono::system_clock::to_time_t(Time))));
  };

  auto Provided = [&](llvm::StringRef Import) {
    MockDirectoryCompilationDatabase CDB2(TestDir, FS);
    CDB2.ExtraClangFlags.push_back("-fmodule-file=M=" + MPath);
    CDB2.ExtraClangFlags.push_back("-fmodule-file=N=" + NPath);
    CDB2.addFile("M.cppm", "export module M;\nexport int m();\n");
    CDB2.addFile("N.cppm", "export module N;\nimport M;\n");
    CDB2.addFile("Use.cpp", Import);
    ModulesBuilder Builder2(CDB2);
    auto Info2 =
        Builder2.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
    HeaderSearchOptions HS2(TestDir);
    if (Info2)
      Info2->adjustHeaderSearchOptions(HS2);
    return std::make_pair(HS2.PrebuiltModuleFiles["M"],
                          HS2.PrebuiltModuleFiles["N"]);
  };

  // N written after M: both are used as the build system gave them.
  Touch(MPath, std::chrono::seconds(0));
  Touch(NPath, std::chrono::seconds(10));
  auto [M1, N1] = Provided("import N;\n");
  EXPECT_EQ(M1, MPath);
  EXPECT_EQ(N1, NPath);

  // M rewritten after N: N is not used.
  Touch(MPath, std::chrono::seconds(20));
  auto [M2, N2] = Provided("import N;\n");
  EXPECT_EQ(M2, MPath);
  EXPECT_FALSE(N2.empty());
  EXPECT_NE(N2, NPath);
}

TEST_F(PrerequisiteModulesTests, CommandModuleFilesAreUsable) {
  // What the background index asks before it reads the module files of a
  // compile command as they are. Its verdicts are kept while none of the files
  // read changes: a rewritten import must still be seen, and a command whose
  // module files were stale must be usable again once they are rebuilt.
  MockDirectoryCompilationDatabase CDB1(TestDir, FS);
  CDB1.addFile("M.cppm", "export module M;\nexport int m();\n");
  CDB1.addFile("N.cppm", "export module N;\nimport M;\n");
  CDB1.addFile("Use.cpp", "import N;\n");
  ModulesBuilder Builder1(CDB1);
  auto Info1 = Builder1.buildPrerequisiteModulesFor(getFullPath("Use.cpp"), FS);
  ASSERT_TRUE(Info1);
  HeaderSearchOptions HS1(TestDir);
  Info1->adjustHeaderSearchOptions(HS1);
  std::string MPath = HS1.PrebuiltModuleFiles["M"];
  std::string NPath = HS1.PrebuiltModuleFiles["N"];
  ASSERT_FALSE(MPath.empty());
  ASSERT_FALSE(NPath.empty());

  auto Touch = [](llvm::StringRef Path, std::chrono::seconds Ahead) {
    int FD;
    ASSERT_FALSE(llvm::sys::fs::openFileForReadWrite(
        Path, FD, llvm::sys::fs::CD_OpenExisting, llvm::sys::fs::OF_None));
    auto Close = llvm::make_scope_exit(
        [&] { llvm::sys::Process::SafelyCloseFileDescriptor(FD); });
    auto Time = std::chrono::system_clock::now() + Ahead;
    ASSERT_FALSE(llvm::sys::fs::setLastAccessAndModificationTime(
        FD, llvm::sys::toTimePoint(std::chrono::system_clock::to_time_t(Time))));
  };

  MockDirectoryCompilationDatabase CDB2(TestDir, FS);
  CDB2.ExtraClangFlags.push_back("-fmodule-file=M=" + MPath);
  CDB2.ExtraClangFlags.push_back("-fmodule-file=N=" + NPath);
  CDB2.addFile("Use.cpp", "import N;\n");
  auto Cmd = CDB2.getCompileCommand(getFullPath("Use.cpp"));
  ASSERT_TRUE(Cmd);

  Touch(MPath, std::chrono::seconds(0));
  Touch(NPath, std::chrono::seconds(10));
  EXPECT_TRUE(ModulesBuilder::commandModuleFilesAreUsable(*Cmd, FS));
  EXPECT_TRUE(ModulesBuilder::commandModuleFilesAreUsable(*Cmd, FS));

  Touch(MPath, std::chrono::seconds(20));
  EXPECT_FALSE(ModulesBuilder::commandModuleFilesAreUsable(*Cmd, FS));

  Touch(NPath, std::chrono::seconds(30));
  EXPECT_TRUE(ModulesBuilder::commandModuleFilesAreUsable(*Cmd, FS));

  // A command that names no module file has nothing to check.
  MockDirectoryCompilationDatabase CDB3(TestDir, FS);
  CDB3.addFile("Plain.cpp", "int x;\n");
  auto Plain = CDB3.getCompileCommand(getFullPath("Plain.cpp"));
  ASSERT_TRUE(Plain);
  EXPECT_TRUE(ModulesBuilder::commandModuleFilesAreUsable(*Plain, FS));
}

TEST_F(PrerequisiteModulesTests, PrebuiltModuleFileTest) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);

  CDB.addFile("M.cppm", R"cpp(
export module M;
  )cpp");

  CDB.addFile("U.cpp", R"cpp(
import M;
  )cpp");

  // Use ModulesBuilder to produce the prebuilt module file.
  ModulesBuilder Builder(CDB);
  auto ModuleInfo =
      Builder.buildPrerequisiteModulesFor(getFullPath("U.cpp"), FS);
  HeaderSearchOptions HS(TestDir);
  ModuleInfo->adjustHeaderSearchOptions(HS);

  CDB.ExtraClangFlags.push_back("-fmodule-file=M=" +
                                HS.PrebuiltModuleFiles["M"]);
  ModulesBuilder Builder2(CDB);
  auto ModuleInfo2 =
      Builder2.buildPrerequisiteModulesFor(getFullPath("U.cpp"), FS);
  HeaderSearchOptions HS2(TestDir);
  ModuleInfo2->adjustHeaderSearchOptions(HS2);

  EXPECT_EQ(HS.PrebuiltModuleFiles, HS2.PrebuiltModuleFiles);
}

// Go to definition on the name of a module or a partition opens the file that
// declares it.
class ModuleDefinitionTests : public PrerequisiteModulesTests {
public:
  // What go to definition finds at the ^ of \param Contents (the contents of
  // \param File, a file of \param CDB), as "<file>:<line>:<col>-<col>".
  std::vector<std::string> definitionsAt(MockDirectoryCompilationDatabase &CDB,
                                         ModulesBuilder *Builder,
                                         llvm::StringRef File,
                                         llvm::StringRef Contents) {
    ClangdServer::Options Opts = ClangdServer::optsForTest();
    Opts.ModulesManager = Builder;
    ClangdServer Server(CDB, FS, Opts);
    Annotations Test(Contents);
    std::string Path = getFullPath(File);
    runAddDocument(Server, Path, Test.code());
    auto Found = runLocateSymbolAt(Server, Path, Test.point());
    EXPECT_TRUE(bool(Found)) << llvm::toString(Found.takeError());
    std::vector<std::string> Result;
    if (Found)
      for (const LocatedSymbol &Symbol : *Found) {
        const Location &Loc = Symbol.Definition.value_or(Symbol.PreferredDeclaration);
        Result.push_back((llvm::sys::path::filename(Loc.uri.file()) + ":" +
                          llvm::Twine(Loc.range.start.line) + ":" +
                          llvm::Twine(Loc.range.start.character) + "-" +
                          llvm::Twine(Loc.range.end.character))
                             .str());
      }
    return Result;
  }
};

TEST_F(ModuleDefinitionTests, ModuleNameGoesToItsDeclaration) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Mod.cppm", "export module Miracle.Numeric;\nexport int g();\n");
  CDB.addFile("Use.cpp", "import Miracle.Numeric;\n");
  ModulesBuilder Builder(CDB);
  // Anywhere in the dotted name, the whole name is the target.
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import Miracle.N^umeric;\n"),
              ::testing::ElementsAre("Mod.cppm:0:14-29"));
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import ^Miracle.Numeric;\n"),
              ::testing::ElementsAre("Mod.cppm:0:14-29"));
}

TEST_F(ModuleDefinitionTests, PartitionGoesToItsDeclaration) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("M.cppm", "export module M;\nexport import :P;\n");
  CDB.addFile("P.cppm", "export module M:P;\nexport int g();\n");
  CDB.addFile("Use.cpp", "import M;\n");
  ModulesBuilder Builder(CDB);
  // In the interface: `:P` names the partition of the module of the unit.
  EXPECT_THAT(definitionsAt(CDB, &Builder, "M.cppm",
                            "export module M;\nexport import :^P;\n"),
              ::testing::ElementsAre("P.cppm:0:16-17"));
  // From another unit, `M:P` has two names: the module and its partition.
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import ^M:P;\n"),
              ::testing::ElementsAre("M.cppm:0:14-15"));
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import M:^P;\n"),
              ::testing::ElementsAre("P.cppm:0:16-17"));
}

TEST_F(ModuleDefinitionTests, ModuleDeclaredByManyFilesOffersEach) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("A.cppm", "export module M;\n");
  CDB.addFile("B.cppm", "export module M;\n");
  CDB.addFile("Use.cpp", "import M;\n");
  ModulesBuilder Builder(CDB);
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import ^M;\n"),
              ::testing::UnorderedElementsAre("A.cppm:0:14-15", "B.cppm:0:14-15"));
}

TEST_F(ModuleDefinitionTests, OtherNamesAreNotModuleNames) {
  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  CDB.addFile("Mod.cppm", "export module M;\nexport int g();\n");
  CDB.addFile("Use.cpp", "import M;\nint f() { return g(); }\n");
  ModulesBuilder Builder(CDB);
  // `g` is found by the AST as before.
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp",
                            "import M;\nint f() { return ^g(); }\n"),
              ::testing::ElementsAre("Mod.cppm:1:11-12"));
  // A module that the project does not have has no definition.
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import ^Missing;\n"),
              ::testing::IsEmpty());
  // Without the modules manager the names are not looked up.
  EXPECT_THAT(definitionsAt(CDB, nullptr, "Use.cpp", "import ^M;\n"),
              ::testing::IsEmpty());
}

TEST_F(ModuleDefinitionTests, StandardLibraryOffersStdAndStdCompat) {
  SmallString<256> ToolchainDir;
  ASSERT_FALSE(llvm::sys::fs::createUniqueDirectory("modules-toolchain", ToolchainDir));
  auto Cleanup = llvm::make_scope_exit(
      [&] { llvm::sys::fs::remove_directories(ToolchainDir); });
  auto Write = [&](llvm::StringRef Rel, llvm::StringRef Contents) {
    SmallString<256> Abs(ToolchainDir);
    llvm::sys::path::append(Abs, Rel);
    ASSERT_FALSE(llvm::sys::fs::create_directories(llvm::sys::path::parent_path(Abs)));
    std::error_code EC;
    llvm::raw_fd_ostream OS(Abs, EC);
    ASSERT_FALSE(EC);
    OS << Contents;
  };
  Write("tc/lib/libc++.modules.json", R"json({
  "version": 1, "revision": 1,
  "modules": [
    {"logical-name": "std", "source-path": "../share/std.cppm", "is-std-library": true},
    {"logical-name": "std.compat", "source-path": "../share/std.compat.cppm", "is-std-library": true}
  ]
})json");
  Write("tc/share/std.cppm", "export module std;\nexport namespace std { inline int one() { return 1; } }\n");
  Write("tc/share/std.compat.cppm", "export module std.compat;\nexport import std;\n");

  MockDirectoryCompilationDatabase CDB(TestDir, FS);
  SmallString<256> Compiler(ToolchainDir);
  llvm::sys::path::append(Compiler, "tc", "bin", "clang++");
  CDB.FakeCompiler = std::string(Compiler);
  CDB.addFile("Use.cpp", "import std;\n");
  ModulesBuilder Builder(CDB);
  // The named module first, then the other one of the two.
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import ^std;\n"),
              ::testing::ElementsAre("std.cppm:0:14-17", "std.compat.cppm:0:14-24"));
  EXPECT_THAT(definitionsAt(CDB, &Builder, "Use.cpp", "import ^std.compat;\n"),
              ::testing::ElementsAre("std.compat.cppm:0:14-24", "std.cppm:0:14-17"));
}

} // namespace
} // namespace clang::clangd

#endif
