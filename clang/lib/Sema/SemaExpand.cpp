//===--- SemaExpand.cpp - Semantic Analysis for Expansion Statements-------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file implements semantic analysis for expansion statements.
//
//===----------------------------------------------------------------------===//

#include "CheckExprLifetime.h"
#include "clang/AST/Decl.h"
#include "clang/AST/MangleNumberingContext.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/Type.h"
#include "clang/Basic/DiagnosticAST.h"
#include "clang/Basic/DiagnosticParse.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Overload.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/Template.h"
#include "llvm/Support/SaveAndRestore.h"


using namespace clang;
using namespace sema;

namespace {

VarDecl *ExtractVarDecl(Stmt *S) {
  if (auto *DS = dyn_cast_or_null<DeclStmt>(S); S)
    if (Decl *D = DS->getSingleDecl(); D && !D->isInvalidDecl())
      return dyn_cast<VarDecl>(D);
  return nullptr;
}

unsigned ExtractParmVarDeclDepth(Expr *E) {
  if (auto *DRE = dyn_cast<DeclRefExpr>(E)) {
    if (auto *PVD = cast<NonTypeTemplateParmDecl>(DRE->getDecl()))
      return PVD->getDepth();
  } else if (auto *SNTTPE = cast<SubstNonTypeTemplateParmExpr>(E)) {
    if (auto *PVD = cast<NonTypeTemplateParmDecl>(SNTTPE->getAssociatedDecl()))
      return PVD->getDepth();
  }
  return 0;
}

/// The range of an expansion statement without the full-expression that it was
/// parsed or transformed as. The initializer of the variable that holds the
/// range is the full-expression: one inside of it would end the temporaries
/// that live as long as the variable with the initializer.
Expr *takeRangeOfFullExpr(Sema &S, Expr *Range) {
  auto *Full = dyn_cast<ExprWithCleanups>(Range);
  if (!Full)
    return Range;
  S.Cleanup.setExprNeedsCleanups(Full->cleanupsHaveSideEffects());
  S.ExprCleanupObjects.append(Full->getObjects().begin(),
                              Full->getObjects().end());
  return Full->getSubExpr();
}

/// What the number of expansions of an iterating expansion statement is
/// evaluated from ([stmt.expand]p5): how often an iterator is incremented until
/// it equals the end.
///
///   [&] consteval {
///     std::ptrdiff_t result = 0;
///     auto b = begin-expr;
///     auto e = end-expr;
///     for (; b != e; ++b) ++result;
///     return result; // distance from begin to end
///   }()
///
/// (The body is the one of a do-expression, which needs no closure type and no
/// capture of the range.) If the iterators depend on a template parameter, the
/// result is one that does.
ExprResult makeIterableExpansionSizeExpr(Sema &S, VarDecl *RangeVar) {
  EnterExpressionEvaluationContext ExprEvalCtx(
      S, Sema::ExpressionEvaluationContext::ImmediateFunctionContext);

  SourceLocation RangeLoc = RangeVar->getBeginLoc();

  DeclarationNameInfo BeginName(&S.PP.getIdentifierTable().get("begin"),
                                RangeLoc);
  LookupResult BeginLR(S, BeginName, Sema::LookupMemberName);
  {
    if (auto *RD = RangeVar->getType().getNonReferenceType()->getAsCXXRecordDecl())
      S.LookupQualifiedName(BeginLR, RD);
  }

  DeclarationNameInfo EndName(&S.PP.getIdentifierTable().get("end"), RangeLoc);
  LookupResult EndLR(S, EndName, Sema::LookupMemberName);
  {
    if (auto *RD = RangeVar->getType().getNonReferenceType()->getAsCXXRecordDecl())
      S.LookupQualifiedName(EndLR, RD);
  }

  Expr *VarRef;
  {
    DeclarationNameInfo Name(RangeVar->getDeclName(), RangeVar->getBeginLoc());
    // A DeclRefExpr's type must never itself be a reference type (see the
    // sibling VarRef construction in tryMakeCXXIterableExpansionSelectExpr,
    // which already strips it via 'Range->getType()' being non-reference to
    // begin with). RangeVar's *declared* type is now a genuine reference
    // (see the 'getAutoRRefDeductType()' comment above) rather than the
    // by-value const copy it used to be, so it must be stripped here too --
    // otherwise Sema::BuildDeclRefExpr crashes
    // ("Expressions can't have reference type", Expr::setType).
    VarRef = S.BuildDeclRefExpr(RangeVar, RangeVar->getType().getNonReferenceType(),
                                VK_LValue, Name, nullptr, RangeVar);
  }
  assert(VarRef);

  ExprResult BeginResult;
  {
    OverloadCandidateSet CandidateSet(RangeLoc,
                                      OverloadCandidateSet::CSK_Normal);
    Sema::ForRangeStatus Status =
        S.BuildForRangeBeginEndCall(RangeLoc, RangeLoc, BeginName, BeginLR,
                                    &CandidateSet, VarRef, &BeginResult);
    if (Status != Sema::FRS_Success)
      return ExprError();
    assert(!BeginResult.isInvalid());
  }
  Expr *Begin = BeginResult.get();

  ExprResult EndResult;
  {
    OverloadCandidateSet CandidateSet(RangeLoc,
                                      OverloadCandidateSet::CSK_Normal);
    Sema::ForRangeStatus Status =
        S.BuildForRangeBeginEndCall(RangeLoc, RangeLoc, EndName, EndLR,
                                    &CandidateSet, VarRef, &EndResult);
    if (Status != Sema::FRS_Success)
      return ExprError();
    assert(!EndResult.isInvalid());
  }
  Expr *End = EndResult.get();

  if (Begin->isValueDependent())
    return Begin;
  if (End->isValueDependent())
    return End;

  ASTContext &Context = S.Context;
  auto Declare = [&](StringRef Name, QualType Type, Expr *Init) -> VarDecl * {
    auto *Var =
        VarDecl::Create(Context, RangeVar->getDeclContext(), RangeLoc, RangeLoc,
                        &Context.Idents.get(Name), Type,
                        Context.getTrivialTypeSourceInfo(Type), SC_Auto);
    Var->setImplicit();
    S.AddInitializerToDecl(Var, Init, /*DirectInit=*/false);
    return Var->isInvalidDecl() ? nullptr : Var;
  };
  QualType ResultTy = Context.getPointerDiffType();
  VarDecl *Result =
      Declare("__result", ResultTy,
              IntegerLiteral::Create(
                  Context, llvm::APInt(Context.getTypeSize(ResultTy), 0),
                  ResultTy, RangeLoc));
  VarDecl *B = Declare("__b", Context.getAutoDeductType(), Begin);
  VarDecl *E = Declare("__e", Context.getAutoDeductType(), End);
  if (!Result || !B || !E)
    return ExprError();
  auto Name = [&](VarDecl *Var) {
    return S.BuildDeclRefExpr(Var, Var->getType().getNonReferenceType(),
                              VK_LValue, RangeLoc);
  };

  UnresolvedSet<1> NoFns;
  ExprResult Cond =
      S.CreateOverloadedBinOp(RangeLoc, BO_NE, NoFns, Name(B), Name(E));
  if (Cond.isUsable())
    Cond = S.PerformContextuallyConvertToBool(Cond.get());
  if (Cond.isUsable())
    Cond = S.ActOnFinishFullExpr(Cond.get(), RangeLoc,
                                 /*DiscardedValue=*/false);
  if (!Cond.isUsable())
    return ExprError();
  ExprResult Increment =
      S.CreateOverloadedUnaryOp(RangeLoc, UO_PreInc, NoFns, Name(B));
  if (Increment.isUsable())
    Increment = S.ActOnFinishFullExpr(Increment.get(), RangeLoc,
                                      /*DiscardedValue=*/false);
  ExprResult Count = S.CreateBuiltinUnaryOp(RangeLoc, UO_PreInc, Name(Result));
  ExprResult Value = S.DefaultLvalueConversion(Name(Result));
  if (!Increment.isUsable() || !Count.isUsable() || !Value.isUsable())
    return ExprError();

  Decl *Vars[] = {Result, B, E};
  Stmt *Body[] = {
      new (Context)
          DeclStmt(DeclGroupRef::Create(Context, Vars, std::size(Vars)),
                   RangeLoc, RangeLoc),
      new (Context) ForStmt(Context, /*Init=*/nullptr, Cond.get(),
                            /*condVar=*/nullptr, Increment.get(), Count.get(),
                            RangeLoc, RangeLoc, RangeLoc),
      new (Context) DoReturnStmt(RangeLoc, Value.get())};
  return new (Context) DoExpr(
      /*InitStmt=*/nullptr,
      CompoundStmt::Create(Context, Body, FPOptionsOverride(), RangeLoc,
                           RangeLoc),
      ResultTy, VK_PRValue, /*ExplicitType=*/nullptr, RangeLoc, RangeLoc,
      RangeLoc, /*TemplateDepth=*/0);
}

// Returns 'true' if the 'Range' is an iterable expression, and 'false'
// otherwise. If 'true', then 'Result' contains the resulting
// 'CXXIterableExpansionSelectExpr' (or error).
bool tryMakeCXXIterableExpansionSelectExpr(
    Sema &S, Expr *Range, Expr *TParamRef, VarDecl *ExpansionVar,
    ArrayRef<MaterializeTemporaryExpr *> LifetimeExtendTemps,
    ExprResult &SelectResult) {
  auto Ctx = Sema::ExpressionEvaluationContext::PotentiallyEvaluated;
  if (ExpansionVar->isConstexpr())
    Ctx = Sema::ExpressionEvaluationContext::ImmediateFunctionContext;
  EnterExpressionEvaluationContext ExprEvalCtx(S, Ctx);
  llvm::SaveAndRestore<DeclContext *> StatementContext(S.CurContext);

  if (Range->getType()->isArrayType())
    return false;
  SourceLocation RangeLoc = Range->getExprLoc();

  DeclarationNameInfo BeginName(&S.PP.getIdentifierTable().get("begin"),
                                RangeLoc);
  LookupResult BeginLR(S, BeginName, Sema::LookupMemberName);
  {
    if (auto *RD = Range->getType().getNonReferenceType()->getAsCXXRecordDecl())
      S.LookupQualifiedName(BeginLR, RD);
  }

  VarDecl *RangeVar;
  Expr *VarRef;
  {
    assert(isa<ExpansionStmtDecl>(S.CurContext));
    DeclContext *DC = S.CurContext;
    while (isa<ExpansionStmtDecl>(DC))
      DC = DC->getParent();

    IdentifierInfo *II = &S.PP.getIdentifierTable().get("__range");
    // The hidden '__range' used to always be a const-qualified BY-VALUE
    // copy ('Range->getType().withConst()'), constructed here unconditionally
    // -- via the AddInitializerToDecl call below -- before this function has
    // even determined whether the type is iterable (that's decided later, by
    // the begin()/end() lookups). For a range type with a deleted or
    // inaccessible copy constructor (e.g. a std::tuple holding a
    // std::unique_ptr), that copy attempt is a hard, non-SFINAE diagnostic
    // that fires regardless of whether this iterable path ultimately
    // applies, permanently corrupting a 'template for' over such a type even
    // though the destructurable path below never needed a copy at all (see
    // issue #181).
    //
    // An lvalue range denotes the original object and must not be copied:
    // besides making mutations visible, preserving its cv-qualification
    // allows the usual begin()/end() overload resolution. Keep the existing
    // by-value path for non-lvalues, whose lifetime and constant-evaluation
    // behavior is relied on by prvalue reflection ranges. In particular,
    // this also avoids instantiating a copy for non-copyable tuple-like
    // ranges, where this function is tried before destructuring (issue #181).
    // The object that a prvalue initializes has the type of the range: only the
    // variable of a constexpr expansion variable is const.
    QualType CopyQT = Range->getType();
    if (ExpansionVar->isConstexpr())
      CopyQT = CopyQT.withConst();
    // [stmt.expand]: the range variable is 'decltype(auto) range =
    // (expansion-initializer)', so an lvalue range always denotes the
    // original object by reference. For a constexpr expansion variable the
    // reference must be constexpr-referenceable (P2686R5): a static object or
    // an automatic object of the same function parameter scope; anything else
    // is ill-formed rather than silently iterating a copy.
    // An xvalue range gives 'T&&' (decltype((xvalue)) is 'T&&'): it denotes the
    // original object too. Only a prvalue is materialized by value.
    bool BindByReference = Range->isLValue();
    bool BindByRvalueReference = Range->isXValue();
    QualType QT =
        BindByRvalueReference
            ? S.BuildReferenceType(Range->getType(), /*SpelledAsLValue=*/false,
                                   Range->getBeginLoc(), DeclarationName())
        : !BindByReference
            ? CopyQT
            : S.BuildReferenceType(Range->getType(), /*SpelledAsLValue=*/true,
                                   Range->getBeginLoc(), DeclarationName());
    TypeSourceInfo *TSI = S.Context.getTrivialTypeSourceInfo(QT);

    RangeVar = VarDecl::Create(S.Context, DC, Range->getBeginLoc(),
                               Range->getBeginLoc(), II, QT, TSI, SC_Auto);
    // Range-based for's analogous synthesized __range/__begin/__end marks
    // itself implicit (Sema::BuildCXXForRangeStmt, SemaStmt.cpp); this one
    // didn't, which is why clang-tidy's bugprone-reserved-identifier and
    // readability-identifier-naming (both gate solely on Decl::isImplicit())
    // flagged every `template for` loop's synthesized __range, forcing a
    // NOLINT around ordinary user code (docs/CONTRACTS_HARDENING.md M5).
    // Deliberately not also calling setCXXForRangeImplicitVar(true): that
    // flag carries range-for-specific semantics consumed elsewhere in
    // Sema/CodeGen; isImplicit() alone is what both tidy checks need.
    RangeVar->setImplicit();
    if (ExpansionVar->isConstexpr())
      RangeVar->setConstexpr(true);
    // [class.temporary]p9: the temporaries live as long as the reference that
    // the range initializes. One that is a prvalue initializes an object.
    if (QT->isReferenceType())
      S.extendTemporariesOfExpansion(RangeVar, LifetimeExtendTemps);

    S.AddInitializerToDecl(RangeVar, takeRangeOfFullExpr(S, Range), false);
    if (RangeVar->isInvalidDecl()) {
      SelectResult = ExprError();
      return true;
    }
    if (QT->isReferenceType() && !RangeVar->isConstexpr())
      sema::extendMatchSubjects(RangeVar);

    // The iterator is declared once, in what the statement is in, as the
    // structured binding of a destructuring statement is.
    if (!ExpansionVar->isConstexpr())
      S.CurContext = S.CurContext->getParent();

    DeclarationNameInfo Name(II, Range->getBeginLoc());
    VarRef = S.BuildDeclRefExpr(RangeVar,
                                RangeVar->getType().getNonReferenceType(),
                                VK_LValue, Name, nullptr, RangeVar);
  }

  ExprResult BeginResult;
  {
    OverloadCandidateSet CandidateSet(RangeLoc,
                                      OverloadCandidateSet::CSK_Normal);
    Sema::ForRangeStatus Status =
        S.BuildForRangeBeginEndCall(RangeLoc, RangeLoc, BeginName, BeginLR,
                                    &CandidateSet, VarRef, &BeginResult);
    if (Status != Sema::FRS_Success)
      return false;
    assert(!BeginResult.isInvalid());
  }
  Expr *Begin = BeginResult.get();

  // Assume an error, unless we write something else.
  SelectResult = ExprError();

  // [stmt.expand]p5: `auto begin = begin-expr;` is in front of the
  // instantiations, and is evaluated once. (Nothing can tell how often the one
  // of a constexpr expansion variable is.)
  VarDecl *BeginVar = nullptr;
  if (!ExpansionVar->isConstexpr()) {
    QualType BeginTy = S.Context.getAutoDeductType();
    BeginVar = VarDecl::Create(
        S.Context, RangeVar->getDeclContext(), Range->getBeginLoc(),
        Range->getBeginLoc(), &S.PP.getIdentifierTable().get("__begin"),
        BeginTy, S.Context.getTrivialTypeSourceInfo(BeginTy), SC_Auto);
    BeginVar->setImplicit();
    S.AddInitializerToDecl(BeginVar, Begin, /*DirectInit=*/false);
    if (BeginVar->isInvalidDecl())
      return true;
    S.CurContext = StatementContext.get();
    Begin = S.BuildDeclRefExpr(BeginVar, BeginVar->getType(), VK_LValue,
                               Range->getBeginLoc());
  }

  // The iterator of an expansion is `begin + decltype(begin - begin){i}`, where
  // i is a prvalue of type std::ptrdiff_t.
  Expr *Index = TParamRef;
  {
    QualType IndexTy;
    {
      EnterExpressionEvaluationContext Unevaluated(
          S, Sema::ExpressionEvaluationContext::Unevaluated,
          /*LambdaContextDecl=*/nullptr,
          Sema::ExpressionEvaluationContextRecord::EK_Decltype);
      ExprResult Difference = S.CreateOverloadedBinOp(
          RangeLoc, BO_Sub, UnresolvedSet<1>(), Begin, Begin);
      if (Difference.isInvalid())
        return true;
      IndexTy = S.getDecltypeForExpr(Difference.get());
    }
    if (!S.Context.hasSameType(IndexTy, TParamRef->getType())) {
      ExprResult ER = S.ActOnInitList(RangeLoc, Index, RangeLoc);
      if (!ER.isUsable())
        return true;
      Index = ER.get();
      ER = S.BuildCXXTypeConstructExpr(
          S.Context.getTrivialTypeSourceInfo(IndexTy, RangeLoc), RangeLoc,
          Index, RangeLoc, /*ListInitialization=*/true);
      if (!ER.isUsable())
        return true;
      Index = ER.get();
    }
  }

  OverloadedOperatorKind Op = OO_Plus;
  DeclarationName OpName(S.Context.DeclarationNames.getCXXOperatorName(Op));

  Expr *Args[2] = {Begin, Index};
  OverloadCandidateSet CandidateSet(RangeLoc,
                                    OverloadCandidateSet::CSK_Operator);
  S.AddArgumentDependentLookupCandidates(OpName, RangeLoc, Args, nullptr,
                                         CandidateSet);

  UnresolvedSet<4> Fns;
  S.AddFunctionCandidates(Fns, Args, CandidateSet);

  ExprResult ER = S.CreateOverloadedBinOp(RangeLoc, BO_Add, Fns, Begin, Index);
  if (ER.isInvalid())
    return true;
  Expr *UnaryArg[1] = {ER.get()};

  Op = OO_Star;
  OpName = S.Context.DeclarationNames.getCXXOperatorName(Op);

  CandidateSet.clear(OverloadCandidateSet::CSK_Operator);
  S.AddArgumentDependentLookupCandidates(OpName, RangeLoc, UnaryArg, nullptr,
                                         CandidateSet);

  Fns.clear();
  S.AddFunctionCandidates(Fns, UnaryArg, CandidateSet);

  ExprResult Impl = S.CreateOverloadedUnaryOp(RangeLoc, UO_Deref, Fns,
                                              ER.get());
  if (Impl.isInvalid())
    return true;

  SelectResult =
      S.BuildCXXIterableExpansionSelectExpr(RangeVar, BeginVar, Impl.get());
  return true;
}

ExprResult makeCXXDestructurableExpansionSelectExpr(
    Sema &S, Expr *Range, Expr *TParamRef, VarDecl *ExpansionVar,
    ArrayRef<MaterializeTemporaryExpr *> LifetimeExtendTemps) {
  auto Ctx = Sema::ExpressionEvaluationContext::PotentiallyEvaluated;
  if (ExpansionVar->isConstexpr())
    Ctx = Sema::ExpressionEvaluationContext::ImmediateFunctionContext;
  EnterExpressionEvaluationContext ExprEvalCtx(S, Ctx);

  // The structured binding is declared once, in front of the instantiations, in
  // what the statement is in. (In the context of the statement, a dependent
  // one, the functions that the binding calls would not be instantiated.)
  llvm::SaveAndRestore<DeclContext *> EnclosingContext(S.CurContext);
  if (isa<ExpansionStmtDecl>(S.CurContext))
    S.CurContext = S.CurContext->getParent();

  UnsignedOrNone Arity =
      S.GetDecompositionElementCount(Range->getType(), Range->getBeginLoc());
  if (!Arity) {
    // The count query can fail silently for scalar and union types. Use the
    // structured binding diagnostic for these invalid expansion initializers.
    const CXXRecordDecl *RD = Range->getType()->getAsCXXRecordDecl();
    if (!RD || RD->isUnion())
      S.Diag(Range->getBeginLoc(), diag::err_decomp_decl_unbindable_type)
          << DeclarationName() << !RD << Range->getType();
    return ExprError();
  }

  // [stmt.expand]p5: the bindings are those of `auto &&[u0, ...] = range`,
  // whatever the expansion variable is declared as: the range is not copied,
  // and the bindings of an lvalue name its elements. A constexpr expansion
  // variable that is not a reference reads the elements, which a constant
  // expression cannot do with those of a temporary that is not const: the
  // binding of a prvalue is the object then.
  QualType QT = S.Context.getAutoDeductType();
  if (!ExpansionVar->isConstexpr() || Range->isGLValue() ||
      ExpansionVar->getType()->isReferenceType())
    QT = S.BuildReferenceType(QT, /*SpelledAsLValue=*/false,
                              Range->getBeginLoc(), DeclarationName());

  SmallVector<BindingDecl *, 4> Bindings;
  for (size_t k = 0; k < *Arity; ++k) {
    Bindings.push_back(BindingDecl::Create(S.Context, S.CurContext,
                                           Range->getBeginLoc(),
                                           /*IdentifierInfo=*/nullptr, QT));
  }

  TypeSourceInfo *TSI = S.Context.getTrivialTypeSourceInfo(QT);
  DecompositionDecl *DD = DecompositionDecl::Create(S.Context, S.CurContext,
                                                    Range->getBeginLoc(),
                                                    Range->getBeginLoc(),
                                                    QT, TSI,
                                                    SC_Auto, Bindings);
  DD->setImplicit();
  if (ExpansionVar->isConstexpr())
    DD->setConstexpr(true);

  S.extendTemporariesOfExpansion(DD, LifetimeExtendTemps);
  S.AddInitializerToDecl(DD, takeRangeOfFullExpr(S, Range), false);
  if (DD->isInvalidDecl())
    return ExprError();
  if (!DD->isConstexpr())
    sema::extendMatchSubjects(DD);

  return CXXDestructurableExpansionSelectExpr::Create(S.Context, DD,
                                                      TParamRef, ExpansionVar);
}
}  // close anonymous namespace

StmtResult Sema::ActOnCXXExpansionStmt(
    NonTypeTemplateParmDecl *NTTP, SourceLocation TemplateKWLoc,
    SourceLocation ForLoc, SourceLocation LParenLoc, Stmt *Init,
    Stmt *ExpansionVarStmt, SourceLocation ColonLoc, Expr *Range,
    SourceLocation RParenLoc, BuildForRangeKind Kind,
    ArrayRef<MaterializeTemporaryExpr *> LifetimeExtendTemps) {
  VarDecl *ExpansionVar = ExtractVarDecl(ExpansionVarStmt);
  if (!ExpansionVar)
    return StmtError();
  // The body is parsed after an error too, and can name the variable, which has
  // no type without an initializer.
  if (!Range || Kind == BFRK_Check) {
    ActOnInitializerError(ExpansionVar);
    return StmtError();
  }

  // Build a 'DeclRefExpr' designating the template parameter '__N'.
  ExprResult ER = BuildDeclRefExpr(NTTP, NTTP->getType(), VK_PRValue, ColonLoc);
  if (ER.isInvalid())
    return StmtError();
  Expr *TParamRef = ER.get();

  ER = BuildCXXExpansionSelectExpr(Range, TParamRef, ExpansionVar,
                                   LifetimeExtendTemps);
  if (ER.isInvalid()) {
    ActOnInitializerError(ExpansionVar);
    return StmtError();
  }
  Expr *Select = ER.get();

  assert(!ExpansionVar->getInit());
  AddInitializerToDecl(ExpansionVar, Select, false);
  if (ExpansionVar->isInvalidDecl())
    return StmtError();

  return BuildCXXExpansionStmt(TemplateKWLoc, ForLoc, LParenLoc, Init,
                               ExpansionVarStmt, ColonLoc, RParenLoc,
                               TParamRef);
}

void Sema::extendTemporariesOfExpansion(
    VarDecl *Var, ArrayRef<MaterializeTemporaryExpr *> Temps) {
  InitializedEntity Entity = InitializedEntity::InitializeVariable(Var);
  for (MaterializeTemporaryExpr *MTE : Temps)
    MTE->setExtendingDecl(Var, Entity.allocateManglingNumber());
}

StmtResult Sema::BuildCXXExpansionStmt(SourceLocation TemplateKWLoc,
                                       SourceLocation ForLoc,
                                       SourceLocation LParenLoc, Stmt *Init,
                                       Stmt *ExpansionVarStmt,
                                       SourceLocation ColonLoc,
                                       SourceLocation RParenLoc,
                                       Expr *TParamRef) {
  VarDecl *ExpansionVar = ExtractVarDecl(ExpansionVarStmt);
  if (!ExpansionVar)
    return StmtError();
  Expr *Select = ExpansionVar->getInit();
  assert(Select);

  if (auto *WithCleanups = dyn_cast<ExprWithCleanups>(Select))
    Select = WithCleanups->getSubExpr();

  if (isa<CXXExpansionInitListSelectExpr>(Select)) {
    return BuildCXXInitListExpansionStmt(TemplateKWLoc, ForLoc, LParenLoc,
                                         Init, ExpansionVarStmt, ColonLoc,
                                         RParenLoc, TParamRef);
  } else if (isa<CXXIndeterminateExpansionSelectExpr>(Select)) {
    return BuildCXXIndeterminateExpansionStmt(TemplateKWLoc, ForLoc, LParenLoc,
                                              Init, ExpansionVarStmt, ColonLoc,
                                              RParenLoc, TParamRef);
  } else if (isa<CXXDestructurableExpansionSelectExpr>(Select)) {
    return BuildCXXDestructurableExpansionStmt(TemplateKWLoc, ForLoc, LParenLoc,
                                               Init, ExpansionVarStmt, ColonLoc,
                                               RParenLoc, TParamRef);
  } else if (auto *IESE = dyn_cast<CXXIterableExpansionSelectExpr>(Select)) {
    ExprResult Size = makeIterableExpansionSizeExpr(*this, IESE->getRangeVar());
    if (Size.isInvalid()) {
      Diag(IESE->getExprLoc(), diag::err_compute_expansion_size_index) << 0;
      return StmtError();
    }
    return BuildCXXIterableExpansionStmt(TemplateKWLoc, ForLoc, LParenLoc, Init,
                                         ExpansionVarStmt, ColonLoc, RParenLoc,
                                         TParamRef, Size.get());
  }
  llvm_unreachable("unknown expansion select expression");
}

StmtResult
Sema::BuildCXXIndeterminateExpansionStmt(SourceLocation TemplateKWLoc,
                                         SourceLocation ForLoc,
                                         SourceLocation LParenLoc,
                                         Stmt *Init, Stmt *ExpansionVarStmt,
                                         SourceLocation ColonLoc,
                                         SourceLocation RParenLoc,
                                         Expr *TParamRef) {
  return CXXIndeterminateExpansionStmt::Create(
          Context, Init, cast<DeclStmt>(ExpansionVarStmt), TemplateKWLoc,
          ForLoc, LParenLoc, ColonLoc, RParenLoc, TParamRef);
}

StmtResult
Sema::BuildCXXIterableExpansionStmt(SourceLocation TemplateKWLoc,
                                    SourceLocation ForLoc,
                                    SourceLocation LParenLoc,
                                    Stmt *Init, Stmt *ExpansionVarStmt,
                                    SourceLocation ColonLoc,
                                    SourceLocation RParenLoc,
                                    Expr *TParamRef, Expr *SizeExpr) {
  unsigned NumExpansions = 0;
  if (!SizeExpr->isValueDependent()) {
    Expr::EvalResult ER;
    SmallVector<PartialDiagnosticAt, 4> Notes;
    ER.Diag = &Notes;

    if (SizeExpr->EvaluateAsInt(ER, Context, Expr::SE_NoSideEffects,
                                /*InConstantContext=*/true) &&
        Notes.empty())
      NumExpansions = ER.Val.getInt().getZExtValue();
    else {
      // The outermost "call" is the loop that counts, which is not written in
      // the program.
      if (!Notes.empty() &&
          Notes.back().second.getDiagID() == diag::note_constexpr_call_here)
        Notes.pop_back();
      Diag(SizeExpr->getExprLoc(), diag::err_compute_expansion_size_index) << 0;
      for (auto D : Notes)
        Diag(D.first, D.second);

      return StmtError();
    }
    // The number is known, and the loop that counted is not part of the
    // program: no tool is to see it.
    SizeExpr = nullptr;
  }

  return CXXIterableExpansionStmt::Create(
          Context, Init, cast<DeclStmt>(ExpansionVarStmt), SizeExpr,
          NumExpansions, TemplateKWLoc, ForLoc, LParenLoc, ColonLoc, RParenLoc,
          TParamRef);
}

StmtResult
Sema::BuildCXXDestructurableExpansionStmt(SourceLocation TemplateKWLoc,
                                          SourceLocation ForLoc,
                                          SourceLocation LParenLoc,
                                          Stmt *Init, Stmt *ExpansionVarStmt,
                                          SourceLocation ColonLoc,
                                          SourceLocation RParenLoc,
                                          Expr *TParamRef) {
  return CXXDestructurableExpansionStmt::Create(
          Context, Init, cast<DeclStmt>(ExpansionVarStmt), TemplateKWLoc,
          ForLoc, LParenLoc, ColonLoc, RParenLoc, TParamRef);
}

StmtResult Sema::BuildCXXInitListExpansionStmt(SourceLocation TemplateKWLoc,
                                               SourceLocation ForLoc,
                                               SourceLocation LParenLoc,
                                               Stmt *Init,
                                               Stmt *ExpansionVarStmt,
                                               SourceLocation ColonLoc,
                                               SourceLocation RParenLoc,
                                               Expr *TParamRef) {
  return CXXInitListExpansionStmt::Create(Context, Init,
                                          cast<DeclStmt>(ExpansionVarStmt),
                                          TemplateKWLoc, ForLoc, LParenLoc,
                                          ColonLoc, RParenLoc, TParamRef);
}

ExprResult Sema::BuildCXXExpansionSelectExpr(
    Expr *Range, Expr *TParamRef, VarDecl *ExpansionVar,
    ArrayRef <MaterializeTemporaryExpr *> LifetimeExtendTemps) {
  if (Range->hasPlaceholderType() && !Range->isTypeDependent()) {
    ExprResult R = CheckPlaceholderExpr(Range);
    if (R.isInvalid())
      return ExprError();
    Range = R.get();
  }

  if (!Range->isTypeDependent()) {
    QualType RangeTy = Range->getType().getNonReferenceType();
    if (RangeTy->isFunctionType() ||
        (RangeTy->isPointerType() &&
         RangeTy->getPointeeType()->isFunctionType())) {
      ExprResult R = Range;
      tryToRecoverWithCall(
          R, PDiag(diag::err_expansion_stmt_range_is_function) << RangeTy,
          /*ForceComplete=*/false);
      return ExprError();
    }
  }

  if (Range->containsErrors())
    return ExprError();

  // The braced list is wrapped in ExprWithCleanups when an element creates a
  // temporary with a non-trivial destructor, e.g. {std::string("a"), ...}. The
  // elements are used as the initializers of the expansion variable of each
  // instantiation, so the wrapper is of no use here.
  Expr *RangeNoCleanups = Range;
  if (auto *WithCleanups = dyn_cast<ExprWithCleanups>(RangeNoCleanups))
    RangeNoCleanups = WithCleanups->getSubExpr();
  if (auto *EILE = dyn_cast<CXXExpansionInitListExpr>(RangeNoCleanups))
    return BuildCXXExpansionInitListSelectExpr(EILE, TParamRef);

  if (Range->isTypeDependent())
    return BuildCXXIndeterminateExpansionSelectExpr(Range, TParamRef,
                                                    ExpansionVar,
                                                    LifetimeExtendTemps);

  // Ordinary range-based for (Sema::BuildCXXForRangeStmt, SemaStmt.cpp)
  // explicitly completes the range's type before doing any begin()/end()
  // member lookup on it. This code never did, and member lookup into an
  // as-yet-uninstantiated class (e.g. a std::tuple<...> reached only via a
  // reference parameter, never otherwise odr-used before this loop) hits an
  // assertion in Sema::LookupQualifiedName ("Declaration context must
  // already be complete!") in an assertions-enabled build -- and would
  // silently misbehave in a release build. See issue #181: a range whose
  // type isn't independently forced complete elsewhere in the same
  // definition triggers this unconditionally, regardless of the expansion
  // variable's declared form (auto/auto&/auto&&/const auto&).
  //
  // Scoped to record types only (the only kind LookupQualifiedName's
  // completeness assertion ever cares about): a non-class, non-array type
  // like 'void' is inherently incomplete and can never be completed, so
  // diagnosing it here as though it *could* have been completed pre-empts
  // -- with a worse, less specific message -- whatever this Range expression
  // would otherwise have produced downstream (e.g. an unresolved-overloaded-
  // function recovery expression legitimately typed 'void').
  if (Range->getType()->isRecordType() &&
      RequireCompleteType(Range->getExprLoc(), Range->getType(),
                          diag::err_for_range_incomplete_type))
    return ExprError();

  ExprResult IterableExprResult;
  if (tryMakeCXXIterableExpansionSelectExpr(*this, Range, TParamRef,
                                            ExpansionVar, LifetimeExtendTemps,
                                            IterableExprResult))
    return IterableExprResult;

  return makeCXXDestructurableExpansionSelectExpr(*this, Range, TParamRef,
                                                  ExpansionVar,
                                                  LifetimeExtendTemps);
}

ExprResult
Sema::BuildCXXIndeterminateExpansionSelectExpr(
    Expr *Range, Expr *TParamRef, VarDecl *ExpansionVar,
    ArrayRef<MaterializeTemporaryExpr *> LifetimeExtendTemps) {
  return CXXIndeterminateExpansionSelectExpr::Create(Context, Range, TParamRef,
                                                     ExpansionVar,
                                                     LifetimeExtendTemps);
}

ExprResult Sema::BuildCXXIterableExpansionSelectExpr(VarDecl *RangeVar,
                                                     VarDecl *BeginVar,
                                                     Expr *Impl) {
  if (Impl->isValueDependent())
    return CXXIterableExpansionSelectExpr::Create(Context, RangeVar, BeginVar,
                                                  Impl);

  return Impl;
}

ExprResult
Sema::BuildCXXDestructurableExpansionSelectExpr(DecompositionDecl *DD,
                                                Expr *Idx,
                                                VarDecl *ExpansionVar) {
  if (Idx->isValueDependent())
    return CXXDestructurableExpansionSelectExpr::Create(Context, DD, Idx,
                                                        ExpansionVar);

  Expr::EvalResult ER;
  if (!Idx->EvaluateAsInt(ER, Context))
    return ExprError();
  unsigned I = ER.Val.getInt().getZExtValue();
  assert(I < DD->bindings().size());

  BindingDecl *BD = DD->bindings()[I];
  SourceLocation Loc = BD->getLocation();
  MarkAnyDeclReferenced(Loc, DD, true);
  if (VarDecl *HoldingVar = BD->getHoldingVar())
    MarkAnyDeclReferenced(Loc, HoldingVar, true);

  // [stmt.expand]p5: the element is `u`, the name of the binding, if the range
  // is an lvalue, and `static_cast<decltype(u) &&>(u)` otherwise. The type of a
  // variable that is declared with decltype(auto) tells what is written.
  ExprResult Element = BuildDeclarationNameExpr(
      CXXScopeSpec(), DeclarationNameInfo(BD->getDeclName(), Loc), BD);
  if (Element.isInvalid() || DD->getType()->isLValueReferenceType())
    return Element;
  QualType T = BuildReferenceType(BD->getType(), /*SpelledAsLValue=*/false, Loc,
                                  DeclarationName());
  return BuildCXXNamedCast(
      Loc, tok::kw_static_cast, Context.getTrivialTypeSourceInfo(T, Loc),
      Element.get(), SourceRange(Loc, Loc), SourceRange(Loc, Loc));
}

ExprResult
Sema::BuildCXXExpansionInitListSelectExpr(CXXExpansionInitListExpr *Range,
                                          Expr *Idx) {
  // Use 'CXXExpansionInitListSelectExpr' as a placeholder until tree transform.
  if (Range->containsPack() || Idx->isValueDependent())
    return CXXExpansionInitListSelectExpr::Create(Context, Range, Idx);
  ArrayRef<Expr *> SubExprs = Range->getSubExprs();

  // Evaluate the index.
  Expr::EvalResult ER;

  SmallVector<PartialDiagnosticAt, 4> Notes;
  ER.Diag = &Notes;

  if (!Idx->EvaluateAsInt(ER, Context)) {
    Diag(Idx->getExprLoc(), diag::err_compute_expansion_size_index) << 1;
    for (auto D : Notes)
      Diag(D.first, D.second);

    return ExprError();
  }
  size_t I = ER.Val.getInt().getZExtValue();
  assert(I < SubExprs.size());

  return SubExprs[I];
}

StmtResult Sema::FinishCXXExpansionStmt(Stmt *Heading, Stmt *Body) {
  if (!Heading || !Body)
    return StmtError();

  // Diagnose identifier labels.
  struct DiagnoseLabels : DynamicRecursiveASTVisitor {
    Sema &SemaRef;
    DiagnoseLabels(Sema &S) : SemaRef(S) {}
    bool VisitLabelStmt(LabelStmt *S) override {
      SemaRef.Diag(S->getIdentLoc(), diag::err_expanded_identifier_label);
      return false;
    }
  } Visitor(*this);
  if (!Visitor.TraverseStmt(Body))
    return StmtError();

  CXXExpansionStmt *Expansion = cast<CXXExpansionStmt>(Heading);
  Expansion->setBody(Body);

  if (Expansion->hasDependentSize())
    return Expansion;

  // Return an empty statement if the range is empty.
  if (Expansion->getNumInstantiations() == 0)
     return Expansion;

  // Create a compound statement binding loop and body.
  Stmt *VarAndBody[] = {Expansion->getExpansionVarStmt(), Body};
  Stmt *CombinedBody = CompoundStmt::Create(Context, VarAndBody,
                                            FPOptionsOverride(),
                                            Expansion->getBeginLoc(),
                                            Expansion->getEndLoc());

  ExpansionStmtDecl *StmtDecl = cast<ExpansionStmtDecl>(CurContext);
  // Substitute only this expansion's index. An enclosing expansion may
  // still be dependent, so retain its context until its own substitution.
  // Otherwise lambdas in this body appear nondependent even when their
  // capture fields still have the expansion variable's undeduced type.
  DeclContext *DC = CurContext->getParent();

  // The body of a do-expression in a default argument, or in a default member
  // initializer, is made again where that is used, for the immediate
  // invocations in it, and the declaration of the statement is not: those of
  // the expansions are evaluated here, as those of the initializer of a
  // variable of the body are.
  std::optional<EnterExpressionEvaluationContext> Expansions;
  if (isCheckingDefaultArgumentOrInitializer())
    Expansions.emplace(*this, ExpressionEvaluationContext::PotentiallyEvaluated,
                       ReuseLambdaContextDecl);

  // Expand the body for each instantiation. The instantiations are copies of
  // the code that is written once: what is wrong with it is wrong in each of
  // them, and the reader is told once for the same message at the same place
  // (see CaseCodeDiagnosticsScope).
  CaseCodeDiagnosticsScope CopiedBody(*this, CaseCodeDiagnosticsScope::Record);
  SmallVector<Stmt *, 4> Instantiations;
  // What is wrong with a copy can be wrong with that one only (the elements
  // have other types, other values): the other copies are made to tell, after
  // one that is invalid, what is wrong with them too.
  bool AnyInvalid = false;
  for (unsigned Index = 0, N = Expansion->getNumInstantiations(); Index != N;
       ++Index) {
    CaseCodeDiagnosticsScope CopyOfBody(*this, CaseCodeDiagnosticsScope::Copy);

    ContextRAII CtxGuard(*this, DC, /*NewThis=*/false);
    ExpansionStmtSynthesisRAII ExpansionGuard(*this, !DC->isDependentContext());
    // Only number local entities for expansions that will actually be emitted:
    // not those of an expansion statement nested within (the still-dependent
    // pattern of) another expansion statement or template.
    llvm::SaveAndRestore<const DeclContext *> SynthesisCtxGuard(
        ExpansionStmtSynthesisContext,
        StmtDecl->getParent()->isDependentContext() ? nullptr : DC);

    QualType IndexType = Context.getPointerDiffType();
    TemplateArgument TArgs[] = {
        {Context, Context.MakeIntValue(Index, IndexType), IndexType}};
    MultiLevelTemplateArgumentList MTArgList(StmtDecl, TArgs, true);
    MTArgList.addOuterRetainedLevels(
            ExtractParmVarDeclDepth(Expansion->getTParamRef()));

    LocalInstantiationScope LIScope(*this, /*CombineWithOuterScope=*/true);
    InstantiatingTemplate Inst(*this, Body->getBeginLoc(), Expansion, TArgs,
                               Body->getSourceRange());
    // No instantiation context was entered: a fatal error was diagnosed
    // already (the limit of the errors), and nothing can be instantiated.
    if (Inst.isInvalid())
      return StmtError();

    StmtResult Instantiation = SubstStmt(CombinedBody, MTArgList);

    if (Instantiation.isInvalid()) {
      AnyInvalid = true;
      continue;
    }
    Instantiations.push_back(Instantiation.get());
  }
  if (AnyInvalid)
    return StmtError();

  // Allocate a more permanent buffer to hold pointers to Stmts.
  Stmt **StmtStorage = new (Context) Stmt *[Instantiations.size()];
  std::memcpy(StmtStorage, Instantiations.data(),
              Instantiations.size() * sizeof(Stmt *));

  // Attach Stmt buffer to the CXXExpansionStmt, and return.
  Expansion->setInstantiations(StmtStorage);
  return Expansion;
}

/// Whether the function \p DC has another entity than \p D that is made of the
/// same declaration, or is that declaration.
static bool hasAnotherOfDeclaration(const DeclContext *DC, const NamedDecl *D) {
  return llvm::any_of(DC->decls(), [&](const Decl *Other) {
    const auto *Named = dyn_cast<NamedDecl>(Other);
    return Named && Named != D && Named->getKind() == D->getKind() &&
           Named->getLocation() == D->getLocation() &&
           Named->getDeclName() == D->getDeclName();
  });
}

/// Whether the function \p DC has another entity than \p D for the declaration
/// of \p D, because the code that has the declaration is transformed more than
/// once for the function, or is the code of the same function as it was parsed
/// (the handler of a case condition in a function that is not a template).
static bool isDeclaredAgainInFunction(const Sema &S, const DeclContext *DC,
                                      const NamedDecl *D) {
  bool InHandler = S.CaseCodeDiags.HandlerCopies != 0 || S.isCopyingCaseCode();
  // The variables of a handler have their numbers from what they are the same
  // entity as (see numberStaticLocalOfCaseCopy).
  if (!DC->isFunctionOrMethod() || (InHandler && isa<VarDecl>(D)))
    return false;
  if (!InHandler) {
    SmallVector<unsigned, 4> Indices;
    S.getIndicesOfPackExpansions(Indices);
    if (Indices.empty())
      return false;
  }
  return hasAnotherOfDeclaration(DC, D);
}

/// The class or enumeration that was parsed and that the local one \p D is
/// instantiated from, in one step or more.
static const TagDecl *getParsedPatternOfLocalTag(const TagDecl *D) {
  const TagDecl *Pattern = D;
  while (D) {
    Pattern = D;
    if (const auto *Record = dyn_cast<CXXRecordDecl>(D))
      D = Record->getInstantiatedFromMemberClass();
    else
      D = cast<EnumDecl>(D)->getInstantiatedFromMemberEnum();
  }
  return Pattern;
}

/// Whether \p Other is one of the declarations that \p D is numbered with: the
/// variables with static storage duration, or the classes and enumerations, of
/// that name.
static bool isNumberedWith(const NamedDecl *D, const NamedDecl *Other) {
  if (Other->getDeclName() != D->getDeclName())
    return false;
  if (isa<TagDecl>(D))
    return isa<TagDecl>(Other);
  const auto *Var = dyn_cast<VarDecl>(Other);
  return Var && Var->isStaticLocal();
}

/// The greatest of the numbers that the variables with static storage duration,
/// or the classes and enumerations, that \p DC declares with the name of \p D
/// have (0 if there are none). The numbers are those of the declarations, and
/// not what the numbering of the function counted: that is known in the
/// translation unit that parsed it only.
///
/// A declaration that has no number is told to have the first one. What the
/// pattern of an expansion statement declares has none, and nor has what its
/// iterations declare in a dependent function: \p InExpansions has the places
/// of these, which an instantiation of the function numbers itself.
static unsigned
getGreatestNumber(const ASTContext &Context, const DeclContext *DC,
                  const NamedDecl *D,
                  SmallVectorImpl<SourceLocation> &InExpansions) {
  unsigned Greatest = 0;
  SmallVector<SourceLocation, 4> First;
  for (const Decl *Other : DC->decls()) {
    if (isa<ExpansionStmtDecl, CapturedDecl>(Other)) {
      Greatest = std::max(Greatest,
                          getGreatestNumber(Context, cast<DeclContext>(Other),
                                            D, InExpansions));
      continue;
    }
    const auto *Named = dyn_cast<NamedDecl>(Other);
    if (!Named || !isNumberedWith(D, Named))
      continue;
    if (unsigned Number = Context.getManglingNumber(Named); Number > 1)
      Greatest = std::max(Greatest, Number);
    else if (isa<ExpansionStmtDecl>(DC))
      InExpansions.push_back(Named->getLocation());
    else
      First.push_back(Named->getLocation());
  }
  if (!Greatest && llvm::any_of(First, [&](SourceLocation Loc) {
        return !llvm::is_contained(InExpansions, Loc);
      }))
    Greatest = 1;
  return Greatest;
}

static unsigned getGreatestNumber(const ASTContext &Context,
                                  const DeclContext *DC, const NamedDecl *D) {
  SmallVector<SourceLocation, 4> InExpansions;
  return getGreatestNumber(Context, DC, D, InExpansions);
}

/// The greatest of those numbers in the contracts of the function template
/// \p FD: what they declare is in the bodies of do-expressions, each of which
/// is in a function of its own (see ASTContext::numberLocalsOfContracts), or is
/// declared by the first declaration of a member function.
static unsigned getGreatestNumberInContracts(const ASTContext &Context,
                                             const FunctionDecl *FD,
                                             const NamedDecl *D) {
  struct Finder : DynamicRecursiveASTVisitor {
    const ASTContext &Context;
    const FunctionDecl *FD;
    const NamedDecl *D;
    unsigned Greatest = 0;
    Finder(const ASTContext &Context, const FunctionDecl *FD,
           const NamedDecl *D)
        : Context(Context), FD(FD), D(D) {}
    bool VisitNamedDecl(NamedDecl *Other) override {
      const DeclContext *DC = Other->getDeclContext();
      if (isNumberedWith(D, Other) &&
          (isDoExprBodyContext(DC) || declaresSameEntity(cast<Decl>(DC), FD)))
        Greatest = std::max(Greatest, Context.getManglingNumber(Other));
      return true;
    }
  } Search(Context, FD, D);
  if (ContractSpecifierDecl *Contracts = FD->getContracts())
    Search.TraverseDecl(Contracts);
  return Search.Greatest;
}

/// The greatest of those numbers in the functions that \p FD is instantiated
/// from, which the instantiation forwards. There can be more than one: the
/// generic lambda of a function template is instantiated from the one that the
/// instantiation of the function made.
static unsigned getGreatestNumberOfPatterns(const ASTContext &Context,
                                            const FunctionDecl *FD,
                                            const NamedDecl *D) {
  unsigned Greatest = 0;
  auto Consider = [&](const FunctionDecl *Pattern) {
    if (!Pattern || Pattern == FD)
      return;
    if (const FunctionDecl *Definition = Pattern->getDefinition())
      Pattern = Definition;
    Greatest = std::max({Greatest, getGreatestNumber(Context, Pattern, D),
                         getGreatestNumberInContracts(Context, Pattern, D)});
  };
  Consider(FD->getTemplateInstantiationPattern());
  const FunctionTemplateDecl *Template = FD->getPrimaryTemplate();
  if (!Template)
    Template = FD->getDescribedFunctionTemplate();
  for (; Template; Template = Template->getInstantiatedFromMemberTemplate())
    Consider(Template->getTemplatedDecl());
  return Greatest;
}

bool Sema::assignExpansionLocalManglingNumber(NamedDecl *D) {
  // Only declarations synthesized directly into the function containing the
  // expansion statement need this; anything nested more deeply (e.g., inside a
  // local class or lambda) is already distinguished by its enclosing entity.
  const DeclContext *DC = D->getDeclContext();
  while (auto *CD = dyn_cast<CapturedDecl>(DC))
    DC = CD->getParent();
  if (!getLangOpts().CPlusPlus ||
      Context.getTargetInfo().getCXXABI().isMicrosoft())
    return false;

  auto *VD = dyn_cast<VarDecl>(D);
  auto *TD = dyn_cast<TagDecl>(D);
  if (!(VD && VD->isStaticLocal()) && !TD)
    return false;

  // The variables that the body of a do-expression declares are numbered in the
  // body as they are made, as its classes are (the number of the body is in the
  // name, see getNumberingOfDoExprBody): the function of the body is not an
  // instantiation of the one that has the pattern's variables.
  MangleNumberingContext *Body = getNumberingOfDoExprBody(DC);
  bool InExpansionStmt =
      ExpansionStmtSynthesisContext && DC == ExpansionStmtSynthesisContext;
  if (!InExpansionStmt && !(VD && Body) &&
      !isDeclaredAgainInFunction(*this, DC, D))
    return false;

  // Another declaration of a class that is declared already is that class.
  if (TD && TD->getPreviousDecl()) {
    Context.setManglingNumber(TD,
                              Context.getManglingNumber(TD->getPreviousDecl()));
    return true;
  }

  // Every expansion of the statement shares the same pattern declaration, so
  // forwarding the pattern's mangling number would give every expansion the
  // same mangled name. Instead, number each expansion as it's synthesized
  // (which happens in source order), in the context of the enclosing function.
  auto [MCtx, ManglingContextDecl] = getCurrentMangleNumberContext(DC);
  if (Body)
    MCtx = Body;
  if (!MCtx)
    // The entity doesn't need a stable mangling (e.g., it's in a non-inline
    // function); the mangler will uniquify it.
    return true;

  // If the enclosing function is itself a template instantiation, the other
  // local entities in it have forwarded the numbers of their patterns, which
  // were allocated from the pattern function's numbering context. Start after
  // the last of those, so we can't collide with them.
  unsigned Offset = 0;
  if (auto *FD = dyn_cast<FunctionDecl>(DC))
    Offset = getGreatestNumberOfPatterns(Context, FD, D);
  // (The function of the body of a do-expression is no instantiation of the one
  // that the body was parsed in: the pattern of the class tells that one.)
  if (TD && Body && !Offset) {
    const DeclContext *Function =
        getParsedPatternOfLocalTag(TD)->getDeclContext();
    while (isa<ExpansionStmtDecl, CapturedDecl>(Function))
      Function = Function->getParent();
    if (Function != DC && isDoExprBodyContext(Function))
      Offset = getGreatestNumber(Context, Function, TD);
  }

  if (VD) {
    Context.setManglingNumber(VD, Offset + MCtx->getManglingNumber(VD, 0));
    Context.setStaticLocalNumber(VD, MCtx->getStaticLocalNumber(VD));
  } else {
    Context.setManglingNumber(TD, Offset + MCtx->getManglingNumber(TD, 0));
  }
  return true;
}

void Sema::numberStaticLocalOfCaseCopy(VarDecl *Var, VarDecl *Earlier) {
  // The Microsoft mangler numbers the variables of a function by itself.
  if (!getLangOpts().CPlusPlus ||
      Context.getTargetInfo().getCXXABI().isMicrosoft())
    return;
  const auto *Function = dyn_cast<FunctionDecl>(Var->getDeclContext());
  if (!Function)
    return;

  // The variables that hold the elements of a structured binding are declared
  // with it.
  if (auto *Bindings = dyn_cast<DecompositionDecl>(Var)) {
    SmallVector<BindingDecl *, 8> Old;
    if (Earlier)
      Old = cast<DecompositionDecl>(Earlier)->all_bindings();
    for (auto [Index, Binding] : llvm::enumerate(Bindings->all_bindings())) {
      VarDecl *Of = Index < Old.size() ? Old[Index]->getHoldingVar() : nullptr;
      if (VarDecl *Holding = Binding->getHoldingVar(); Holding && Holding != Of)
        numberStaticLocalOfCaseCopy(Holding, Of);
    }
  }

  // A number that no other variable of the function with this name has: the
  // numbers of the function's variables with the name are made in order, in
  // the numbering of the function (for a function that is an instantiation,
  // after those that its pattern's variables were given).
  auto NewNumber = [&](VarDecl *D) {
    auto [MCtx, ManglingContextDecl] = getCurrentMangleNumberContext(Function);
    if (MangleNumberingContext *Body = getNumberingOfDoExprBody(Function))
      MCtx = Body;
    unsigned Offset = getGreatestNumberOfPatterns(Context, Function, D);
    // A function whose variables need no stable number (not an inline one)
    // has the numbers tell the copies' variables apart for the code generator,
    // and the mangler gives the names its own.
    MangleNumberingContext &Numbering =
        MCtx ? *MCtx : Context.getManglingNumberContext(Function);
    // (The first number is the one of a variable that has none.)
    unsigned Number;
    do
      Number = Offset + Numbering.getManglingNumber(D, 0) + (MCtx ? 0 : 1);
    while (Number < 2);
    return Number;
  };

  if (Earlier) {
    unsigned Number = Context.getManglingNumber(Earlier);
    // The variable that was the first of its kind has the number of its
    // pattern (or of the iteration that declared it, which a function that is
    // not inline does not number), which the number that tells the same
    // variables apart has to be.
    if (Number < 2) {
      Number = NewNumber(Earlier);
      Context.setManglingNumber(Earlier, Number);
    }
    Context.setManglingNumber(Var, Number);
    Context.setStaticLocalNumber(Var, Context.getStaticLocalNumber(Earlier));
    return;
  }
  // The first of the variables of its kind keeps the number of its
  // declaration, unless that is not enough to tell it from the others with the
  // name and place: the copies declared other variables, or the declaration
  // that it is a copy of is a variable of the same function (the code as it
  // was parsed), which has the number that the copy was given.
  if (hasAnotherOfDeclaration(Function, Var))
    Context.setManglingNumber(Var, NewNumber(Var));
}

ExprResult Sema::ActOnCXXExpansionInitList(SourceLocation LBraceLoc,
                                           MultiExprArg SubExprs,
                                           SourceLocation RBraceLoc) {
  return BuildCXXExpansionInitList(LBraceLoc, SubExprs, RBraceLoc);
}

ExprResult Sema::BuildCXXExpansionInitList(SourceLocation LBraceLoc,
                                           MultiExprArg SubExprs,
                                           SourceLocation RBraceLoc) {
  // The elements are substituted eagerly when the enclosing expansion
  // statement is finished, so a parameter pack that is named without being
  // expanded must be diagnosed here rather than reach the instantiator.
  for (Expr *E : SubExprs)
    if (DiagnoseUnexpandedParameterPack(E, UPPC_Expression))
      return ExprError();

  Expr **SubExprList = new (Context) Expr *[SubExprs.size()];
  std::memcpy(SubExprList, SubExprs.data(), SubExprs.size() * sizeof(Expr *));

  return CXXExpansionInitListExpr::Create(Context, SubExprList,
                                          SubExprs.size(), LBraceLoc,
                                          RBraceLoc);
}

Decl *Sema::ActOnExpansionStmtDeclaration(Scope *S, unsigned TParamDepth,
                                          SourceLocation TemplateKWLoc) {
  // Compute how many layers of template parameters wrap this statement.
  unsigned TemplateDepth = TParamDepth;

  // Create a template parameter '__N'.
  IdentifierInfo *ParmName = &Context.Idents.get("__N");
  // (A prvalue of type std::ptrdiff_t, see [stmt.expand]p5.)
  QualType ParmTy = Context.getPointerDiffType();
  TypeSourceInfo *ParmTI = Context.getTrivialTypeSourceInfo(ParmTy,
                                                            TemplateKWLoc);

  NonTypeTemplateParmDecl *TParam =
        NonTypeTemplateParmDecl::Create(Context,
                                        Context.getTranslationUnitDecl(),
                                        TemplateKWLoc, TemplateKWLoc,
                                        TemplateDepth, /*Position=*/0, ParmName,
                                        ParmTy, false, ParmTI);

  return BuildExpansionStmtDeclaration(TemplateKWLoc, TParam);
}

Decl *Sema::BuildExpansionStmtDeclaration(SourceLocation TemplateKWLoc,
                                          NonTypeTemplateParmDecl *NTTP) {
  // Set here rather than where NTTP is first created (ActOnExpansionStmt
  // Declaration above): this is the chokepoint shared with template
  // instantiation -- TemplateDeclInstantiator::VisitExpansionStmtDecl
  // (SemaTemplateInstantiateDecl.cpp) builds a fresh NTTP via
  // VisitNonTypeTemplateParmDecl, which does not copy implicit-ness, and
  // then calls this function. Same clang-tidy false-positive as __range
  // above (docs/CONTRACTS_HARDENING.md M5).
  NTTP->setImplicit();

  TemplateParameterList *TParamList =
        TemplateParameterList::Create(Context, TemplateKWLoc, TemplateKWLoc,
                                      {NTTP}, TemplateKWLoc, nullptr);

  Decl *Result = ExpansionStmtDecl::Create(Context, CurContext, TemplateKWLoc,
                                           nullptr, TParamList);

  CurContext->addDecl(Result);
  return Result;
}
