//===--- ProcessDirectory.cpp - Temporary files of this process --*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "ProcessDirectory.h"
#include "support/Logger.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/Twine.h"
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

/// Whether the file or directory belongs to the user of this process.
static bool isOwnedByUser(const llvm::sys::fs::file_status &Status) {
#ifdef LLVM_ON_UNIX
  return Status.getUser() == ::geteuid();
#else
  return true; // The temporary directory is one of the user.
#endif
}

/// Whether \p Path is a directory of the user of this process, and not a link
/// to one: another user can have made the link.
static bool isDirectoryOfUser(PathRef Path) {
  llvm::sys::fs::file_status Status;
  return !llvm::sys::fs::status(Path, Status, /*follow=*/false) &&
         llvm::sys::fs::is_directory(Status) && isOwnedByUser(Status);
}

/// The directory above the ones of all the processes of this user.
static llvm::SmallString<256> getRoot(llvm::StringRef Kind) {
  llvm::SmallString<256> Root;
  llvm::sys::path::system_temp_directory(/*erasedOnReboot=*/true, Root);
  llvm::sys::path::append(Root, "clangd");
#ifdef LLVM_ON_UNIX
  // Another user of the system may have been there first.
  llvm::sys::fs::file_status Status;
  if (llvm::sys::fs::status(Root, Status, /*follow=*/false) !=
          std::errc::no_such_file_or_directory &&
      !isDirectoryOfUser(Root))
    Root += "-" + llvm::utostr(::geteuid());
#endif
  llvm::sys::path::append(Root, Kind);
  return Root;
}

// The names of the directories, "01-23-45-67-89-ab".
static constexpr llvm::StringLiteral NamePattern = "%%-%%-%%-%%-%%-%%";

/// Whether createUniquePath() can have made \p Name from NamePattern.
static bool isUniqueName(llvm::StringRef Name) {
  return Name.size() == NamePattern.size() &&
         llvm::all_of(llvm::zip_equal(Name, NamePattern), [](auto Chars) {
           auto [Char, Expected] = Chars;
           return Expected == '%' ? llvm::isHexDigit(Char) : Char == Expected;
         });
}

std::shared_ptr<ProcessDirectory> ProcessDirectory::get(llvm::StringRef Kind,
                                                        bool KeepFiles) {
  CurrentDirectories &Current = getCurrent();
  std::lock_guard<std::mutex> Lock(Current.Mutex);
  std::weak_ptr<ProcessDirectory> &Directory = Current.ByKind[Kind];
  std::shared_ptr<ProcessDirectory> Result = Directory.lock();
  // There may have been no space for the directory, or somebody has cleaned the
  // temporary directory. Who has the old one keeps it.
  if (!Result || !Result->exists()) {
    Result = nullptr;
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
  llvm::SmallString<256> Result;
  llvm::sys::fs::createUniquePath(Root + "/" + NamePattern, Result,
                                  /*MakeAbsolute=*/false);
  Path = Result.str().str();
  if (KeepFiles || !createLocked())
    llvm::sys::fs::create_directory(Path);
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

/// Returns false if the file system has no locks. If there is no space for the
/// lock file or the directory, there is no directory: the files in one without
/// a lock file would stay if this process is killed.
bool ProcessDirectory::createLocked() {
  std::string LockFile = Path + LockExtension.str();
  // The file gets the name that others look for when it is locked already.
  std::string NewFile = Path + ".new";
  int FD;
  if (llvm::sys::fs::openFileForReadWrite(
          NewFile, FD, llvm::sys::fs::CD_CreateNew, llvm::sys::fs::OF_None,
          llvm::sys::fs::owner_read | llvm::sys::fs::owner_write))
    return true;
  bool HasLock = !llvm::sys::fs::tryLockFile(FD) &&
                 !llvm::sys::fs::rename(NewFile, LockFile);
  if (HasLock && !llvm::sys::fs::create_directory(Path)) {
    LockFD = FD;
    return true;
  }
  llvm::sys::fs::remove(HasLock ? LockFile : NewFile);
  llvm::sys::Process::SafelyCloseFileDescriptor(FD);
  return HasLock;
}

/// Removes the directories in \p Root of processes that have ended.
/// \p OwnDirectory is the one of this process, if it has one.
void ProcessDirectory::removeAbandoned(PathRef Root, PathRef OwnDirectory) {
  // The temporary directory is shared by the users of the system: what is in
  // a directory of another user can change at any time, and can be a link to
  // where this user has other files.
  if (!isDirectoryOfUser(llvm::sys::path::parent_path(Root)) ||
      !isDirectoryOfUser(Root))
    return;

  std::error_code EC;
  for (llvm::sys::fs::directory_iterator It(Root, EC, /*follow=*/false), End;
       !EC && It != End; It.increment(EC)) {
    PathRef LockFile = It->path();
    if (!LockFile.ends_with(LockExtension))
      continue;
    PathRef Directory = LockFile.drop_back(LockExtension.size());
    // Nothing but what a clangd has made is removed.
    if (!isUniqueName(llvm::sys::path::filename(Directory)))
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
      if (isDirectoryOfUser(Directory)) {
        log("Removing the files of a clangd that has ended: {0}", Directory);
        llvm::sys::fs::remove_directories(Directory);
      }
      // What could not be removed now can be removed later.
      llvm::sys::fs::file_status Status;
      if (llvm::sys::fs::status(Directory, Status, /*follow=*/false) ==
          std::errc::no_such_file_or_directory)
        llvm::sys::fs::remove(LockFile);
    }
    llvm::sys::Process::SafelyCloseFileDescriptor(FD);
  }
}

} // namespace clangd
} // namespace clang
