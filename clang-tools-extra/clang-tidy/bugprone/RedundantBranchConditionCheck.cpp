//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "RedundantBranchConditionCheck.h"
#include "../utils/Aliasing.h"
#include "../utils/LexerUtils.h"
#include "../utils/Matchers.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ExpandedCaseCondition.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/Analysis/Analyses/ExprMutationAnalyzer.h"
#include "clang/Lex/Lexer.h"

using namespace clang::ast_matchers;
using clang::tidy::utils::hasPtrOrReferenceInFunc;

namespace clang::tidy::bugprone {

static const char CondVarStr[] = "cond_var";
static const char OuterIfStr[] = "outer_if";
static const char InnerIfStr[] = "inner_if";
static const char OuterIfVar1Str[] = "outer_if_var1";
static const char OuterIfVar2Str[] = "outer_if_var2";
static const char InnerIfVar1Str[] = "inner_if_var1";
static const char InnerIfVar2Str[] = "inner_if_var2";
static const char FuncStr[] = "func";

/// Returns whether `Var` is changed in range (`PrevS`..`NextS`).
static bool isChangedBefore(const Stmt *S, const Stmt *NextS, const Stmt *PrevS,
                            const VarDecl *Var, ASTContext *Context) {
  // The rest of an expanded case condition is an expression of its own (an
  // assignment in parentheses is an implicit cast of a parenthesized
  // expression), and the analyzer does not look for the mutation below a root
  // that is an implicit node: it only sees what the root contains.
  if (const auto *E = dyn_cast<Expr>(S))
    S = E->IgnoreParenImpCasts();
  ExprMutationAnalyzer MutAn(*S, *Context);
  const auto &SM = Context->getSourceManager();
  const Stmt *MutS = MutAn.findMutation(Var);
  return MutS &&
         SM.isBeforeInTranslationUnit(PrevS->getEndLoc(),
                                      MutS->getBeginLoc()) &&
         SM.isBeforeInTranslationUnit(MutS->getEndLoc(), NextS->getBeginLoc());
}

/// Collects the rest of the condition after each case condition in \p Cond
/// (C++29): the case conditions are operands of the `&&` chain, and every
/// alternative of one owns a copy of the rest, which can hold case conditions
/// as well.
static void collectContinuations(const Expr *Cond,
                                 SmallVectorImpl<const Stmt *> &Continuations) {
  Cond = MatchTestExpr::getConditionSubExpr(Cond);
  if (Cond == nullptr)
    return;
  if (const auto *Match = dyn_cast<MatchTestExpr>(Cond)) {
    for (const MatchTestInstantiation &Instantiation :
         Match->getInstantiations())
      if (const auto *Rest = dyn_cast_or_null<Expr>(Instantiation.Condition)) {
        Continuations.push_back(Rest);
        collectContinuations(Rest, Continuations);
      }
    return;
  }
  if (const auto *And = dyn_cast<BinaryOperator>(Cond);
      And && And->getOpcode() == BO_LAnd) {
    collectContinuations(And->getLHS(), Continuations);
    collectContinuations(And->getRHS(), Continuations);
  }
}

/// Whether \p Var is the condition \p Cond or an operand of its logical
/// operator.
static bool isConditionOrOperand(const Expr *Cond, const DeclRefExpr *Var) {
  Cond = Cond->IgnoreParenImpCasts();
  if (Cond == Var)
    return true;
  if (const auto *Op = dyn_cast<BinaryOperator>(Cond); Op && Op->isLogicalOp())
    return Op->getLHS()->IgnoreParenImpCasts() == Var ||
           Op->getRHS()->IgnoreParenImpCasts() == Var;
  return false;
}

void RedundantBranchConditionCheck::registerMatchers(MatchFinder *Finder) {
  const auto ImmutableVar =
      varDecl(anyOf(parmVarDecl(), hasLocalStorage()), hasType(isInteger()),
              unless(hasType(isVolatileQualified())))
          .bind(CondVarStr);
  // The rest of the condition of an if whose case condition is expanded (C++29)
  // is in the instantiations of the case condition, and so is the handler: the
  // statement holds the case condition alone, and an empty statement where the
  // handler was written. The parts are matched the way the operands of the `&&`
  // of the plain form are.
  Finder->addMatcher(
      ifStmt(
          matchers::hasConditionOrExpandedContinuation(anyOf(
              declRefExpr(hasDeclaration(ImmutableVar)).bind(OuterIfVar1Str),
              binaryOperator(
                  hasOperatorName("&&"),
                  hasEitherOperand(declRefExpr(hasDeclaration(ImmutableVar))
                                       .bind(OuterIfVar2Str))))),
          matchers::hasThenOrExpandedHandler(hasDescendant(
              ifStmt(matchers::hasConditionOrExpandedContinuation(anyOf(
                         declRefExpr(hasDeclaration(
                                         varDecl(equalsBoundNode(CondVarStr))))
                             .bind(InnerIfVar1Str),
                         binaryOperator(
                             hasAnyOperatorName("&&", "||"),
                             hasEitherOperand(
                                 declRefExpr(hasDeclaration(varDecl(
                                                 equalsBoundNode(CondVarStr))))
                                     .bind(InnerIfVar2Str))))))
                  .bind(InnerIfStr))),
          forFunction(functionDecl().bind(FuncStr)))
          .bind(OuterIfStr),
      this);
  // FIXME: Handle longer conjunctive and disjunctive clauses.
}

void RedundantBranchConditionCheck::check(
    const MatchFinder::MatchResult &Result) {
  const auto *OuterIf = Result.Nodes.getNodeAs<IfStmt>(OuterIfStr);
  const auto *InnerIf = Result.Nodes.getNodeAs<IfStmt>(InnerIfStr);
  const auto *CondVar = Result.Nodes.getNodeAs<VarDecl>(CondVarStr);
  const auto *Func = Result.Nodes.getNodeAs<FunctionDecl>(FuncStr);

  const DeclRefExpr *OuterIfVar = nullptr, *InnerIfVar = nullptr;
  if (const auto *Inner = Result.Nodes.getNodeAs<DeclRefExpr>(InnerIfVar1Str))
    InnerIfVar = Inner;
  else
    InnerIfVar = Result.Nodes.getNodeAs<DeclRefExpr>(InnerIfVar2Str);
  if (const auto *Outer = Result.Nodes.getNodeAs<DeclRefExpr>(OuterIfVar1Str))
    OuterIfVar = Outer;
  else
    OuterIfVar = Result.Nodes.getNodeAs<DeclRefExpr>(OuterIfVar2Str);

  if (OuterIfVar && InnerIfVar) {
    if (isChangedBefore(getThenOrExpandedHandler(OuterIf), InnerIfVar,
                        OuterIfVar, CondVar, Result.Context))
      return;

    if (isChangedBefore(OuterIf->getCond(), InnerIfVar, OuterIfVar, CondVar,
                        Result.Context))
      return;

    // The rest of the condition of an expanded case condition: the statement's
    // condition is the case condition alone, and the rest is in each of its
    // alternatives (the alternatives that the matchers did not follow too).
    SmallVector<const Stmt *, 4> Continuations;
    collectContinuations(OuterIf->getCond(), Continuations);
    for (const Stmt *Continuation : Continuations)
      if (isChangedBefore(Continuation, InnerIfVar, OuterIfVar, CondVar,
                          Result.Context))
        return;
  }

  // If the variable has an alias then it can be changed by that alias as well.
  // FIXME: could potentially support tracking pointers and references in the
  // future to improve catching true positives through aliases.
  if (hasPtrOrReferenceInFunc(Func, CondVar))
    return;

  auto Diag = diag(InnerIf->getBeginLoc(), "redundant condition %0") << CondVar;

  // The variable is in the rest of an expanded case condition (C++29): the
  // condition of the statement is the case condition alone, and removing the
  // inner if or the operand would edit text that the statement's condition
  // does not map to.
  if (!InnerIfVar || !isConditionOrOperand(InnerIf->getCond(), InnerIfVar))
    return;

  // For standalone condition variables and for "or" binary operations we simply
  // remove the inner `if`.
  const auto *BinOpCond =
      dyn_cast<BinaryOperator>(InnerIf->getCond()->IgnoreParenImpCasts());

  if (isa<DeclRefExpr>(InnerIf->getCond()->IgnoreParenImpCasts()) ||
      (BinOpCond && BinOpCond->getOpcode() == BO_LOr)) {
    const SourceLocation IfBegin = InnerIf->getBeginLoc();
    const Stmt *Body = getThenOrExpandedHandler(InnerIf);
    const Expr *OtherSide = nullptr;
    if (BinOpCond) {
      const auto *LeftDRE =
          dyn_cast<DeclRefExpr>(BinOpCond->getLHS()->IgnoreParenImpCasts());
      if (LeftDRE && LeftDRE->getDecl() == CondVar)
        OtherSide = BinOpCond->getRHS();
      else
        OtherSide = BinOpCond->getLHS();
    }

    SourceLocation IfEnd = Body->getBeginLoc().getLocWithOffset(-1);

    // For compound statements also remove the left brace.
    if (isa<CompoundStmt>(Body))
      IfEnd = Body->getBeginLoc();

    // If the other side has side effects then keep it.
    if (OtherSide && OtherSide->HasSideEffects(*Result.Context)) {
      const SourceLocation BeforeOtherSide =
          OtherSide->getBeginLoc().getLocWithOffset(-1);
      const SourceLocation AfterOtherSide =
          utils::lexer::findNextTokenSkippingComments(
              OtherSide->getEndLoc(), *Result.SourceManager, getLangOpts())
              ->getLocation();
      Diag << FixItHint::CreateRemoval(
                  CharSourceRange::getTokenRange(IfBegin, BeforeOtherSide))
           << FixItHint::CreateInsertion(AfterOtherSide, ";")
           << FixItHint::CreateRemoval(
                  CharSourceRange::getTokenRange(AfterOtherSide, IfEnd));
    } else {
      Diag << FixItHint::CreateRemoval(
          CharSourceRange::getTokenRange(IfBegin, IfEnd));
    }

    // For compound statements also remove the right brace at the end.
    if (isa<CompoundStmt>(Body))
      Diag << FixItHint::CreateRemoval(
          CharSourceRange::getTokenRange(Body->getEndLoc(), Body->getEndLoc()));

    // For "and" binary operations we remove the "and" operation with the
    // condition variable from the inner if.
  } else {
    const auto *CondOp =
        cast<BinaryOperator>(InnerIf->getCond()->IgnoreParenImpCasts());
    const auto *LeftDRE =
        dyn_cast<DeclRefExpr>(CondOp->getLHS()->IgnoreParenImpCasts());
    if (LeftDRE && LeftDRE->getDecl() == CondVar) {
      const SourceLocation BeforeRHS =
          CondOp->getRHS()->getBeginLoc().getLocWithOffset(-1);
      Diag << FixItHint::CreateRemoval(CharSourceRange::getTokenRange(
          CondOp->getLHS()->getBeginLoc(), BeforeRHS));
    } else {
      const SourceLocation AfterLHS =
          utils::lexer::findNextTokenSkippingComments(
              CondOp->getLHS()->getEndLoc(), *Result.SourceManager,
              getLangOpts())
              ->getLocation();
      Diag << FixItHint::CreateRemoval(CharSourceRange::getTokenRange(
          AfterLHS, CondOp->getRHS()->getEndLoc()));
    }
  }
}

} // namespace clang::tidy::bugprone
