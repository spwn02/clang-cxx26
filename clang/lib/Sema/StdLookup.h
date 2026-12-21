//===- StdLookup.h - Lookup of library entities the language needs -*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//===----------------------------------------------------------------------===//
//
//  This file defines lookupStdQualifiedName, the qualified lookup used for the
//  standard library entities the compiler itself needs (std::tuple_size,
//  std::coroutine_traits, std::type_info, ...). std::initializer_list and
//  std::type_identity are deliberately not looked up this way: they have to be
//  visible (clang/test/Modules/pr60775.cppm).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_LIB_SEMA_STDLOOKUP_H
#define LLVM_CLANG_LIB_SEMA_STDLOOKUP_H

#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"

namespace clang {

/// Perform qualified lookup of a name in 'std' (or a namespace in it) for an
/// entity the language requires, and accept a declaration that is reachable
/// but not visible.
///
/// The language asks for these entities by name ("std::tuple_size<E>",
/// "std::coroutine_traits", the type of a typeid expression, ...) and requires
/// a declaration of them to be reachable, not visible: a translation unit that
/// imports a module which itself imports 'std' (without re-exporting it) can
/// use a type from that module in a structured binding, a coroutine, a typeid
/// expression, ... without importing 'std'.
///
/// The ordinary, visible lookup runs first, so a translation unit that can see
/// the name behaves exactly as with LookupQualifiedName. Only if that finds
/// nothing is the lookup repeated allowing hidden declarations, and only the
/// declarations that are reachable are kept.
///
/// \returns true if anything was found, like Sema::LookupQualifiedName.
inline bool lookupStdQualifiedName(Sema &S, LookupResult &R, DeclContext *DC) {
  if (S.LookupQualifiedName(R, DC))
    return true;

  R.clear();
  R.setAllowHidden(true);
  bool Found = S.LookupQualifiedName(R, DC);
  R.setAllowHidden(false);
  if (!Found)
    return false;

  // Allowing hidden declarations also admits the ones that are not reachable.
  LookupResult::Filter F = R.makeFilter();
  while (F.hasNext())
    if (!S.hasReachableDeclaration(F.next()))
      F.erase();
  F.done();
  return !R.empty();
}

} // namespace clang

#endif // LLVM_CLANG_LIB_SEMA_STDLOOKUP_H
