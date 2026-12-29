//===--- EnterExpressionEvaluationContext.h ---------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_SEMA_ENTEREXPRESSIONEVALUATIONCONTEXT_H
#define LLVM_CLANG_SEMA_ENTEREXPRESSIONEVALUATIONCONTEXT_H

#include "clang/Sema/Sema.h"

namespace clang {

class Decl;

/// RAII object that enters a new expression evaluation context.
class EnterExpressionEvaluationContext {
  Sema &Actions;
  bool Entered = true;

public:
  EnterExpressionEvaluationContext(
      Sema &Actions, Sema::ExpressionEvaluationContext NewContext,
      Decl *LambdaContextDecl = nullptr,
      Sema::ExpressionEvaluationContextRecord::ExpressionKind ExprContext =
          Sema::ExpressionEvaluationContextRecord::EK_Other,
      bool ShouldEnter = true)
      : Actions(Actions), Entered(ShouldEnter) {
    if (Entered)
      Actions.PushExpressionEvaluationContext(NewContext, LambdaContextDecl,
                                              ExprContext);
  }
  EnterExpressionEvaluationContext(
      Sema &Actions, Sema::ExpressionEvaluationContext NewContext,
      Sema::ReuseLambdaContextDecl_t,
      Sema::ExpressionEvaluationContextRecord::ExpressionKind ExprContext =
          Sema::ExpressionEvaluationContextRecord::EK_Other)
      : Actions(Actions) {
    Actions.PushExpressionEvaluationContext(
        NewContext, Sema::ReuseLambdaContextDecl, ExprContext);
  }

  enum InitListTag { InitList };
  EnterExpressionEvaluationContext(Sema &Actions, InitListTag,
                                   bool ShouldEnter = true)
      : Actions(Actions), Entered(false) {
    // In C++11 onwards, narrowing checks are performed on the contents of
    // braced-init-lists, even when they occur within unevaluated operands.
    // Therefore we still need to instantiate constexpr functions used in such
    // a context.
    if (ShouldEnter && Actions.isUnevaluatedContext() &&
        Actions.getLangOpts().CPlusPlus11) {
      Actions.PushExpressionEvaluationContext(
          Sema::ExpressionEvaluationContext::UnevaluatedList);
      Entered = true;
    }
  }

  ~EnterExpressionEvaluationContext() {
    if (Entered)
      Actions.PopExpressionEvaluationContext();
  }
};

/// RAII object that enters the context of a match. The subject, the patterns
/// and the handlers hold full-expressions of their own: what the expression
/// that the match is an operand of has to clean up (the temporaries in front of
/// the match), and the odr-uses in it, are not finished by them. The immediate
/// invocations are those of the enclosing expression.
///
/// In a default argument or a default member initializer the subject and the
/// patterns are not made again where it is used: a handler is, see
/// InHandlerOfMatch.
class EnterMatchEvaluationContext {
  Sema &Actions;
  bool Entered;

public:
  explicit EnterMatchEvaluationContext(Sema &Actions)
      : Actions(Actions),
        Entered(!Actions.currentEvaluationContext().isUnevaluated()) {
    if (!Entered)
      return;
    // The default argument or default member initializer that the match is in
    // is used where the enclosing expression is.
    auto Initialized =
        Actions.currentEvaluationContext().DelayedDefaultInitializationContext;
    Actions.PushExpressionEvaluationContext(
        Actions.currentEvaluationContext().Context,
        Sema::ReuseLambdaContextDecl);
    Actions.currentEvaluationContext().DelayedDefaultInitializationContext =
        Initialized;
    Actions.currentEvaluationContext()
        .EvaluatesImmediateInvocationsWhereWritten = true;
  }
  ~EnterMatchEvaluationContext() {
    if (!Entered)
      return;
    Actions.leaveImmediateInvocationsToParentContext();
    // What the match creates is destroyed with the enclosing full-expression,
    // in a constant expression as well: the end of a constant-evaluated context
    // drops it.
    const CleanupInfo OfMatch = Actions.Cleanup;
    Actions.PopExpressionEvaluationContext();
    Actions.Cleanup.mergeFrom(OfMatch);
  }
  EnterMatchEvaluationContext(const EnterMatchEvaluationContext &) = delete;
  EnterMatchEvaluationContext &
  operator=(const EnterMatchEvaluationContext &) = delete;
};

/// RAII object for the handler of a match (see EnterMatchEvaluationContext):
/// what its value depends on is evaluated where that of the match is.
class InHandlerOfMatch {
  Sema::ImmediateInvocationsWhereWrittenRAII WhereWritten;

public:
  explicit InHandlerOfMatch(Sema &Actions)
      : WhereWritten(Actions, Actions.parentEvaluationContext()
                                  .EvaluatesImmediateInvocationsWhereWritten) {}
};

/// RAII object that enters a new function expression evaluation context.
class EnterExpressionEvaluationContextForFunction {
  Sema &Actions;

public:
  EnterExpressionEvaluationContextForFunction(
      Sema &Actions, Sema::ExpressionEvaluationContext NewContext,
      FunctionDecl *FD = nullptr)
      : Actions(Actions) {
    Actions.PushExpressionEvaluationContextForFunction(NewContext, FD);
  }
  ~EnterExpressionEvaluationContextForFunction() {
    Actions.PopExpressionEvaluationContext();
  }
};

} // namespace clang

#endif
