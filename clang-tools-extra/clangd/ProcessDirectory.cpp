//===--- ProcessDirectory.cpp - Temporary files of this process --*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ProcessDirectory.h"
#include "support/Logger.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Config/llvm-config.h" // for LLVM_ON_UNIX
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/Process.h"

#include <mutex>

#ifdef LLVM_ON_UNIX
#include <unistd.h>
#endif

namespace clang {
namespace clangd {

static constexpr llvm::StringLiteral LockExtension = ".lock";

struct ProcessDirectory::CurrentDirectories {
  std::mutex Mutex;
  llvm::StringMap<std::weak_ptr<ProcessDirectory>> ByKind;
};

ProcessDirectory::CurrentDirectories &ProcessDirectory::getCurrent() {
  static CurrentDirectories Current;
  return Current;
}

static llvm::SmallString<256> getRoot(llvm::StringRef Kind) {
  llvm::SmallString<256> Root;
  llvm::sys::path::system_temp_directory(/*erasedOnReboot=*/true, Root);
  llvm::sys::path::append(Root, "clangd", Kind);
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

std::shared_ptr<ProcessDirectory> ProcessDirectory::get(llvm::StringRef Kind,
                                                        bool KeepFiles) {
  CurrentDirectories &Current = getCurrent();
  std::lock_guard<std::mutex> Lock(Current.Mutex);
  std::weak_ptr<ProcessDirectory> &Directory = Current.ByKind[Kind];
  std::shared_ptr<ProcessDirectory> Result = Directory.lock();
  if (!Result) {
    llvm::SmallString<256> Root = getRoot(Kind);
    if (!KeepFiles)
      removeAbandoned(Root, /*OwnDirectory=*/"");
    Result = std::make_shared<ProcessDirectory>(CtorTag{}, Root, KeepFiles);
    Directory = Result;
  }
  return Result;
}

void ProcessDirectory::removeAbandoned(llvm::StringRef Kind) {
  CurrentDirectories &Current = getCurrent();
  std::lock_guard<std::mutex> Lock(Current.Mutex);
  std::shared_ptr<ProcessDirectory> Own = Current.ByKind[Kind].lock();
  removeAbandoned(getRoot(Kind), Own ? PathRef(Own->Path) : PathRef());
}

ProcessDirectory::ProcessDirectory(CtorTag, PathRef Root, bool KeepFiles)
    : KeepFiles(KeepFiles) {
  llvm::sys::fs::create_directories(Root);
  if (KeepFiles || !createLocked(Root))
    createUnlocked(Root);
}

ProcessDirectory::~ProcessDirectory() {
  if (!KeepFiles)
    llvm::sys::fs::remove_directories(Path);
  if (LockFD) {
    llvm::sys::fs::remove(llvm::Twine(Path) + LockExtension);
    llvm::sys::Process::SafelyCloseFileDescriptor(*LockFD);
  }
}

bool ProcessDirectory::exists() const {
  return llvm::sys::fs::is_directory(Path);
}

void ProcessDirectory::createUnlocked(PathRef Root) {
  llvm::SmallString<256> Result;
  llvm::sys::fs::createUniquePath(Root + "/%%-%%-%%-%%-%%-%%", Result,
                                  /*MakeAbsolute=*/false);
  Path = Result.str().str();
  llvm::sys::fs::create_directories(Path);
}

bool ProcessDirectory::createLocked(PathRef Root) {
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
void ProcessDirectory::removeAbandoned(PathRef Root, PathRef OwnDirectory) {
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
        log("Removing the files of a clangd that has ended: {0}", Directory);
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

} // namespace clangd
} // namespace clang
