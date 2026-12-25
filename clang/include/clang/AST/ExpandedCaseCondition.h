//===- ExpandedCaseCondition.h - Expanded case conditions -------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines how a tool finds the handler and the rest of the condition
//  of an if, while or for statement whose case condition (C++29, P2688) was
//  expanded into instantiations.
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_EXPANDEDCASECONDITION_H
#define LLVM_CLANG_AST_EXPANDEDCASECONDITION_H

#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Casting.h"

namespace clang {

/// The parts of an if, while or for statement that the parser moved into the
/// instantiations of its case condition (C++29, P2688).
///
/// A case condition whose pattern selects between alternatives (an or-pattern,
/// a braced alternative pattern, a pattern with an arity-inferred pack) is
/// expanded into one instantiation per candidate: the instantiation owns a
/// copy of the pattern, of the rest of the condition and of the handler, the
/// variables of which are those of the candidate. The statement itself keeps an
/// empty compound statement where the handler was written. A visitor that
/// walks the statement alone therefore sees no use of the pattern's variables
/// and none of the handler, so the traversal of the statement visits the
/// parts of the first candidate that has them, the way it visits the pattern
/// of a function template and not its instantiations.
struct ExpandedCaseCondition {
  /// The rest of the condition after the case condition (`flag(x)` in
  /// `if (case [int x] or [int x] = y and flag(x))`), in source order.
  SmallVector<Stmt *, 2> Continuations;
  /// The statement that stands for the written handler.
  Stmt *Handler = nullptr;
  /// The increment of a for statement that the expansion owns.
  Expr *Increment = nullptr;
};

/// Looks into the instantiations of the case conditions in \p Condition (the
/// condition of an if, while or for statement) for the parts of the statement
/// that the expansion moved there.
inline ExpandedCaseCondition getExpandedCaseCondition(const Expr *Condition) {
  ExpandedCaseCondition Result;
  auto FindInstantiated = [](const Expr *E,
                             auto &Self) -> const MatchTestExpr * {
    E = MatchTestExpr::getConditionSubExpr(E);
    if (!E)
      return nullptr;
    if (const auto *Match = dyn_cast<MatchTestExpr>(E))
      return Match->getInstantiations().empty() ? nullptr : Match;
    if (const auto *And = dyn_cast<BinaryOperator>(E);
        And && And->getOpcode() == BO_LAnd) {
      if (const MatchTestExpr *Match = Self(And->getLHS(), Self))
        return Match;
      return Self(And->getRHS(), Self);
    }
    return nullptr;
  };

  const Expr *Current = Condition;
  while (const MatchTestExpr *Match =
             FindInstantiated(Current, FindInstantiated)) {
    // The candidate that carries the statement: the first one, unless an
    // `if constexpr` dropped the handler of the candidates before it.
    const MatchTestInstantiation *Representative =
        &Match->getInstantiations().front();
    for (const MatchTestInstantiation &Instantiation :
         Match->getInstantiations())
      if (Instantiation.Handler || Instantiation.Condition) {
        Representative = &Instantiation;
        break;
      }
    if (!Result.Handler && Representative->Handler) {
      Result.Handler = Representative->Handler;
      Result.Increment = Representative->Increment;
    }
    if (!Representative->Condition)
      break;
    Result.Continuations.push_back(Representative->Condition);
    Current = Representative->Condition;
  }
  return Result;
}

/// The statement that \p If executes where its condition holds: the handler
/// that an expanded case condition owns, or the then-statement. A tool that
/// looks at the then-statement of an if sees the empty compound statement that
/// stands in for the handler of an expanded case condition, and nothing of the
/// code that follows the pattern.
inline const Stmt *getThenOrExpandedHandler(const IfStmt *If) {
  if (const Expr *Condition = If->getCond())
    if (const Stmt *Handler = getExpandedCaseCondition(Condition).Handler)
      return Handler;
  return If->getThen();
}

/// The body of \p While, or the handler of its expanded case condition.
inline const Stmt *getBodyOrExpandedHandler(const WhileStmt *While) {
  if (const Expr *Condition = While->getCond())
    if (const Stmt *Handler = getExpandedCaseCondition(Condition).Handler)
      return Handler;
  return While->getBody();
}

/// The body of \p For, or the handler of its expanded case condition.
inline const Stmt *getBodyOrExpandedHandler(const ForStmt *For) {
  if (const Expr *Condition = For->getCond())
    if (const Stmt *Handler = getExpandedCaseCondition(Condition).Handler)
      return Handler;
  return For->getBody();
}

} // namespace clang

#endif // LLVM_CLANG_AST_EXPANDEDCASECONDITION_H
