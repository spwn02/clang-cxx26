//===- ComputeDependence.cpp ----------------------------------------------===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ComputeDependence.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DeclarationName.h"
#include "clang/AST/DependenceFlags.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/ExprObjC.h"
#include "clang/AST/ExprOpenMP.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Basic/ExceptionSpecificationType.h"
#include "clang/Lex/Token.h"
#include "llvm/ADT/ArrayRef.h"

using namespace clang;

ExprDependence clang::computeDependence(FullExpr *E) {
  if (Expr *Sub = E->getSubExpr())
    return Sub->getDependence();
  return ExprDependence::None;
}

ExprDependence clang::computeDependence(OpaqueValueExpr *E) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  if (auto *S = E->getSourceExpr())
    D |= S->getDependence();
  assert(!(D & ExprDependence::UnexpandedPack));
  return D;
}

ExprDependence clang::computeDependence(ParenExpr *E) {
  return E->getSubExpr()->getDependence();
}

ExprDependence clang::computeDependence(UnaryOperator *E,
                                        const ASTContext &Ctx) {
  ExprDependence Dep =
      // FIXME: Do we need to look at the type?
      toExprDependenceForImpliedType(E->getType()->getDependence()) |
      E->getSubExpr()->getDependence();

  // C++ [temp.dep.constexpr]p5:
  //   An expression of the form & qualified-id where the qualified-id names a
  //   dependent member of the current instantiation is value-dependent. An
  //   expression of the form & cast-expression is also value-dependent if
  //   evaluating cast-expression as a core constant expression succeeds and
  //   the result of the evaluation refers to a templated entity that is an
  //   object with static or thread storage duration or a member function.
  //
  // What this amounts to is: constant-evaluate the operand and check whether it
  // refers to a templated entity other than a variable with local storage.
  if (Ctx.getLangOpts().CPlusPlus && E->getOpcode() == UO_AddrOf &&
      !(Dep & ExprDependence::Value)) {
    Expr::EvalResult Result;
    SmallVector<PartialDiagnosticAt, 8> Diag;
    Result.Diag = &Diag;
    // FIXME: This doesn't enforce the C++98 constant expression rules.
    if (E->getSubExpr()->EvaluateAsConstantExpr(Result, Ctx) && Diag.empty() &&
        Result.Val.isLValue()) {
      auto *VD = Result.Val.getLValueBase().dyn_cast<const ValueDecl *>();
      if (VD && VD->isTemplated()) {
        auto *VarD = dyn_cast<VarDecl>(VD);
        if (!VarD || !VarD->hasLocalStorage())
          Dep |= ExprDependence::Value;
      }
    }
  }

  return Dep;
}

/// Whether the layout of \p T is not known: it is a class of a function that is
/// not a template, with a member (or a base) whose type depends on a name that
/// the pattern of a case condition declares with a placeholder, which is not
/// given a type until the code is expanded for a candidate.
static bool layoutDependsOnMemberTypes(QualType T, unsigned Depth = 0) {
  while (const ArrayType *Array = T->getAsArrayTypeUnsafe())
    T = Array->getElementType();
  // An enumeration of such a function whose underlying type is one of those.
  if (const auto *ED = T->getAsEnumDecl())
    return ED->isFixed() && !ED->isDependentContext() &&
           ED->getIntegerType()->isDependentType();
  const CXXRecordDecl *RD = T->getAsCXXRecordDecl();
  if (!RD || !RD->isLocalClass() || !RD->isCompleteDefinition() ||
      RD->isDependentContext() || Depth > 8)
    return false;
  auto IsUnknown = [&](QualType Member) {
    return Member->isDependentType() ||
           layoutDependsOnMemberTypes(Member, Depth + 1);
  };
  for (const CXXBaseSpecifier &Base : RD->bases())
    if (IsUnknown(Base.getType()))
      return true;
  for (const FieldDecl *Field : RD->fields())
    if (IsUnknown(Field->getType()))
      return true;
  return false;
}

ExprDependence clang::computeDependence(UnaryExprOrTypeTraitExpr *E) {
  // Never type-dependent (C++ [temp.dep.expr]p3).
  // Value-dependent if the argument is type-dependent.
  if (E->isArgumentType()) {
    ExprDependence Deps = turnTypeToValueDependence(
        toExprDependenceAsWritten(E->getArgumentType()->getDependence()));
    // So is the size of a class whose layout is not known.
    if (layoutDependsOnMemberTypes(E->getArgumentType()))
      Deps |= ExprDependence::ValueInstantiation;
    return Deps;
  }

  auto ArgDeps = E->getArgumentExpr()->getDependence();
  auto Deps = ArgDeps & ~ExprDependence::TypeValue;
  // Value-dependent if the argument is type-dependent.
  if (ArgDeps & ExprDependence::Type)
    Deps |= ExprDependence::Value;
  else if (layoutDependsOnMemberTypes(E->getArgumentExpr()->getType()))
    Deps |= ExprDependence::ValueInstantiation;
  // Check to see if we are in the situation where alignof(decl) should be
  // dependent because decl's alignment is dependent.
  auto ExprKind = E->getKind();
  if (ExprKind != UETT_AlignOf && ExprKind != UETT_PreferredAlignOf)
    return Deps;
  if ((Deps & ExprDependence::Value) && (Deps & ExprDependence::Instantiation))
    return Deps;

  auto *NoParens = E->getArgumentExpr()->IgnoreParens();
  const ValueDecl *D = nullptr;
  if (const auto *DRE = dyn_cast<DeclRefExpr>(NoParens))
    D = DRE->getDecl();
  else if (const auto *ME = dyn_cast<MemberExpr>(NoParens))
    D = ME->getMemberDecl();
  if (!D)
    return Deps;
  for (const auto *I : D->specific_attrs<AlignedAttr>()) {
    if (I->isAlignmentErrorDependent())
      Deps |= ExprDependence::Error;
    if (I->isAlignmentDependent())
      Deps |= ExprDependence::ValueInstantiation;
  }
  return Deps;
}

ExprDependence clang::computeDependence(ArraySubscriptExpr *E) {
  return E->getLHS()->getDependence() | E->getRHS()->getDependence();
}

ExprDependence clang::computeDependence(MatrixSingleSubscriptExpr *E) {
  return E->getBase()->getDependence() | E->getRowIdx()->getDependence();
}

ExprDependence clang::computeDependence(MatrixSubscriptExpr *E) {
  return E->getBase()->getDependence() | E->getRowIdx()->getDependence() |
         (E->getColumnIdx() ? E->getColumnIdx()->getDependence()
                            : ExprDependence::None);
}

ExprDependence clang::computeDependence(CompoundLiteralExpr *E) {
  return toExprDependenceAsWritten(
             E->getTypeSourceInfo()->getType()->getDependence()) |
         toExprDependenceForImpliedType(E->getType()->getDependence()) |
         turnTypeToValueDependence(E->getInitializer()->getDependence());
}

ExprDependence clang::computeDependence(ImplicitCastExpr *E) {
  // We model implicit conversions as combining the dependence of their
  // subexpression, apart from its type, with the semantic portion of the
  // target type.
  ExprDependence D =
      toExprDependenceForImpliedType(E->getType()->getDependence());
  if (auto *S = E->getSubExpr())
    D |= S->getDependence() & ~ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(ExplicitCastExpr *E) {
  // Cast expressions are type-dependent if the type is
  // dependent (C++ [temp.dep.expr]p3).
  // Cast expressions are value-dependent if the type is
  // dependent or if the subexpression is value-dependent.
  //
  // Note that we also need to consider the dependence of the actual type here,
  // because when the type as written is a deduced type, that type is not
  // dependent, but it may be deduced as a dependent type.
  ExprDependence D =
      toExprDependenceAsWritten(
          cast<ExplicitCastExpr>(E)->getTypeAsWritten()->getDependence()) |
      toExprDependenceForImpliedType(E->getType()->getDependence());
  if (auto *S = E->getSubExpr())
    D |= S->getDependence() & ~ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(BinaryOperator *E) {
  return E->getLHS()->getDependence() | E->getRHS()->getDependence();
}

ExprDependence clang::computeDependence(ConditionalOperator *E) {
  // The type of the conditional operator depends on the type of the conditional
  // to support the GCC vector conditional extension. Additionally,
  // [temp.dep.expr] does specify that this should be dependent on ALL sub
  // expressions.
  return E->getCond()->getDependence() | E->getLHS()->getDependence() |
         E->getRHS()->getDependence();
}

ExprDependence clang::computeDependence(BinaryConditionalOperator *E) {
  return E->getCommon()->getDependence() | E->getFalseExpr()->getDependence();
}

static bool isDependentDeclInBody(const Decl *D);

/// Whether a statement in the body of a statement-expression or of a
/// do-expression depends on something that is not known. Outside of a template
/// that is so for the handler of an or-pattern, which is instantiated for the
/// alternative that is selected: what the pattern declares is not known in the
/// handler as it is written.
static bool isDependentStmtInBody(const Stmt *S) {
  if (!S)
    return false;
  // (The dependence of an expression tells about what is in it. One with an
  // error is never instantiated.)
  if (const auto *E = dyn_cast<Expr>(S))
    return E->isInstantiationDependent() && !E->containsErrors();
  if (const auto *DS = dyn_cast<DeclStmt>(S))
    return llvm::any_of(DS->decls(), isDependentDeclInBody);
  // (The body as it is written depends on the variable of the expansion.)
  if (const auto *Expansion = dyn_cast<CXXExpansionStmt>(S)) {
    if (Expansion->hasDependentSize())
      return true;
    return isDependentStmtInBody(Expansion->getInit()) ||
           llvm::any_of(
               llvm::seq(Expansion->getNumInstantiations()), [&](unsigned I) {
                 return isDependentStmtInBody(Expansion->getInstantiation(I));
               });
  }
  return llvm::any_of(S->children(), isDependentStmtInBody);
}

static bool isDependentDeclInBody(const Decl *D) {
  if (D->isInvalidDecl())
    return false;
  // (An expansion statement is in a declaration, which counts as a template.)
  if (const auto *ESD = dyn_cast<ExpansionStmtDecl>(D))
    return isDependentStmtInBody(ESD->getStmt());
  // (What a template declares is not looked at, it has its own instantiations.
  // A local class of an expansion is in a dependent context, but is no
  // template.)
  if (D->isTemplateDecl() || D->getDescribedTemplateParams())
    return false;
  if (const auto *VD = dyn_cast<VarDecl>(D))
    return VD->getType()->isInstantiationDependentType() ||
           isDependentStmtInBody(VD->getInit());
  if (const auto *TD = dyn_cast<TypedefNameDecl>(D))
    return TD->getUnderlyingType()->isInstantiationDependentType();
  if (const auto *FD = dyn_cast<FieldDecl>(D))
    return FD->getType()->isInstantiationDependentType() ||
           isDependentStmtInBody(FD->getBitWidth()) ||
           (FD->hasInClassInitializer() &&
            isDependentStmtInBody(FD->getInClassInitializer()));
  if (const auto *ECD = dyn_cast<EnumConstantDecl>(D))
    return isDependentStmtInBody(ECD->getInitExpr());
  if (const auto *FD = dyn_cast<FunctionDecl>(D))
    return FD->getType()->isInstantiationDependentType() ||
           (FD->doesThisDeclarationHaveABody() &&
            isDependentStmtInBody(FD->getBody()));
  if (const auto *TD = dyn_cast<TagDecl>(D))
    return TD->isThisDeclarationADefinition() &&
           llvm::any_of(TD->decls(), isDependentDeclInBody);
  return false;
}

ExprDependence clang::computeDependence(StmtExpr *E, unsigned TemplateDepth) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  // Propagate dependence of the result.
  if (const auto *CompoundExprResult =
          dyn_cast_or_null<ValueStmt>(E->getSubStmt()->body_back()))
    if (const Expr *ResultExpr = CompoundExprResult->getExprStmt())
      D |= ResultExpr->getDependence();
  // Note: we treat a statement-expression in a dependent context as always
  // being value- and instantiation-dependent. This matches the behavior of
  // lambda-expressions and GCC.
  if (TemplateDepth || isDependentStmtInBody(E->getSubStmt()))
    D |= ExprDependence::ValueInstantiation;
  // A param pack cannot be expanded over stmtexpr boundaries.
  return D & ~ExprDependence::UnexpandedPack;
}

ExprDependence clang::computeDependence(DoExpr *E, unsigned TemplateDepth,
                                        bool ContainsUnexpandedParameterPack) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  // Like a statement-expression, treat a do-expression in a dependent context
  // as always value- and instantiation-dependent: the body may contain
  // do_return statements whose operand depends on enclosing template params.
  if (TemplateDepth || isDependentStmtInBody(E->getBody()))
    D |= ExprDependence::ValueInstantiation;
  // Unlike a statement-expression, a pack *can* be expanded over a
  // do-expression boundary: P2806 gives a do-expression the semantics of an
  // immediately-invoked lambda, and a lambda propagates the bit out to the
  // enclosing expansion in exactly this way. The body is duplicated once per
  // element, which is what a lambda body does too.
  D &= ~ExprDependence::UnexpandedPack;
  if (ContainsUnexpandedParameterPack)
    D |= ExprDependence::UnexpandedPack;
  return D;
}

ExprDependence clang::computeDependence(ConvertVectorExpr *E) {
  auto D = toExprDependenceAsWritten(
               E->getTypeSourceInfo()->getType()->getDependence()) |
           E->getSrcExpr()->getDependence();
  if (!E->getType()->isDependentType())
    D &= ~ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(ChooseExpr *E) {
  if (E->isConditionDependent())
    return ExprDependence::TypeValueInstantiation |
           E->getCond()->getDependence() | E->getLHS()->getDependence() |
           E->getRHS()->getDependence();

  auto Cond = E->getCond()->getDependence();
  auto Active = E->getLHS()->getDependence();
  auto Inactive = E->getRHS()->getDependence();
  if (!E->isConditionTrue())
    std::swap(Active, Inactive);
  // Take type- and value- dependency from the active branch. Propagate all
  // other flags from all branches.
  return (Active & ExprDependence::TypeValue) |
         ((Cond | Active | Inactive) & ~ExprDependence::TypeValue);
}

ExprDependence clang::computeDependence(ParenListExpr *P) {
  auto D = ExprDependence::None;
  for (auto *E : P->exprs())
    D |= E->getDependence();
  return D;
}

ExprDependence clang::computeDependence(VAArgExpr *E) {
  auto D = toExprDependenceAsWritten(
               E->getWrittenTypeInfo()->getType()->getDependence()) |
           (E->getSubExpr()->getDependence() & ~ExprDependence::Type);
  return D;
}

ExprDependence clang::computeDependence(NoInitExpr *E) {
  return toExprDependenceForImpliedType(E->getType()->getDependence()) &
         (ExprDependence::Instantiation | ExprDependence::Error);
}

ExprDependence clang::computeDependence(ArrayInitLoopExpr *E) {
  auto D = E->getCommonExpr()->getDependence() |
           E->getSubExpr()->getDependence() | ExprDependence::Instantiation;
  if (!E->getType()->isInstantiationDependentType())
    D &= ~ExprDependence::Instantiation;
  return turnTypeToValueDependence(D);
}

ExprDependence clang::computeDependence(ImplicitValueInitExpr *E) {
  return toExprDependenceForImpliedType(E->getType()->getDependence()) &
         ExprDependence::Instantiation;
}

ExprDependence clang::computeDependence(ExtVectorElementExpr *E) {
  return E->getBase()->getDependence();
}

ExprDependence clang::computeDependence(BlockExpr *E,
                                        bool ContainsUnexpandedParameterPack) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  if (E->getBlockDecl()->isDependentContext())
    D |= ExprDependence::Instantiation;
  if (ContainsUnexpandedParameterPack)
    D |= ExprDependence::UnexpandedPack;
  return D;
}

ExprDependence clang::computeDependence(AsTypeExpr *E) {
  // FIXME: AsTypeExpr doesn't store the type as written. Assume the expression
  // type has identical sugar for now, so is a type-as-written.
  auto D = toExprDependenceAsWritten(E->getType()->getDependence()) |
           E->getSrcExpr()->getDependence();
  if (!E->getType()->isDependentType())
    D &= ~ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(CXXRewrittenBinaryOperator *E) {
  return E->getSemanticForm()->getDependence();
}

ExprDependence clang::computeDependence(CXXStdInitializerListExpr *E) {
  auto D = turnTypeToValueDependence(E->getSubExpr()->getDependence());
  D |= toExprDependenceForImpliedType(E->getType()->getDependence());
  return D;
}

ExprDependence clang::computeDependence(CXXTypeidExpr *E) {
  auto D = ExprDependence::None;
  if (E->isTypeOperand())
    D = toExprDependenceAsWritten(
        E->getTypeOperandSourceInfo()->getType()->getDependence());
  else
    D = turnTypeToValueDependence(E->getExprOperand()->getDependence());
  // typeid is never type-dependent (C++ [temp.dep.expr]p4)
  return D & ~ExprDependence::Type;
}

ExprDependence clang::computeDependence(MSPropertyRefExpr *E) {
  return E->getBaseExpr()->getDependence() & ~ExprDependence::Type;
}

ExprDependence clang::computeDependence(MSPropertySubscriptExpr *E) {
  return E->getIdx()->getDependence();
}

ExprDependence clang::computeDependence(CXXUuidofExpr *E) {
  if (E->isTypeOperand())
    return turnTypeToValueDependence(toExprDependenceAsWritten(
        E->getTypeOperandSourceInfo()->getType()->getDependence()));

  return turnTypeToValueDependence(E->getExprOperand()->getDependence());
}

ExprDependence clang::computeDependence(CXXThisExpr *E) {
  // 'this' is type-dependent if the class type of the enclosing
  // member function is dependent (C++ [temp.dep.expr]p2)
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());

  // If a lambda with an explicit object parameter captures '*this', then
  // 'this' now refers to the captured copy of lambda, and if the lambda
  // is type-dependent, so is the object and thus 'this'.
  //
  // Note: The standard does not mention this case explicitly, but we need
  // to do this so we can mark NSDM accesses as dependent.
  if (E->isCapturedByCopyInLambdaWithExplicitObjectParameter())
    D |= ExprDependence::Type;

  assert(!(D & ExprDependence::UnexpandedPack));
  return D;
}

ExprDependence clang::computeDependence(CXXThrowExpr *E) {
  auto *Op = E->getSubExpr();
  if (!Op)
    return ExprDependence::None;
  return Op->getDependence() & ~ExprDependence::TypeValue;
}

ExprDependence clang::computeDependence(CXXBindTemporaryExpr *E) {
  return E->getSubExpr()->getDependence();
}

ExprDependence clang::computeDependence(CXXScalarValueInitExpr *E) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  if (auto *TSI = E->getTypeSourceInfo())
    D |= toExprDependenceAsWritten(TSI->getType()->getDependence());
  return D;
}

ExprDependence clang::computeDependence(CXXDeleteExpr *E) {
  return turnTypeToValueDependence(E->getArgument()->getDependence());
}

ExprDependence clang::computeDependence(ArrayTypeTraitExpr *E) {
  auto D = toExprDependenceAsWritten(E->getQueriedType()->getDependence());
  if (auto *Dim = E->getDimensionExpression())
    D |= Dim->getDependence();
  return turnTypeToValueDependence(D);
}

ExprDependence clang::computeDependence(ExpressionTraitExpr *E) {
  // Never type-dependent.
  auto D = E->getQueriedExpression()->getDependence() & ~ExprDependence::Type;
  // Value-dependent if the argument is type-dependent.
  if (E->getQueriedExpression()->isTypeDependent())
    D |= ExprDependence::Value;
  return D;
}

ExprDependence clang::computeDependence(CXXNoexceptExpr *E, CanThrowResult CT) {
  auto D = E->getOperand()->getDependence() & ~ExprDependence::TypeValue;
  if (CT == CT_Dependent)
    D |= ExprDependence::ValueInstantiation;
  return D;
}

ExprDependence clang::computeDependence(PackExpansionExpr *E) {
  return (E->getPattern()->getDependence() & ~ExprDependence::UnexpandedPack) |
         ExprDependence::TypeValueInstantiation;
}

ExprDependence clang::computeDependence(PackIndexingExpr *E) {

  ExprDependence PatternDep = E->getPackIdExpression()->getDependence() &
                              ~ExprDependence::UnexpandedPack;

  ExprDependence D = E->getIndexExpr()->getDependence();
  if (D & ExprDependence::TypeValueInstantiation)
    D |= E->getIndexExpr()->getDependence() | PatternDep |
         ExprDependence::Instantiation;

  ArrayRef<Expr *> Exprs = E->getExpressions();
  if (Exprs.empty() || !E->isFullySubstituted())
    D |= PatternDep | ExprDependence::Instantiation;
  else if (!E->getIndexExpr()->isInstantiationDependent()) {
    UnsignedOrNone Index = E->getSelectedIndex();
    assert(Index && *Index < Exprs.size() && "pack index out of bound");
    D |= Exprs[*Index]->getDependence();
  }
  return D;
}

ExprDependence clang::computeDependence(SubstNonTypeTemplateParmExpr *E) {
  return E->getReplacement()->getDependence();
}

ExprDependence clang::computeDependence(CoroutineSuspendExpr *E) {
  if (auto *Resume = E->getResumeExpr())
    return (Resume->getDependence() &
            (ExprDependence::TypeValue | ExprDependence::Error)) |
           (E->getCommonExpr()->getDependence() & ~ExprDependence::TypeValue);
  return E->getCommonExpr()->getDependence() |
         ExprDependence::TypeValueInstantiation;
}

ExprDependence clang::computeDependence(DependentCoawaitExpr *E) {
  return E->getOperand()->getDependence() |
         ExprDependence::TypeValueInstantiation;
}

ExprDependence clang::computeDependence(ObjCBoxedExpr *E) {
  return E->getSubExpr()->getDependence();
}

ExprDependence clang::computeDependence(ObjCEncodeExpr *E) {
  return toExprDependenceAsWritten(E->getEncodedType()->getDependence());
}

ExprDependence clang::computeDependence(ObjCIvarRefExpr *E) {
  return turnTypeToValueDependence(E->getBase()->getDependence());
}

ExprDependence clang::computeDependence(ObjCPropertyRefExpr *E) {
  if (E->isObjectReceiver())
    return E->getBase()->getDependence() & ~ExprDependence::Type;
  if (E->isSuperReceiver())
    return toExprDependenceForImpliedType(
               E->getSuperReceiverType()->getDependence()) &
           ~ExprDependence::TypeValue;
  assert(E->isClassReceiver());
  return ExprDependence::None;
}

ExprDependence clang::computeDependence(ObjCSubscriptRefExpr *E) {
  return E->getBaseExpr()->getDependence() | E->getKeyExpr()->getDependence();
}

ExprDependence clang::computeDependence(ObjCIsaExpr *E) {
  return E->getBase()->getDependence() & ~ExprDependence::Type &
         ~ExprDependence::UnexpandedPack;
}

ExprDependence clang::computeDependence(ObjCIndirectCopyRestoreExpr *E) {
  return E->getSubExpr()->getDependence();
}

ExprDependence clang::computeDependence(ArraySectionExpr *E) {
  auto D = E->getBase()->getDependence();
  if (auto *LB = E->getLowerBound())
    D |= LB->getDependence();
  if (auto *Len = E->getLength())
    D |= Len->getDependence();

  if (E->isOMPArraySection()) {
    if (auto *Stride = E->getStride())
      D |= Stride->getDependence();
  }
  return D;
}

ExprDependence clang::computeDependence(OMPArrayShapingExpr *E) {
  auto D = E->getBase()->getDependence();
  for (Expr *Dim: E->getDimensions())
    if (Dim)
      D |= turnValueToTypeDependence(Dim->getDependence());
  return D;
}

ExprDependence clang::computeDependence(OMPIteratorExpr *E) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  for (unsigned I = 0, End = E->numOfIterators(); I < End; ++I) {
    if (auto *DD = cast_or_null<DeclaratorDecl>(E->getIteratorDecl(I))) {
      // If the type is omitted, it's 'int', and is not dependent in any way.
      if (auto *TSI = DD->getTypeSourceInfo()) {
        D |= toExprDependenceAsWritten(TSI->getType()->getDependence());
      }
    }
    OMPIteratorExpr::IteratorRange IR = E->getIteratorRange(I);
    if (Expr *BE = IR.Begin)
      D |= BE->getDependence();
    if (Expr *EE = IR.End)
      D |= EE->getDependence();
    if (Expr *SE = IR.Step)
      D |= SE->getDependence();
  }
  return D;
}

static ExprDependence computeDeclDependence(ValueDecl *D,
                                            const ASTContext &Ctx) {
  auto Deps = ExprDependence::None;

  if (D->isParameterPack())
    Deps |= ExprDependence::UnexpandedPack;

  //    - a conversion-function-id that specifies a dependent type
  if (D->getDeclName().getNameKind() ==
      DeclarationName::CXXConversionFunctionName) {
    QualType T = D->getDeclName().getCXXNameType();
    if (T->isDependentType())
      return Deps | ExprDependence::TypeValueInstantiation;

    if (T->isInstantiationDependentType())
      Deps |= ExprDependence::Instantiation;
  }

  //   - a template-id that is dependent,
  //   - a nested-name-specifier or a qualified-id that names a member of an
  //     unknown specialization
  //   [These are not modeled as DeclRefExprs.]

  //   or if it names a dependent member of the current instantiation that is a
  //   static data member of type "array of unknown bound of T" for some T
  //   [handled below].

  // C++ [temp.dep.constexpr]p2:
  //  An id-expression is value-dependent if:

  //    - it is type-dependent [handled above]

  //    - it is the name of a non-type template parameter,
  if (isa<NonTypeTemplateParmDecl>(D))
    return Deps | ExprDependence::ValueInstantiation;

  //   - it names an enumerator of an enumeration of a function that is not a
  //     template, whose underlying type is not known until the code is expanded
  //     for a candidate (it names what the pattern of a case condition
  //     declares with a placeholder): the type that the enumerator has when it
  //     is used (an operand of an arithmetic operator) is not known.
  if (const auto *ECD = dyn_cast<EnumConstantDecl>(D))
    if (const auto *ED = dyn_cast<EnumDecl>(ECD->getDeclContext());
        ED && ED->isFixed() && !ED->isDependentContext() &&
        ED->getIntegerType()->isDependentType())
      return Deps | ExprDependence::TypeValueInstantiation;

  //   - it names a potentially-constant variable that a pattern declares, which
  //     has no initializer: the one that it gets when the match is instantiated
  //     is not known (`match (3, 2) { case [const int m, 2] => S<m>(); }`, the
  //     subject is an object of a dependent type in a template). (A name of an
  //     or-pattern that is a reference has none for good.)
  if (const auto *VD = dyn_cast<VarDecl>(D);
      VD && VD->isPatternVariable() && !VD->hasInit() &&
      !VD->getType()->isReferenceType() &&
      VD->mightBeUsableInConstantExpressions(Ctx))
    return Deps | ExprDependence::ValueInstantiation;

  //   - it names a potentially-constant variable that is initialized with an
  //     expression that is value-dependent
  if (const auto *Var = dyn_cast<VarDecl>(D)) {
    if (const Expr *Init = Var->getAnyInitializer()) {
      if (Init->containsErrors())
        Deps |= ExprDependence::Error;

      if (Var->mightBeUsableInConstantExpressions(Ctx) &&
          Init->isValueDependent())
        Deps |= ExprDependence::ValueInstantiation;
    }

    // - it names a static data member that is a dependent member of the
    //   current instantiation and is not initialized in a member-declarator,
    if (Var->isStaticDataMember() &&
        Var->getDeclContext()->isDependentContext() &&
        !Var->getFirstDecl()->hasInit()) {
      const VarDecl *First = Var->getFirstDecl();
      TypeSourceInfo *TInfo = First->getTypeSourceInfo();
      if (TInfo->getType()->isIncompleteArrayType()) {
        Deps |= ExprDependence::TypeValueInstantiation;
      } else if (!First->hasInit()) {
        Deps |= ExprDependence::ValueInstantiation;
      }
    }

    return Deps;
  }

  //   - it names a structured binding that refers to something
  //     value-dependent: an element of a potentially-constant variable that is
  //     initialized with an expression that is value-dependent.
  if (const auto *BD = dyn_cast<BindingDecl>(D)) {
    if (const Expr *Binding = BD->getBinding();
        Binding && Binding->isValueDependent())
      Deps |= ExprDependence::ValueInstantiation;
    return Deps;
  }

  //   - it names a static member function that is a dependent member of the
  //     current instantiation
  //
  // FIXME: It's unclear that the restriction to static members here has any
  // effect: any use of a non-static member function name requires either
  // forming a pointer-to-member or providing an object parameter, either of
  // which makes the overall expression value-dependent.
  if (auto *MD = dyn_cast<CXXMethodDecl>(D)) {
    if (MD->isStatic() && D->getDeclContext()->isDependentContext())
      Deps |= ExprDependence::ValueInstantiation;
  }

  return Deps;
}

/// Compute the type-, value-, and instantiation-dependence of a
/// declaration reference
/// based on the declaration being referenced.
ExprDependence clang::computeDependence(DeclRefExpr *E, const ASTContext &Ctx) {
  auto Deps = ExprDependence::None;

  if (auto NNS = E->getQualifier())
    Deps |= toExprDependence(NNS.getDependence() &
                             ~NestedNameSpecifierDependence::Dependent);

  if (auto *FirstArg = E->getTemplateArgs()) {
    unsigned NumArgs = E->getNumTemplateArgs();
    for (auto *Arg = FirstArg, *End = FirstArg + NumArgs; Arg < End; ++Arg)
      Deps |= toExprDependence(Arg->getArgument().getDependence());
  }

  auto Type = E->getType();

  Deps |= toExprDependenceForImpliedType(Type->getDependence()) &
          ExprDependence::Error;

  // C++ [temp.dep.expr]p3:
  //   An id-expression is type-dependent if it contains:

  //    - an identifier associated by name lookup with one or more declarations
  //      declared with a dependent type
  //    - an identifier associated by name lookup with an entity captured by
  //    copy ([expr.prim.lambda.capture])
  //      in a lambda-expression that has an explicit object parameter whose
  //      type is dependent ([dcl.fct]),
  //
  // [The "or more" case is not modeled as a DeclRefExpr. There are a bunch
  // more bullets here that we handle by treating the declaration as having a
  // dependent type if they involve a placeholder type that can't be deduced.]
  if (Type->isDependentType())
    Deps |= ExprDependence::TypeValueInstantiation;
  else if (Type->isInstantiationDependentType())
    Deps |= ExprDependence::Instantiation;

  //    - an identifier associated by name lookup with an entity captured by
  //    copy ([expr.prim.lambda.capture])
  if (E->isCapturedByCopyInLambdaWithExplicitObjectParameter())
    Deps |= ExprDependence::Type;

  Deps |= computeDeclDependence(E->getDecl(), Ctx);

  return Deps;
}

ExprDependence clang::computeDependence(RecoveryExpr *E) {
  // RecoveryExpr is
  //   - always value-dependent, and therefore instantiation dependent
  //   - contains errors (ExprDependence::Error), by definition
  //   - type-dependent if we don't know the type (fallback to an opaque
  //     dependent type), or the type is known and dependent, or it has
  //     type-dependent subexpressions.
  auto D = toExprDependenceAsWritten(E->getType()->getDependence()) |
           ExprDependence::ErrorDependent;
  // FIXME: remove the type-dependent bit from subexpressions, if the
  // RecoveryExpr has a non-dependent type.
  for (auto *S : E->subExpressions())
    D |= S->getDependence();
  return D;
}

ExprDependence clang::computeDependence(SYCLUniqueStableNameExpr *E) {
  return toExprDependenceAsWritten(
      E->getTypeSourceInfo()->getType()->getDependence());
}

ExprDependence clang::computeDependence(PredefinedExpr *E) {
  return toExprDependenceForImpliedType(E->getType()->getDependence());
}

ExprDependence clang::computeDependence(CallExpr *E, ArrayRef<Expr *> PreArgs) {
  auto D = E->getCallee()->getDependence();
  if (E->getType()->isDependentType())
    D |= ExprDependence::Type;
  for (auto *A : ArrayRef(E->getArgs(), E->getNumArgs())) {
    if (A)
      D |= A->getDependence();
  }
  for (auto *A : PreArgs)
    D |= A->getDependence();
  return D;
}

ExprDependence clang::computeDependence(OffsetOfExpr *E) {
  auto D = turnTypeToValueDependence(toExprDependenceAsWritten(
      E->getTypeSourceInfo()->getType()->getDependence()));
  for (unsigned I = 0, N = E->getNumExpressions(); I < N; ++I)
    D |= turnTypeToValueDependence(E->getIndexExpr(I)->getDependence());
  return D;
}

static inline ExprDependence getDependenceInExpr(DeclarationNameInfo Name) {
  auto D = ExprDependence::None;
  if (Name.isInstantiationDependent())
    D |= ExprDependence::Instantiation;
  if (Name.containsUnexpandedParameterPack())
    D |= ExprDependence::UnexpandedPack;
  return D;
}

ExprDependence clang::computeDependence(MemberExpr *E) {
  auto D = E->getBase()->getDependence();
  D |= getDependenceInExpr(E->getMemberNameInfo());

  D |= toExprDependence(E->getQualifier().getDependence() &
                        ~NestedNameSpecifierDependence::Dependent);

  for (const auto &A : E->template_arguments())
    D |= toExprDependence(A.getArgument().getDependence());

  auto *MemberDecl = E->getMemberDecl();
  if (FieldDecl *FD = dyn_cast<FieldDecl>(MemberDecl)) {
    DeclContext *DC = MemberDecl->getDeclContext();
    // dyn_cast_or_null is used to handle objC variables which do not
    // have a declaration context.
    CXXRecordDecl *RD = dyn_cast_or_null<CXXRecordDecl>(DC);
    if (RD && RD->isDependentContext() && RD->isCurrentInstantiation(DC)) {
      if (!E->getType()->isDependentType())
        D &= ~ExprDependence::Type;
    }

    // A member of a class of a function that is not a template, whose type is
    // not known until the code is expanded for a candidate (`decltype(a)` of a
    // name that an alternative of an or-pattern declares with a placeholder):
    // the type of the expression is not known either.
    if (RD && !RD->isDependentContext() && E->getType()->isDependentType())
      D |= ExprDependence::TypeValueInstantiation;

    // Bitfield with value-dependent width is type-dependent.
    if (FD && FD->isBitField() && FD->getBitWidth()->isValueDependent()) {
      D |= ExprDependence::Type;
    }
  }
  return D;
}

ExprDependence clang::computeDependence(InitListExpr *E) {
  auto D = ExprDependence::None;
  for (auto *A : E->inits())
    D |= A->getDependence();
  return D;
}

ExprDependence clang::computeDependence(ShuffleVectorExpr *E) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  for (auto *C : ArrayRef(E->getSubExprs(), E->getNumSubExprs()))
    D |= C->getDependence();
  return D;
}

ExprDependence clang::computeDependence(GenericSelectionExpr *E,
                                        bool ContainsUnexpandedPack) {
  auto D = ContainsUnexpandedPack ? ExprDependence::UnexpandedPack
                                  : ExprDependence::None;
  for (auto *AE : E->getAssocExprs())
    D |= AE->getDependence() & ExprDependence::Error;

  if (E->isExprPredicate())
    D |= E->getControllingExpr()->getDependence() & ExprDependence::Error;
  else
    D |= toExprDependenceAsWritten(
        E->getControllingType()->getType()->getDependence());

  if (E->isResultDependent())
    return D | ExprDependence::TypeValueInstantiation;
  return D | (E->getResultExpr()->getDependence() &
              ~ExprDependence::UnexpandedPack);
}

ExprDependence clang::computeDependence(DesignatedInitExpr *E) {
  auto Deps = E->getInit()->getDependence();
  for (const auto &D : E->designators()) {
    auto DesignatorDeps = ExprDependence::None;
    if (D.isArrayDesignator())
      DesignatorDeps |= E->getArrayIndex(D)->getDependence();
    else if (D.isArrayRangeDesignator())
      DesignatorDeps |= E->getArrayRangeStart(D)->getDependence() |
                        E->getArrayRangeEnd(D)->getDependence();
    Deps |= DesignatorDeps;
    if (DesignatorDeps & ExprDependence::TypeValue)
      Deps |= ExprDependence::TypeValueInstantiation;
  }
  return Deps;
}

ExprDependence clang::computeDependence(PseudoObjectExpr *O) {
  auto D = O->getSyntacticForm()->getDependence();
  for (auto *E : O->semantics())
    D |= E->getDependence();
  return D;
}

ExprDependence clang::computeDependence(AtomicExpr *A) {
  auto D = ExprDependence::None;
  for (auto *E : ArrayRef(A->getSubExprs(), A->getNumSubExprs()))
    D |= E->getDependence();
  return D;
}

ExprDependence clang::computeDependence(CXXNewExpr *E) {
  auto D = toExprDependenceAsWritten(
      E->getAllocatedTypeSourceInfo()->getType()->getDependence());
  D |= toExprDependenceForImpliedType(E->getAllocatedType()->getDependence());
  auto Size = E->getArraySize();
  if (Size && *Size)
    D |= turnTypeToValueDependence((*Size)->getDependence());
  if (auto *I = E->getInitializer())
    D |= turnTypeToValueDependence(I->getDependence());
  for (auto *A : E->placement_arguments())
    D |= turnTypeToValueDependence(A->getDependence());
  return D;
}

ExprDependence clang::computeDependence(CXXPseudoDestructorExpr *E) {
  auto D = E->getBase()->getDependence();
  if (auto *TSI = E->getDestroyedTypeInfo())
    D |= toExprDependenceAsWritten(TSI->getType()->getDependence());
  if (auto *ST = E->getScopeTypeInfo())
    D |= turnTypeToValueDependence(
        toExprDependenceAsWritten(ST->getType()->getDependence()));
  D |= toExprDependence(E->getQualifier().getDependence() &
                        ~NestedNameSpecifierDependence::Dependent);
  return D;
}

ExprDependence
clang::computeDependence(OverloadExpr *E, bool KnownDependent,
                         bool KnownInstantiationDependent,
                         bool KnownContainsUnexpandedParameterPack) {
  auto Deps = ExprDependence::None;
  if (KnownDependent)
    Deps |= ExprDependence::TypeValue;
  if (KnownInstantiationDependent)
    Deps |= ExprDependence::Instantiation;
  if (KnownContainsUnexpandedParameterPack)
    Deps |= ExprDependence::UnexpandedPack;
  Deps |= getDependenceInExpr(E->getNameInfo());
  Deps |= toExprDependence(E->getQualifier().getDependence() &
                           ~NestedNameSpecifierDependence::Dependent);
  for (auto *D : E->decls()) {
    if (D->getDeclContext()->isDependentContext() ||
        isa<UnresolvedUsingValueDecl>(D))
      Deps |= ExprDependence::TypeValueInstantiation;
  }
  // If we have explicit template arguments, check for dependent
  // template arguments and whether they contain any unexpanded pack
  // expansions.
  for (const auto &A : E->template_arguments())
    Deps |= toExprDependence(A.getArgument().getDependence());
  return Deps;
}

ExprDependence clang::computeDependence(DependentScopeDeclRefExpr *E) {
  auto D = ExprDependence::TypeValue;
  D |= getDependenceInExpr(E->getNameInfo());
  D |= toExprDependence(E->getQualifier().getDependence());
  for (const auto &A : E->template_arguments())
    D |= toExprDependence(A.getArgument().getDependence());
  return D;
}

ExprDependence clang::computeDependence(CXXConstructExpr *E) {
  ExprDependence D =
      toExprDependenceForImpliedType(E->getType()->getDependence());
  for (auto *A : E->arguments())
    D |= A->getDependence() & ~ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(CXXTemporaryObjectExpr *E) {
  CXXConstructExpr *BaseE = E;
  return toExprDependenceAsWritten(
             E->getTypeSourceInfo()->getType()->getDependence()) |
         computeDependence(BaseE);
}

ExprDependence clang::computeDependence(CXXDefaultInitExpr *E) {
  return E->getExpr()->getDependence();
}

ExprDependence clang::computeDependence(CXXDefaultArgExpr *E) {
  return E->getExpr()->getDependence();
}

ExprDependence clang::computeDependence(LambdaExpr *E,
                                        bool ContainsUnexpandedParameterPack) {
  auto D = toExprDependenceForImpliedType(E->getType()->getDependence());
  if (ContainsUnexpandedParameterPack)
    D |= ExprDependence::UnexpandedPack;
  return D;
}

ExprDependence clang::computeDependence(CXXUnresolvedConstructExpr *E) {
  auto D = ExprDependence::ValueInstantiation;
  D |= toExprDependenceAsWritten(E->getTypeAsWritten()->getDependence());
  D |= toExprDependenceForImpliedType(E->getType()->getDependence());
  for (auto *A : E->arguments())
    D |= A->getDependence() &
         (ExprDependence::UnexpandedPack | ExprDependence::Error);
  return D;
}

ExprDependence clang::computeDependence(CXXDependentScopeMemberExpr *E) {
  auto D = ExprDependence::TypeValueInstantiation;
  if (!E->isImplicitAccess())
    D |= E->getBase()->getDependence();
  D |= toExprDependence(E->getQualifier().getDependence());
  D |= getDependenceInExpr(E->getMemberNameInfo());
  for (const auto &A : E->template_arguments())
    D |= toExprDependence(A.getArgument().getDependence());
  return D;
}

ExprDependence clang::computeDependence(DependentTemplateIdExpr *E) {
  auto D = ExprDependence::TypeValueInstantiation;
  D |= toExprDependence(E->getTemplateName().getDependence());
  D |= getDependenceInExpr(E->getNameInfo());
  for (const auto &A : E->template_arguments())
    D |= toExprDependence(A.getArgument().getDependence());
  return D;
}

ExprDependence clang::computeDependence(MaterializeTemporaryExpr *E) {
  return E->getSubExpr()->getDependence();
}

ExprDependence clang::computeDependence(CXXFoldExpr *E) {
  auto D = ExprDependence::TypeValueInstantiation;
  for (const auto *C : {E->getLHS(), E->getRHS()}) {
    if (C)
      D |= C->getDependence() & ~ExprDependence::UnexpandedPack;
  }
  return D;
}

ExprDependence clang::computeDependence(CXXParenListInitExpr *E) {
  auto D = ExprDependence::None;
  for (const auto *A : E->getInitExprs())
    D |= A->getDependence();
  return D;
}

ExprDependence clang::computeDependence(TypeTraitExpr *E) {
  auto D = ExprDependence::None;
  for (const auto *A : E->getArgs())
    D |= toExprDependenceAsWritten(A->getType()->getDependence()) &
         ~ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(ConceptSpecializationExpr *E,
                                        bool ValueDependent) {
  auto TA = TemplateArgumentDependence::None;
  const auto InterestingDeps = TemplateArgumentDependence::Instantiation |
                               TemplateArgumentDependence::UnexpandedPack;
  for (const TemplateArgumentLoc &ArgLoc :
       E->getTemplateArgsAsWritten()->arguments()) {
    TA |= ArgLoc.getArgument().getDependence() & InterestingDeps;
    if (TA == InterestingDeps)
      break;
  }

  ExprDependence D =
      ValueDependent ? ExprDependence::Value : ExprDependence::None;
  auto Res = D | toExprDependence(TA);
  if(!ValueDependent && E->getSatisfaction().ContainsErrors)
    Res |= ExprDependence::Error;
  return Res;
}

ExprDependence clang::computeDependence(CXXReflectExpr *E,
                                        const ASTContext &Ctx) {
  if (E->hasDependentSubExpr())
    return E->getDependentSubExpr()->getDependence();

  ExprDependence D = ExprDependence::None;

  APValue RV = E->getReflection();
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType T = RV.getReflectedType();

    if (T->isDependentType())
      D |= ExprDependence::ValueInstantiation;
    if (T->containsUnexpandedParameterPack())
      D |= ExprDependence::UnexpandedPack;
    return D;
  }
  case ReflectionKind::Declaration: {
    ValueDecl *VD = RV.getReflectedDecl();
    if (VD->getType()->isDependentType())
      D |= ExprDependence::ValueInstantiation;
    if (VD->getType()->containsUnexpandedParameterPack())
      D |= ExprDependence::UnexpandedPack;
    return D | computeDeclDependence(VD, Ctx);
  }
  case ReflectionKind::Parameter: {
    ParmVarDecl *PD = RV.getReflectedParameter();
    if (PD->getType()->isDependentType())
      D |= ExprDependence::ValueInstantiation;
    if (PD->getType()->containsUnexpandedParameterPack())
      D |= ExprDependence::UnexpandedPack;
    return D | computeDeclDependence(PD, Ctx);
  }
  case ReflectionKind::Template: {
    const TemplateName Template = RV.getReflectedTemplate();

    if (Template.isDependent())
      D |= ExprDependence::ValueInstantiation;
    if (Template.isInstantiationDependent())
      D |= ExprDependence::Instantiation;
    if (Template.containsUnexpandedParameterPack())
      D |= ExprDependence::UnexpandedPack;
    return D;
  }
  case ReflectionKind::Annotation: {
    D |= RV.getReflectedAnnotation()->getArg()->getDependence();
    return D;
  }
  case ReflectionKind::Expression:
    return D | RV.getReflectedExpression()->getDependence();
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
    return ExprDependence::None;
  }
  llvm_unreachable("unknown reflection kind while computing dependence");
}

ExprDependence clang::computeDependence(CXXTokenSequenceExpr *E) {
  // Token sequences may contain dependent interpolation expressions.
  ExprDependence D = ExprDependence::None;
  TokenSequenceData TSD = E->getTokenSequence();
  for (const Token &Tok : TSD) {
    if (Tok.is(tok::annot_token_seq_expr)) {
      const Expr *InterpExpr =
          reinterpret_cast<const Expr *>(Tok.getAnnotationValue());
      if (InterpExpr)
        D |= InterpExpr->getDependence();
    }
  }
  return D;
}

ExprDependence clang::computeDependence(CXXMetafunctionExpr *E) {
    auto D = ExprDependence::None;
    for (unsigned I = 0; I < E->getNumArgs(); ++I) {
      Expr *Arg = E->getArg(I);
      D |= Arg->getDependence();
    }
    return D & ~ExprDependence::UnexpandedPack;
}


ExprDependence clang::computeDependence(CXXSpliceExpr *E) {
  auto D = toExprDependence(E->getSplice()->getDependence());

  if (auto *M = E->getModel())
    D |= M->getDependence();

  if (D & ExprDependence::Value)
    D |= ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(CXXDependentMemberSpliceExpr *E) {
  auto D = ExprDependence::None;
  if (E->getBase()->containsErrors() || E->getRHS()->containsErrors())
    D |= ExprDependence::Error;
  else
    D |= E->getBase()->getDependence() | E->getRHS()->getDependence();

  if (D & ExprDependence::Value)
    D |= ExprDependence::Type;
  return D;
}

ExprDependence clang::computeDependence(StackLocationExpr *E) {
  return ExprDependence::None;
}

ExprDependence clang::computeDependence(ExtractLValueExpr *E) {
  return ExprDependence::None;
}

ExprDependence clang::computeDependence(ExplDependentCallExpr *E) {
  auto D = E->getDependence();
  if (E->getTemplateDepth() > 0)
    D |= ExprDependence::Value;
  return D;
}

ExprDependence clang::computeDependence(CXXBuiltinStringizeExpr *E) {
  return E->getOperand()->getDependence();
}

ExprDependence clang::computeDependence(CXXMacroInvocationExpr *E) {
  // A resolved invocation is as dependent as its expansion.
  if (Expr *Expansion = E->getExpansion())
    return Expansion->getDependence();
  // Until then the expansion is deferred, so it is always dependent; the
  // operands contribute unexpanded packs and the like.
  auto D = ExprDependence::TypeValueInstantiation;
  if (Expr *Callee = E->getCallee())
    D |= Callee->getDependence();
  if (Expr *Base = E->getBase())
    D |= Base->getDependence();
  for (Expr *Arg : E->getArgs())
    D |= Arg->getDependence();
  if (const ASTTemplateArgumentListInfo *TArgs = E->getMemberTemplateArgs())
    for (const TemplateArgumentLoc &A : TArgs->arguments())
      D |= toExprDependence(A.getArgument().getDependence() &
                            TemplateArgumentDependence::UnexpandedPack);
  return D;
}

ExprDependence clang::computeDependence(CXXExpansionInitListExpr *E) {
  auto D = ExprDependence::None;
  for (auto *SubExpr : E->getSubExprs())
    D |= SubExpr->getDependence();
  return D;
}

ExprDependence clang::computeDependence(CXXExpansionInitListSelectExpr *E) {
  return ExprDependence::Type | ExprDependence::Value;
}

ExprDependence
clang::computeDependence(CXXIndeterminateExpansionSelectExpr *E) {
  return ExprDependence::Type | ExprDependence::Value;
}

ExprDependence clang::computeDependence(CXXIterableExpansionSelectExpr *E) {
  return ExprDependence::Type | ExprDependence::Value;
}

ExprDependence
clang::computeDependence(CXXDestructurableExpansionSelectExpr *E) {
  return ExprDependence::Type | ExprDependence::Value;
}

ExprDependence clang::computeDependence(ObjCArrayLiteral *E) {
  auto D = ExprDependence::None;
  Expr **Elements = E->getElements();
  for (unsigned I = 0, N = E->getNumElements(); I != N; ++I)
    D |= turnTypeToValueDependence(Elements[I]->getDependence());
  return D;
}

ExprDependence clang::computeDependence(ObjCDictionaryLiteral *E) {
  auto Deps = ExprDependence::None;
  for (unsigned I = 0, N = E->getNumElements(); I < N; ++I) {
    auto KV = E->getKeyValueElement(I);
    auto KVDeps = turnTypeToValueDependence(KV.Key->getDependence() |
                                            KV.Value->getDependence());
    if (KV.EllipsisLoc.isValid())
      KVDeps &= ~ExprDependence::UnexpandedPack;
    Deps |= KVDeps;
  }
  return Deps;
}

ExprDependence clang::computeDependence(ObjCMessageExpr *E) {
  auto D = ExprDependence::None;
  if (auto *R = E->getInstanceReceiver())
    D |= R->getDependence();
  else
    D |= toExprDependenceForImpliedType(E->getType()->getDependence());
  for (auto *A : E->arguments())
    D |= A->getDependence();
  return D;
}

ExprDependence clang::computeDependence(OpenACCAsteriskSizeExpr *E) {
  // This represents a simple asterisk as typed, so cannot be dependent in any
  // way.
  return ExprDependence::None;
}

static ExprDependence getMatchStmtDependence(const Stmt *S) {
  if (!S)
    return ExprDependence::None;
  if (const auto *E = dyn_cast<Expr>(S))
    return E->getDependence();

  ExprDependence D = ExprDependence::None;
  if (const auto *DS = dyn_cast<DeclStmt>(S)) {
    for (const Decl *Declaration : DS->decls()) {
      if (const auto *Assertion = dyn_cast<StaticAssertDecl>(Declaration)) {
        D |= Assertion->getAssertExpr()->getDependence();
        if (const Expr *Message = Assertion->getMessage())
          D |= Message->getDependence();
      }
      if (const auto *Alias = dyn_cast<TypedefNameDecl>(Declaration))
        D |= toExprDependenceAsWritten(
            Alias->getUnderlyingType()->getDependence());
      const auto *Value = dyn_cast<ValueDecl>(Declaration);
      if (!Value)
        continue;
      // The type is written here, with the packs that it names ('Ts z = 1;').
      D |= toExprDependenceAsWritten(Value->getType()->getDependence());
      if (const auto *Variable = dyn_cast<VarDecl>(Value))
        if (const Expr *Init = Variable->getInit())
          D |= Init->getDependence();
    }
  }
  for (const Stmt *Child : S->children())
    D |= getMatchStmtDependence(Child);
  return D;
}

ExprDependence clang::computeDependence(const MatchGuard &Guard) {
  ExprDependence D = getMatchStmtDependence(Guard.Init);
  if (const VarDecl *Variable = Guard.ConditionVariable) {
    D |= toExprDependenceAsWritten(Variable->getType()->getDependence());
    if (const Expr *Init = Variable->getInit())
      D |= Init->getDependence();
  }
  if (Guard.Condition)
    D |= Guard.Condition->getDependence();
  return D;
}

static ExprDependence
getMatchPatternDependence(const MatchPattern *Pattern,
                          const MatchPatternInstantiation *Instantiation) {
  if (!Instantiation)
    return Pattern->getDependence();
  Pattern = Pattern->IgnoreParens();
  if (const auto *Or = dyn_cast<OrPattern>(Pattern)) {
    ExprDependence D = ExprDependence::None;
    for (auto [I, Alternative] : llvm::enumerate(Or->alternatives()))
      if (Instantiation->isViableOrAlternative(Or, I))
        D |= getMatchPatternDependence(Alternative, Instantiation);
    return D;
  }
  if (const auto *Decomposition = dyn_cast<DecompositionPattern>(Pattern)) {
    ExprDependence D = ExprDependence::None;
    for (const MatchPattern *Child :
         Instantiation->getDecompositionPatterns(Decomposition))
      D |= getMatchPatternDependence(Child, Instantiation);
    return D;
  }
  if (const auto *Alternative = dyn_cast<AlternativePattern>(Pattern)) {
    ExprDependence D = ExprDependence::None;
    if (const ConceptReference *Constraint =
            Alternative->getTypeConstraintSelector())
      if (const ASTTemplateArgumentListInfo *Args =
              Constraint->getTemplateArgsAsWritten())
        for (const TemplateArgumentLoc &Arg : Args->arguments())
          D |= toExprDependence(Arg.getArgument().getDependence());
    if (const MatchPattern *Selector = Alternative->getSelector())
      D |= getMatchPatternDependence(Selector, Instantiation);
    if (const MatchPattern *SubPattern = Alternative->getSubPattern())
      D |= getMatchPatternDependence(SubPattern, Instantiation);
    return D;
  }
  return Pattern->getDependence();
}

// Whether a pattern declares what an alternative of an or-pattern initializes.
static bool matchPatternInitializesDeclaration(const MatchPattern *Pattern) {
  if (isa<DeclarationPattern, TypePattern>(Pattern))
    return true;
  return llvm::any_of(Pattern->children(), matchPatternInitializesDeclaration);
}

// Whether the pattern still has to have the alternative of an or-pattern that
// declares variables chosen: more than one is viable. That is how a match that
// a generic lambda of a template keeps looks after the template is
// instantiated (the transformation that has the subject of the lambda chooses
// them), and it has no value that anything can evaluate before then.
static bool
matchPatternAwaitsAlternativeChoice(const MatchPattern *Pattern,
                                    const MatchPatternInstantiation *Instance) {
  if (!Instance)
    return false;
  if (const auto *Or = dyn_cast<OrPattern>(Pattern)) {
    unsigned Viable = 0;
    for (auto [I, Alternative] : llvm::enumerate(Or->alternatives())) {
      if (!Instance->isViableOrAlternative(Or, I))
        continue;
      ++Viable;
      if (matchPatternAwaitsAlternativeChoice(Alternative, Instance))
        return true;
    }
    return Viable > 1 && matchPatternInitializesDeclaration(Or);
  }
  if (const auto *Decomposition = dyn_cast<DecompositionPattern>(Pattern))
    return llvm::any_of(Instance->getDecompositionPatterns(Decomposition),
                        [&](const MatchPattern *Child) {
                          return matchPatternAwaitsAlternativeChoice(Child,
                                                                     Instance);
                        });
  if (const auto *Alternative = dyn_cast<AlternativePattern>(Pattern))
    return (Alternative->getSelector() &&
            matchPatternAwaitsAlternativeChoice(Alternative->getSelector(),
                                                Instance)) ||
           (Alternative->getSubPattern() &&
            matchPatternAwaitsAlternativeChoice(Alternative->getSubPattern(),
                                                Instance));
  return false;
}

// The subjects of a product, as they were written: a subject that names a pack
// for an expansion outside the match is not held by the variable of the product
// (it is not initialized there), and the reference to the variable does not
// show the pack.
template <typename MatchExpr>
static ExprDependence getMatchSubjectProductDependence(const MatchExpr *E) {
  ExprDependence D = ExprDependence::None;
  if (E->hasSubjectProduct())
    for (const Expr *Element : E->getSubjectProductElements())
      D |= Element->getDependence();
  return D;
}

ExprDependence clang::computeDependence(MatchTestExpr *E) {
  ExprDependence D = turnTypeToValueDependence(
      E->getSubject()->getDependence() | getMatchSubjectProductDependence(E) |
      getMatchPatternDependence(E->getPattern(), E->getPatternInstantiation()) |
      computeDependence(E->getGuard()));
  // A test that the transformation which expands it still has to make (the
  // alternatives of an or-pattern that declares variables, or a pack, are
  // chosen by it) has no value to evaluate before then, as the match that is
  // kept (see below): that does not depend on what the subject and the pattern
  // are made of. The condition of a statement is not that: it is expanded with
  // the statement that holds it, also where there is no template, and what the
  // analysis of its full-expression tells (a comparison of different signs in
  // the rest of the condition) is told for that form.
  if (E->getStmtClass() != Stmt::CaseConditionExprClass &&
      E->needsCaseInstantiation() && E->getInstantiations().empty())
    D |= ExprDependence::ValueInstantiation;
  return D;
}

ExprDependence clang::computeDependence(MatchSelectExpr *E) {
  ExprDependence D =
      toExprDependenceForImpliedType(E->getType()->getDependence());
  // The result type is written here, with the packs that it names.
  if (E->getOrigResultType().getType()->containsUnexpandedParameterPack())
    D |= ExprDependence::UnexpandedPack;
  if (const Stmt *Init = E->getInitStmt())
    D |= turnTypeToValueDependence(getMatchStmtDependence(Init));
  D |= turnTypeToValueDependence(E->getSubject()->getDependence());
  D |= turnTypeToValueDependence(getMatchSubjectProductDependence(E));
  for (const Stmt *Statement : E->getPreamble())
    D |= turnTypeToValueDependence(getMatchStmtDependence(Statement));
  for (const MatchCaseInstantiation &Case : E->getCaseInstantiations()) {
    D |= turnTypeToValueDependence(
        getMatchPatternDependence(Case.Pattern, Case.PatternInstantiation));
    D |= turnTypeToValueDependence(computeDependence(Case.Guard));
    D |= turnTypeToValueDependence(getMatchStmtDependence(Case.Handler));
    if (matchPatternAwaitsAlternativeChoice(Case.Pattern,
                                            Case.PatternInstantiation))
      D |= ExprDependence::ValueInstantiation;
  }
  // A match that a later transformation expands (the form the parser gives it
  // when it is not expanded where it is written) has no instantiations: its
  // arms are the cases as they were written.
  if (E->getCaseInstantiations().empty()) {
    for (const MatchCase &Case : E->getCases()) {
      D |= turnTypeToValueDependence(
          getMatchPatternDependence(Case.Pattern, Case.PatternInstantiation));
      D |= turnTypeToValueDependence(computeDependence(Case.Guard));
      D |= turnTypeToValueDependence(getMatchStmtDependence(Case.Handler));
    }
    // Its arms are not made yet: nothing selects one, and the expression has no
    // value that anything could evaluate (the alternatives of an or-pattern
    // that declares variables are chosen by the transformation that expands
    // it). That does not depend on what the subject and the patterns are made
    // of, which can be as non-dependent as in a function that is no template.
    if (!E->getCases().empty())
      D |= ExprDependence::ValueInstantiation;
  }
  return D;
}
