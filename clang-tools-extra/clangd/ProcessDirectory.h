//===--- ProcessDirectory.h - Temporary files of this process ----*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_PROCESSDIRECTORY_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_PROCESSDIRECTORY_H

#include "support/Path.h"
#include "llvm/ADT/StringRef.h"

#include <memory>
#include <optional>
#include <string>

namespace clang {
namespace clangd {

/// A directory for the temporary files of one kind that this process writes:
///
///   {TEMP_DIRS}/clangd/{kind}/{unique name}/
///
/// {TEMP_DIRS} is the temporary directory for the system, e.g., "/var/tmp"
/// or "C:/TEMP". (If "clangd" belongs to another user of the system, it is
/// "clangd-{user id}".) The directory exists as long as somebody has a pointer
/// to it.
///
/// A process that crashes or is killed cannot remove its files, and they can be
/// large (module files, preambles). So there is a file "{unique name}.lock"
/// next to the directory, which the process keeps locked: the system unlocks it
/// when the process ends, whatever ends it. The next process that needs a
/// directory of that kind removes the ones whose lock files it can lock. (A
/// directory without a lock file is one of an older clangd, or of a file system
/// without locks: nothing tells whether it is in use, and it stays.)
class ProcessDirectory {
  struct CtorTag {};

public:
  /// The directory of this process for the files of \p Kind. If there is none
  /// yet, what processes that have ended left is removed, and it is created.
  /// \p KeepFiles is for debugging: the directory has no lock file, and is not
  /// removed.
  static std::shared_ptr<ProcessDirectory> get(llvm::StringRef Kind,
                                               bool KeepFiles = false);

  /// Removes the directories for the files of \p Kind of processes that have
  /// ended. For who needs the space before the first call of get().
  static void removeAbandoned(llvm::StringRef Kind);

  ProcessDirectory(CtorTag, PathRef Root, bool KeepFiles);
  ~ProcessDirectory();

  ProcessDirectory(const ProcessDirectory &) = delete;
  ProcessDirectory &operator=(const ProcessDirectory &) = delete;

  PathRef path() const { return Path; }

  /// Whether the directory is there: it could not be created if the file system
  /// is full. get() tries again then.
  bool exists() const;

private:
  struct CurrentDirectories;
  static CurrentDirectories &getCurrent();
  static void removeAbandoned(PathRef Root, PathRef OwnDirectory);
  bool createLocked();

  std::string Path;
  const bool KeepFiles;
  /// The open lock file. None if the directory has none.
  std::optional<int> LockFD;
};

} // namespace clangd
} // namespace clang

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANGD_PROCESSDIRECTORY_H
