//===-- ContractPredicateEquivalence.h - Same predicate ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Whether two predicates of contract assertions are the same: the comparison
/// of the declarations of a function ([dcl.contract.func]).
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_CONTRACTPREDICATEEQUIVALENCE_H
#define LLVM_CLANG_AST_CONTRACTPREDICATEEQUIVALENCE_H

namespace clang {
class ASTContext;
class Expr;

/// Whether the predicates \p X and \p Y of two contract assertions are the same
/// ([dcl.contract.func]: they would satisfy the one-definition rule, but for
/// the names of parameters and of the result). ASTContext::hasSameExpr is the
/// comparison of two expressions that an entity is declared with: it compares
/// what a predicate declares (a variable of a do-expression, a pattern variable
/// of a match, the locals and the closure type of a lambda) by the declaration,
/// and a lambda-expression is never the same as another one. The
/// declarations that a predicate makes are numbered here in the order they are
/// met, and the body of a lambda is part of the comparison.
bool hasSameContractPredicate(const ASTContext &Context, const Expr *X,
                              const Expr *Y);
} // namespace clang

#endif
