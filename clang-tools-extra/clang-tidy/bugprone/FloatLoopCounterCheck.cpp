//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "FloatLoopCounterCheck.h"
#include "../utils/ASTUtils.h"
#include "../utils/Matchers.h"
#include "clang/AST/ASTContext.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/ASTMatchers/ASTMatchers.h"

using namespace clang::ast_matchers;

namespace clang::tidy::bugprone {

void FloatLoopCounterCheck::registerMatchers(MatchFinder *Finder) {
  Finder->addMatcher(
      // The increment of a for statement whose case condition is expanded
      // (C++29) is in the instantiations of the condition, and so is the rest
      // of its condition after the `and`.
      forStmt(matchers::hasIncrementOrExpandedIncrement(forEachDescendant(
                  declRefExpr(hasType(realFloatingPointType()),
                              to(varDecl().bind("var")))
                      .bind("inc"))),
              matchers::hasConditionOrExpandedContinuation(forEachDescendant(
                  declRefExpr(hasType(realFloatingPointType()),
                              to(varDecl(equalsBoundNode("var"))))
                      .bind("cond"))))
          .bind("for"),
      this);
}

void FloatLoopCounterCheck::check(const MatchFinder::MatchResult &Result) {
  const auto *FS = Result.Nodes.getNodeAs<ForStmt>("for");
  assert(FS && "FS should not be null");

  const Expr *const Increment = utils::getIncrementOrExpandedIncrement(FS);
  diag(Increment->getBeginLoc(), "loop induction expression should not have "
                                 "floating-point type")
      << Result.Nodes.getNodeAs<DeclRefExpr>("inc")->getSourceRange()
      << Result.Nodes.getNodeAs<DeclRefExpr>("cond")->getSourceRange();

  if (!Increment->getType()->isRealFloatingType())
    if (const auto *V = Result.Nodes.getNodeAs<VarDecl>("var"))
      diag(V->getBeginLoc(), "floating-point type loop induction variable",
           DiagnosticIDs::Note);
}

} // namespace clang::tidy::bugprone
