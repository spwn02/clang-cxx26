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

/// Whether \p Operand is the last operand that the rest of the condition of an
/// expanded case condition (C++29, P2688) evaluates: `flag(x)` in `case [int x]
/// or [int x] = y and flag(x)`, and `b` or the logical operation itself in `...
/// and (a && b)` and in `... and (a || b)` (the operation is evaluated as a
/// value, in a block of its own after those of its operands). \p Condition is
/// the condition of the if, while or for statement.
///
/// Every instantiation of the case condition (one per alternative of an
/// or-pattern) owns a copy of the rest of the condition, so that the blocks of
/// the control flow graph for the alternatives each evaluate their own copy.
/// The statement itself holds the case condition alone, and the block that
/// evaluates the rest ends in the statement all the same: a client that looks
/// for the expression that such a block branches on (the dataflow analyses,
/// the static analyzer) has to ask for the last operand of the rest, as it
/// takes the right operand of the `&&` of the plain form, and not for the case
/// condition that the statement holds.
inline bool isLastOperandOfExpandedRest(const Expr *Condition,
                                        const Expr *Operand) {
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
  auto IsLastOperand = [&](const Expr *Cond, auto &Self) -> bool {
    const MatchTestExpr *Match = FindInstantiated(Cond, FindInstantiated);
    if (Match == nullptr)
      return false;
    for (const MatchTestInstantiation &Instantiation :
         Match->getInstantiations()) {
      const auto *Rest = dyn_cast_or_null<Expr>(Instantiation.Condition);
      if (Rest == nullptr)
        continue;
      for (const Expr *Last = Rest; Last != nullptr;) {
        Last = Last->IgnoreParens();
        if (Last == Operand)
          return true;
        if (const auto *Cleanups = dyn_cast<ExprWithCleanups>(Last))
          Last = Cleanups->getSubExpr();
        else if (const auto *BO = dyn_cast<BinaryOperator>(Last);
                 BO != nullptr && BO->isLogicalOp())
          Last = BO->getRHS();
        else
          Last = nullptr;
      }
      if (Self(Rest, Self))
        return true;
    }
    return false;
  };
  return IsLastOperand(Condition, IsLastOperand);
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
