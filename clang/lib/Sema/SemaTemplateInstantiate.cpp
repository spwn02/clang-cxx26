//===------- SemaTemplateInstantiate.cpp - C++ Template Instantiation ------===/
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//===----------------------------------------------------------------------===/
//
//  This file implements C++ template instantiation.
//
//===----------------------------------------------------------------------===/

#include "TreeTransform.h"
#include "clang/AST/ASTConcept.h"
#include "clang/AST/ASTConsumer.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Reflection.h"
#include "clang/Lex/Token.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/ASTMutationListener.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/PrettyDeclStackTrace.h"
#include "clang/AST/Type.h"
#include "clang/AST/TypeLoc.h"
#include "clang/AST/TypeVisitor.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/DelayedDiagnostic.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Sema.h"
#include "clang/Sema/SemaConcept.h"
#include "clang/Sema/SemaInternal.h"
#include "clang/Sema/Template.h"
#include "clang/Sema/TemplateDeduction.h"
#include "clang/Sema/TemplateInstCallback.h"
#include "llvm/ADT/SmallVectorExtras.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/Support/ErrorHandling.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/TimeProfiler.h"
#include <optional>

using namespace clang;
using namespace sema;

//===----------------------------------------------------------------------===/
// Template Instantiation Support
//===----------------------------------------------------------------------===/

namespace {

// Visitor to force instantiation of consteval function definitions.
// Used when transforming expressions inside token sequence interpolations,
// where the consteval function calls will be evaluated later during
// consteval evaluation but need their definitions available.
struct ConstevalFunctionInstantiator : DynamicRecursiveASTVisitor {
  Sema &S;
  SourceLocation Loc;

  ConstevalFunctionInstantiator(Sema &S, SourceLocation Loc) : S(S), Loc(Loc) {}

  bool VisitCallExpr(CallExpr *CE) override {
    if (FunctionDecl *FD = CE->getDirectCallee()) {
      if (FD->isConsteval() && FD->isTemplateInstantiation() &&
          !FD->isDefined()) {
        S.InstantiateFunctionDefinition(Loc, FD, /*Recursive=*/true,
                                        /*DefinitionRequired=*/true);
      }
    }
    return true;
  }
};
namespace TemplateInstArgsHelpers {
struct Response {
  const Decl *NextDecl = nullptr;
  bool IsDone = false;
  bool ClearRelativeToPrimary = true;
  static Response Done() {
    Response R;
    R.IsDone = true;
    return R;
  }
  static Response ChangeDecl(const Decl *ND) {
    Response R;
    R.NextDecl = ND;
    return R;
  }
  static Response ChangeDecl(const DeclContext *Ctx) {
    Response R;
    R.NextDecl = Decl::castFromDeclContext(Ctx);
    return R;
  }

  static Response UseNextDecl(const Decl *CurDecl) {
    return ChangeDecl(CurDecl->getDeclContext());
  }

  static Response DontClearRelativeToPrimaryNextDecl(const Decl *CurDecl) {
    Response R = Response::UseNextDecl(CurDecl);
    R.ClearRelativeToPrimary = false;
    return R;
  }
};

// Retrieve the primary template for a lambda call operator. It's
// unfortunate that we only have the mappings of call operators rather
// than lambda classes.
const FunctionDecl *
getPrimaryTemplateOfGenericLambda(const FunctionDecl *LambdaCallOperator) {
  if (!isLambdaCallOperator(LambdaCallOperator))
    return LambdaCallOperator;
  while (true) {
    if (auto *FTD = dyn_cast_if_present<FunctionTemplateDecl>(
            LambdaCallOperator->getDescribedTemplate());
        FTD && FTD->getInstantiatedFromMemberTemplate()) {
      LambdaCallOperator =
          FTD->getInstantiatedFromMemberTemplate()->getTemplatedDecl();
    } else if (LambdaCallOperator->getPrimaryTemplate()) {
      // Cases where the lambda operator is instantiated in
      // TemplateDeclInstantiator::VisitCXXMethodDecl.
      LambdaCallOperator =
          LambdaCallOperator->getPrimaryTemplate()->getTemplatedDecl();
    } else if (auto *Prev = cast<CXXMethodDecl>(LambdaCallOperator)
                                ->getInstantiatedFromMemberFunction())
      LambdaCallOperator = Prev;
    else
      break;
  }
  return LambdaCallOperator;
}

struct EnclosingTypeAliasTemplateDetails {
  TypeAliasTemplateDecl *Template = nullptr;
  TypeAliasTemplateDecl *PrimaryTypeAliasDecl = nullptr;
  ArrayRef<TemplateArgument> AssociatedTemplateArguments;

  explicit operator bool() noexcept { return Template; }
};

// Find the enclosing type alias template Decl from CodeSynthesisContexts, as
// well as its primary template and instantiating template arguments.
EnclosingTypeAliasTemplateDetails
getEnclosingTypeAliasTemplateDecl(Sema &SemaRef) {
  for (auto &CSC : llvm::reverse(SemaRef.CodeSynthesisContexts)) {
    if (CSC.Kind != Sema::CodeSynthesisContext::SynthesisKind::
                        TypeAliasTemplateInstantiation)
      continue;
    EnclosingTypeAliasTemplateDetails Result;
    auto *TATD = cast<TypeAliasTemplateDecl>(CSC.Entity),
         *Next = TATD->getInstantiatedFromMemberTemplate();
    Result = {
        /*Template=*/TATD,
        /*PrimaryTypeAliasDecl=*/TATD,
        /*AssociatedTemplateArguments=*/CSC.template_arguments(),
    };
    while (Next) {
      Result.PrimaryTypeAliasDecl = Next;
      Next = Next->getInstantiatedFromMemberTemplate();
    }
    return Result;
  }
  return {};
}

// Check if we are currently inside of a lambda expression that is
// surrounded by a using alias declaration. e.g.
//   template <class> using type = decltype([](auto) { ^ }());
// We have to do so since a TypeAliasTemplateDecl (or a TypeAliasDecl) is never
// a DeclContext, nor does it have an associated specialization Decl from which
// we could collect these template arguments.
bool isLambdaEnclosedByTypeAliasDecl(
    const FunctionDecl *LambdaCallOperator,
    const TypeAliasTemplateDecl *PrimaryTypeAliasDecl) {
  struct Visitor : DynamicRecursiveASTVisitor {
    Visitor(const FunctionDecl *CallOperator) : CallOperator(CallOperator) {}
    bool VisitLambdaExpr(LambdaExpr *LE) override {
      // Return true to bail out of the traversal, implying the Decl contains
      // the lambda.
      return getPrimaryTemplateOfGenericLambda(LE->getCallOperator()) !=
             CallOperator;
    }
    const FunctionDecl *CallOperator;
  };

  QualType Underlying =
      PrimaryTypeAliasDecl->getTemplatedDecl()->getUnderlyingType();

  return !Visitor(getPrimaryTemplateOfGenericLambda(LambdaCallOperator))
              .TraverseType(Underlying);
}

// Add template arguments from a variable template instantiation.
Response
HandleVarTemplateSpec(const VarTemplateSpecializationDecl *VarTemplSpec,
                      MultiLevelTemplateArgumentList &Result,
                      bool SkipForSpecialization) {
  // For a class-scope explicit specialization, there are no template arguments
  // at this level, but there may be enclosing template arguments.
  if (VarTemplSpec->isClassScopeExplicitSpecialization())
    return Response::DontClearRelativeToPrimaryNextDecl(VarTemplSpec);

  // We're done when we hit an explicit specialization.
  if (VarTemplSpec->getSpecializationKind() == TSK_ExplicitSpecialization &&
      !isa<VarTemplatePartialSpecializationDecl>(VarTemplSpec))
    return Response::Done();

  // If this variable template specialization was instantiated from a
  // specialized member that is a variable template, we're done.
  assert(VarTemplSpec->getSpecializedTemplate() && "No variable template?");
  llvm::PointerUnion<VarTemplateDecl *, VarTemplatePartialSpecializationDecl *>
      Specialized = VarTemplSpec->getSpecializedTemplateOrPartial();
  if (VarTemplatePartialSpecializationDecl *Partial =
          dyn_cast<VarTemplatePartialSpecializationDecl *>(Specialized)) {
    if (!SkipForSpecialization)
      Result.addOuterTemplateArguments(
          Partial, VarTemplSpec->getTemplateInstantiationArgs().asArray(),
          /*Final=*/false);
    if (Partial->isMemberSpecialization())
      return Response::Done();
  } else {
    VarTemplateDecl *Tmpl = cast<VarTemplateDecl *>(Specialized);
    if (!SkipForSpecialization)
      Result.addOuterTemplateArguments(
          Tmpl, VarTemplSpec->getTemplateInstantiationArgs().asArray(),
          /*Final=*/false);
    if (Tmpl->isMemberSpecialization())
      return Response::Done();
    // If this variable template was injected into a class template
    // specialization, its template parameters are at depth 0 and we
    // should not add the enclosing class template's arguments.
    if (Sema::isInjectedIntoSpecialization(VarTemplSpec->getDeclContext(), Tmpl))
      return Response::Done();
  }
  return Response::DontClearRelativeToPrimaryNextDecl(VarTemplSpec);
}

// If we have a template template parameter with translation unit context,
// then we're performing substitution into a default template argument of
// this template template parameter before we've constructed the template
// that will own this template template parameter. In this case, we
// use empty template parameter lists for all of the outer templates
// to avoid performing any substitutions.
Response
HandleDefaultTempArgIntoTempTempParam(const TemplateTemplateParmDecl *TTP,
                                      MultiLevelTemplateArgumentList &Result) {
  for (unsigned I = 0, N = TTP->getDepth() + 1; I != N; ++I)
    Result.addOuterTemplateArguments(std::nullopt);
  return Response::Done();
}

Response HandlePartialClassTemplateSpec(
    const ClassTemplatePartialSpecializationDecl *PartialClassTemplSpec,
    MultiLevelTemplateArgumentList &Result, bool SkipForSpecialization) {
  if (!SkipForSpecialization)
    Result.addOuterRetainedLevels(PartialClassTemplSpec->getTemplateDepth());
  return Response::Done();
}

// Add template arguments from a class template instantiation.
Response
HandleClassTemplateSpec(const ClassTemplateSpecializationDecl *ClassTemplSpec,
                        MultiLevelTemplateArgumentList &Result,
                        bool SkipForSpecialization) {
  if (!ClassTemplSpec->isClassScopeExplicitSpecialization()) {
    // We're done when we hit an explicit specialization.
    if (ClassTemplSpec->getSpecializationKind() == TSK_ExplicitSpecialization &&
        !isa<ClassTemplatePartialSpecializationDecl>(ClassTemplSpec))
      return Response::Done();

    if (!SkipForSpecialization)
      Result.addOuterTemplateArguments(
          const_cast<ClassTemplateSpecializationDecl *>(ClassTemplSpec),
          ClassTemplSpec->getTemplateInstantiationArgs().asArray(),
          /*Final=*/false);

    // If this class template specialization was instantiated from a
    // specialized member that is a class template, we're done.
    assert(ClassTemplSpec->getSpecializedTemplate() && "No class template?");
    if (ClassTemplSpec->getSpecializedTemplate()->isMemberSpecialization())
      return Response::Done();

    // The implicit class templates that CTAD synthesizes for the guides
    // inherited from a base class are declared in an already instantiated
    // enclosing class. Their template parameters are numbered relative to that
    // class (depth 0), so the arguments of the enclosing class must not be added
    // as an outer level.
    if (ClassTemplSpec->getSpecializedTemplate()->isImplicit() &&
        ClassTemplSpec->getSpecializedTemplate()->getDeclContext()
            ->isDependentContext() == false)
      return Response::Done();

    // If this was instantiated from a partial template specialization, we need
    // to get the next level of declaration context from the partial
    // specialization, as the ClassTemplateSpecializationDecl's
    // DeclContext/LexicalDeclContext will be for the primary template.
    if (auto *InstFromPartialTempl =
            ClassTemplSpec->getSpecializedTemplateOrPartial()
                .dyn_cast<ClassTemplatePartialSpecializationDecl *>())
      return Response::ChangeDecl(
          InstFromPartialTempl->getLexicalDeclContext());
  }
  return Response::UseNextDecl(ClassTemplSpec);
}

// Detects references to template parameters at a depth strictly beyond
// OwnDepth.
struct DeeperTemplateParmRefFinder : DynamicRecursiveASTVisitor {
  unsigned OwnDepth;
  bool Match = false;

  explicit DeeperTemplateParmRefFinder(unsigned OwnDepth)
      : OwnDepth(OwnDepth) {}

  bool check(unsigned ParmDepth) {
    if (ParmDepth > OwnDepth)
      Match = true;
    return !Match;
  }
  bool VisitTemplateTypeParmType(TemplateTypeParmType *T) override {
    return check(T->getDepth());
  }
  bool VisitTemplateTypeParmTypeLoc(TemplateTypeParmTypeLoc TL) override {
    return check(TL.getTypePtr()->getDepth());
  }
  bool VisitDeclRefExpr(DeclRefExpr *E) override {
    if (auto *PD = dyn_cast<NonTypeTemplateParmDecl>(E->getDecl()))
      return check(PD->getDepth());
    return true;
  }
  bool TraverseTemplateName(TemplateName N, bool TraverseQualifier) override {
    if (auto *PD =
            dyn_cast_or_null<TemplateTemplateParmDecl>(N.getAsTemplateDecl()))
      if (!check(PD->getDepth()))
        return false;
    return DynamicRecursiveASTVisitor::TraverseTemplateName(N,
                                                            TraverseQualifier);
  }
  bool VisitSubstTemplateTypeParmType(SubstTemplateTypeParmType *T) override {
    return TraverseType(T->getReplacementType());
  }
};

// Whether the template's associated constraints refer to template parameters
// beyond its own parameter list. True for a CTAD-style clone injected by a
// std::meta::declaration_of splice, which deliberately keeps the source's
// constraint expressions unsubstituted (its own parameters at the source's
// depth, the source class's parameters below them): checking its constraints
// still needs the enclosing specialization's arguments as outer levels, even
// though the rest of the declaration -- parameter types, defaults, body --
// is fully parsed at depth 0 and must not receive them.
bool constraintsReferBeyondOwnParams(const RedeclarableTemplateDecl *Pattern) {
  const TemplateParameterList *TPL = Pattern->getTemplateParameters();
  if (!TPL || TPL->size() == 0)
    return false;

  SmallVector<AssociatedConstraint, 3> AC;
  Pattern->getAssociatedConstraints(AC);
  DeeperTemplateParmRefFinder Finder(TPL->getDepth());
  for (const AssociatedConstraint &C : AC) {
    Finder.TraverseStmt(const_cast<Expr *>(C.ConstraintExpr));
    if (Finder.Match)
      return true;
  }
  return false;
}

Response HandleFunction(Sema &SemaRef, const FunctionDecl *Function,
                        MultiLevelTemplateArgumentList &Result,
                        const FunctionDecl *Pattern, bool RelativeToPrimary,
                        bool ForConstraintInstantiation,
                        bool ForDefaultArgumentSubstitution) {
  // Add template arguments from a function template specialization.
  if (!RelativeToPrimary &&
      Function->getTemplateSpecializationKindForInstantiation() ==
          TSK_ExplicitSpecialization)
    return Response::Done();

  if (!RelativeToPrimary &&
      Function->getTemplateSpecializationKind() == TSK_ExplicitSpecialization) {
    // This is an implicit instantiation of an explicit specialization. We
    // don't get any template arguments from this function but might get
    // some from an enclosing template.
    return Response::UseNextDecl(Function);
  } else if (const TemplateArgumentList *TemplateArgs =
                 Function->getTemplateSpecializationArgs()) {
    // Add the template arguments for this specialization.
    Result.addOuterTemplateArguments(const_cast<FunctionDecl *>(Function),
                                     TemplateArgs->asArray(),
                                     /*Final=*/false);

    if (RelativeToPrimary &&
        (Function->getTemplateSpecializationKind() ==
             TSK_ExplicitSpecialization ||
         (Function->getFriendObjectKind() &&
          !Function->getPrimaryTemplate()->getFriendObjectKind())))
      return Response::UseNextDecl(Function);

    // If this function was instantiated from a specialized member that is
    // a function template, we're done.
    assert(Function->getPrimaryTemplate() && "No function template?");
    if (!ForDefaultArgumentSubstitution &&
        Function->getPrimaryTemplate()->isMemberSpecialization())
      return Response::Done();

    // If this function is a generic lambda specialization, we are done.
    if (!ForConstraintInstantiation &&
        isGenericLambdaCallOperatorOrStaticInvokerSpecialization(Function))
      return Response::Done();

    // If this function template was injected into a class template
    // specialization (rather than instantiated from a member of the class
    // template pattern), its template parameters are at depth 0 and we
    // should not add the enclosing class template's arguments as an
    // additional level. Deduction guides are excluded: their template
    // parameter depth is handled by the CTAD machinery.
    if (FunctionTemplateDecl *FTD = Function->getPrimaryTemplate()) {
      if (!isa<CXXDeductionGuideDecl>(Function) &&
          Sema::isInjectedIntoSpecialization(Function->getDeclContext(), FTD))
        return Response::Done();
    }

  } else if (auto *Template = Function->getDescribedFunctionTemplate()) {
    assert(
        (ForConstraintInstantiation || Result.getNumSubstitutedLevels() == 0) &&
        "Outer template not instantiated?");
    if (ForConstraintInstantiation) {
      for (auto &Inst : llvm::reverse(SemaRef.CodeSynthesisContexts)) {
        if (Inst.Kind == Sema::CodeSynthesisContext::ConstraintsCheck &&
            Inst.Entity == Template) {
          // After CWG2369, the outer templates are not instantiated when
          // checking its associated constraints. So add them back through the
          // synthesis context; this is useful for e.g. nested constraints
          // involving lambdas.
          Result.addOuterTemplateArguments(Template, Inst.template_arguments(),
                                           /*Final=*/false);
          break;
        }
      }
    }

    // If this function template was injected into a class template
    // specialization (rather than instantiated from a member of the class
    // template pattern), it is entirely in the instantiated, depth-0 space:
    // token-injected members are parsed fresh inside the instantiated
    // class, and declaration_of clones bake the source's enclosing
    // arguments into their constraints at splice time. Adding the enclosing
    // class template's arguments as an additional level would clobber the
    // template's own parameters during constraint checking. Deduction
    // guides are excluded: their template parameter depth is handled by the
    // CTAD machinery. The constraintsReferBeyondOwnParams check is a safety
    // net: any remaining constraint written beyond the template's own depth
    // still needs the enclosing arguments.
    if (!isa<CXXDeductionGuideDecl>(Function) &&
        Sema::isInjectedIntoSpecialization(Function->getDeclContext(),
                                           Template) &&
        !constraintsReferBeyondOwnParams(Template))
      return Response::Done();
  }
  // If this is a friend or local declaration and it declares an entity at
  // namespace scope, take arguments from its lexical parent
  // instead of its semantic parent, unless of course the pattern we're
  // instantiating actually comes from the file's context!
  if ((Function->getFriendObjectKind() || Function->isLocalExternDecl()) &&
      Function->getNonTransparentDeclContext()->isFileContext() &&
      (!Pattern || !Pattern->getLexicalDeclContext()->isFileContext())) {
    return Response::ChangeDecl(Function->getLexicalDeclContext());
  }

  if (ForConstraintInstantiation && Function->getFriendObjectKind())
    return Response::ChangeDecl(Function->getLexicalDeclContext());
  return Response::UseNextDecl(Function);
}

Response HandleFunctionTemplateDecl(Sema &SemaRef,
                                    const FunctionTemplateDecl *FTD,
                                    MultiLevelTemplateArgumentList &Result) {
  if (!isa<ClassTemplateSpecializationDecl>(FTD->getDeclContext())) {
    Result.addOuterTemplateArguments(
        const_cast<FunctionTemplateDecl *>(FTD),
        const_cast<FunctionTemplateDecl *>(FTD)->getInjectedTemplateArgs(
            SemaRef.Context),
        /*Final=*/false);

    NestedNameSpecifier NNS = FTD->getTemplatedDecl()->getQualifier();

    for (const Type *Ty = NNS.getKind() == NestedNameSpecifier::Kind::Type
                              ? NNS.getAsType()
                              : nullptr,
                    *NextTy = nullptr;
         Ty && Ty->isInstantiationDependentType();
         Ty = std::exchange(NextTy, nullptr)) {
      if (NestedNameSpecifier P = Ty->getPrefix();
          P.getKind() == NestedNameSpecifier::Kind::Type)
        NextTy = P.getAsType();
      const auto *TSTy = dyn_cast<TemplateSpecializationType>(Ty);
      if (!TSTy)
        continue;

      ArrayRef<TemplateArgument> Arguments = TSTy->template_arguments();
      // Prefer template arguments from the injected-class-type if possible.
      // For example,
      // ```cpp
      // template <class... Pack> struct S {
      //   template <class T> void foo();
      // };
      // template <class... Pack> template <class T>
      //           ^^^^^^^^^^^^^ InjectedTemplateArgs
      //           They're of kind TemplateArgument::Pack, not of
      //           TemplateArgument::Type.
      // void S<Pack...>::foo() {}
      //        ^^^^^^^
      //        TSTy->template_arguments() (which are of PackExpansionType)
      // ```
      // This meets the contract in
      // TreeTransform::TryExpandParameterPacks that the template arguments
      // for unexpanded parameters should be of a Pack kind.
      if (TSTy->isCurrentInstantiation()) {
        auto *RD = TSTy->getCanonicalTypeInternal()->getAsCXXRecordDecl();
        if (ClassTemplateDecl *CTD = RD->getDescribedClassTemplate())
          Arguments = CTD->getInjectedTemplateArgs(SemaRef.Context);
        else if (auto *Specialization =
                     dyn_cast<ClassTemplateSpecializationDecl>(RD))
          Arguments = Specialization->getTemplateInstantiationArgs().asArray();
      }
      Result.addOuterTemplateArguments(
          TSTy->getTemplateName().getAsTemplateDecl(), Arguments,
          /*Final=*/false);
    }
  } else if (!isa<CXXDeductionGuideDecl>(FTD->getTemplatedDecl()) &&
             Sema::isInjectedIntoSpecialization(FTD->getDeclContext(), FTD)) {
    // This function template was injected into a class template
    // specialization. Its template parameters are at depth 0 and we should
    // not add the enclosing class template's arguments.
    // Deduction guides are excluded: their template parameter depth is
    // handled by the CTAD machinery, which walks the enclosing contexts.
    Result.addOuterTemplateArguments(
        const_cast<FunctionTemplateDecl *>(FTD),
        const_cast<FunctionTemplateDecl *>(FTD)->getInjectedTemplateArgs(
            SemaRef.Context),
        /*Final=*/false);
    return Response::Done();
  }

  return Response::ChangeDecl(FTD->getLexicalDeclContext());
}

/// The class that a local class or a closure type was instantiated from.
const CXXRecordDecl *getPatternOfLocalClass(const CXXRecordDecl *Rec) {
  if (!Rec->isLambda())
    return Rec->getInstantiatedFromMemberClass();
  const CXXMethodDecl *Call = Rec->getLambdaCallOperator();
  if (!Call)
    return nullptr;
  const FunctionDecl *Pattern = Call->getInstantiatedFromMemberFunction();
  if (const FunctionTemplateDecl *FTD = Call->getDescribedFunctionTemplate()) {
    const FunctionTemplateDecl *From = FTD->getInstantiatedFromMemberTemplate();
    Pattern = From ? From->getTemplatedDecl() : nullptr;
  }
  return Pattern ? cast<CXXMethodDecl>(Pattern)->getParent() : nullptr;
}

/// The expansion statements that a class is declared in, innermost first.
SmallVector<const ExpansionStmtDecl *, 2>
getEnclosingExpansionStmts(const CXXRecordDecl *Rec) {
  SmallVector<const ExpansionStmtDecl *, 2> Stmts;
  for (const DeclContext *DC = Rec->getDeclContext();
       const auto *Stmt = dyn_cast<ExpansionStmtDecl>(DC); DC = DC->getParent())
    Stmts.push_back(Stmt);
  return Stmts;
}

/// An expansion statement is a level of template parameters for what its body
/// declares, and the declarations that are made for an element are put into the
/// context that the statement is in: add the level that the context does not
/// tell of. Returns whether there is nothing more to add.
bool HandleExpandedStmts(Sema &SemaRef, const CXXRecordDecl *Rec,
                         MultiLevelTemplateArgumentList &Result,
                         bool ForConstraintInstantiation) {
  if (!Rec->getDeclContext()->isFunctionOrMethod() &&
      !isa<ExpansionStmtDecl>(Rec->getDeclContext()))
    return false;
  const CXXRecordDecl *Pattern = getPatternOfLocalClass(Rec);
  // A constraint is not instantiated with the lambda or the class that it is
  // written in: its levels are those of the code as it was parsed.
  if (ForConstraintInstantiation)
    while (const CXXRecordDecl *From =
               Pattern ? getPatternOfLocalClass(Pattern) : nullptr)
      Pattern = From;
  if (!Pattern)
    return false;
  auto Expanded = getEnclosingExpansionStmts(Rec);
  auto Written = getEnclosingExpansionStmts(Pattern);
  if (Written.size() <= Expanded.size())
    return false;

  if (SemaRef.ExpansionStmtIndexPlaceholder.isNull()) {
    ASTContext &Context = SemaRef.Context;
    SemaRef.ExpansionStmtIndexPlaceholder =
        TemplateArgument(Context,
                         llvm::APSInt(llvm::APInt::getZero(
                             Context.getTypeSize(Context.getSizeType()))),
                         Context.getSizeType());
  }
  for (size_t I = Expanded.size(); I != Written.size(); ++I)
    Result.addOuterTemplateArguments(const_cast<CXXRecordDecl *>(Rec),
                                     SemaRef.ExpansionStmtIndexPlaceholder,
                                     /*Final=*/false);
  if (ForConstraintInstantiation)
    return false;

  // What is instantiated is the code that was made for the element: the levels
  // around the statement were substituted before the statement was expanded, or
  // are retained (a statement in a template whose range does not depend on the
  // template is expanded where it is written).
  size_t Same = 0;
  while (Same != Expanded.size() && Expanded[Expanded.size() - 1 - Same] ==
                                        Written[Written.size() - 1 - Same])
    ++Same;
  Result.addOuterRetainedLevels(
      Written[Written.size() - 1 - Same]->getTemplateParm()->getDepth());
  return true;
}

Response HandleRecordDecl(Sema &SemaRef, const CXXRecordDecl *Rec,
                          MultiLevelTemplateArgumentList &Result,
                          ASTContext &Context,
                          bool ForConstraintInstantiation) {
  if (ClassTemplateDecl *ClassTemplate = Rec->getDescribedClassTemplate()) {
    assert(
        (ForConstraintInstantiation || Result.getNumSubstitutedLevels() == 0) &&
        "Outer template not instantiated?");
    if (ClassTemplate->isMemberSpecialization())
      return Response::Done();
    if (ForConstraintInstantiation)
      Result.addOuterTemplateArguments(
          const_cast<CXXRecordDecl *>(Rec),
          ClassTemplate->getInjectedTemplateArgs(SemaRef.Context),
          /*Final=*/false);
  }

  if (const MemberSpecializationInfo *MSInfo =
          Rec->getMemberSpecializationInfo())
    if (MSInfo->getTemplateSpecializationKind() == TSK_ExplicitSpecialization)
      return Response::Done();

  if (auto It = SemaRef.Context.TemplateArgsOfLocalClasses.find(Rec);
      It != SemaRef.Context.TemplateArgsOfLocalClasses.end()) {
    ASTContext::LocalClassTemplateArgs Args = It->second;
    // A constraint is not instantiated with the class: its levels are those of
    // the code as it was parsed, of which the class that this one is made from
    // was given some, the outer ones, or the inner ones and none of those that
    // were retained.
    if (ForConstraintInstantiation)
      for (const CXXRecordDecl *From = Rec->getInstantiatedFromMemberClass();
           From; From = From->getInstantiatedFromMemberClass()) {
        auto Earlier = SemaRef.Context.TemplateArgsOfLocalClasses.find(From);
        if (Earlier == SemaRef.Context.TemplateArgsOfLocalClasses.end())
          continue;
        const ASTContext::LocalClassTemplateArgs &Given = Earlier->second;
        Args.Levels.insert(Given.RetainedOuterLevels ? Args.Levels.begin()
                                                     : Args.Levels.end(),
                           Given.Levels.begin(), Given.Levels.end());
      }
    for (ArrayRef<TemplateArgument> Level : Args.Levels)
      Result.addOuterTemplateArguments(const_cast<CXXRecordDecl *>(Rec), Level,
                                       /*Final=*/false);
    if (Args.RetainedOuterLevels)
      Result.addOuterRetainedLevels(Args.RetainedOuterLevels);
    return Response::Done();
  }

  bool IsFriend = Rec->getFriendObjectKind() ||
                  (Rec->getDescribedClassTemplate() &&
                   Rec->getDescribedClassTemplate()->getFriendObjectKind());
  if (ForConstraintInstantiation && IsFriend &&
      Rec->getNonTransparentDeclContext()->isFileContext()) {
    return Response::ChangeDecl(Rec->getLexicalDeclContext());
  }

  if (HandleExpandedStmts(SemaRef, Rec, Result, ForConstraintInstantiation))
    return Response::Done();

  // This is to make sure we pick up the VarTemplateSpecializationDecl or the
  // TypeAliasTemplateDecl that this lambda is defined inside of.
  if (Rec->isLambda()) {
    if (const Decl *LCD = Rec->getLambdaContextDecl())
      return Response::ChangeDecl(LCD);
    // Retrieve the template arguments for a using alias declaration.
    // This is necessary for constraint checking, since we always keep
    // constraints relative to the primary template.
    if (auto TypeAlias = getEnclosingTypeAliasTemplateDecl(SemaRef);
        ForConstraintInstantiation && TypeAlias) {
      if (isLambdaEnclosedByTypeAliasDecl(Rec->getLambdaCallOperator(),
                                          TypeAlias.PrimaryTypeAliasDecl)) {
        Result.addOuterTemplateArguments(TypeAlias.Template,
                                         TypeAlias.AssociatedTemplateArguments,
                                         /*Final=*/false);
        // Visit the parent of the current type alias declaration rather than
        // the lambda thereof.
        // E.g., in the following example:
        // struct S {
        //  template <class> using T = decltype([]<Concept> {} ());
        // };
        // void foo() {
        //   S::T var;
        // }
        // The instantiated lambda expression (which we're visiting at 'var')
        // has a function DeclContext 'foo' rather than the Record DeclContext
        // S. This seems to be an oversight to me that we may want to set a
        // Sema Context from the CXXScopeSpec before substituting into T.
        return Response::ChangeDecl(TypeAlias.Template->getDeclContext());
      }
    }
  }

  return Response::UseNextDecl(Rec);
}

/// The closure type of a lambda-expression in the declaration of a generic
/// lambda (its trailing return type) is in the call operator that is a template
/// or, in the body of a do-expression, in the closure type of the generic
/// lambda while the declaration is substituted: the call operator that is made
/// with the arguments is not there yet, and the substitution has them.
void HandleDeclarationOfGenericLambda(Sema &SemaRef, const Decl *CurDecl,
                                      const Decl *Inner,
                                      MultiLevelTemplateArgumentList &Result) {
  if (!Inner)
    return;
  const FunctionTemplateDecl *Template = nullptr;
  if (const auto *Rec = dyn_cast<CXXRecordDecl>(CurDecl)) {
    if (Rec->isGenericLambda() &&
        (isa<CXXRecordDecl>(Inner) ||
         (isa<FunctionDecl>(Inner) &&
          isDoExprBodyContext(cast<FunctionDecl>(Inner)))) &&
        Inner->getDeclContext()->getRedeclContext() == Rec)
      Template = Rec->getLambdaCallOperator()->getDescribedFunctionTemplate();
  } else if (const auto *Method = dyn_cast<CXXMethodDecl>(CurDecl);
             Method && isLambdaCallOperator(Method)) {
    Template = Method->getDescribedFunctionTemplate();
  }
  if (!Template)
    return;
  for (auto &Inst : llvm::reverse(SemaRef.CodeSynthesisContexts)) {
    if (Inst.Kind !=
            Sema::CodeSynthesisContext::DeducedTemplateArgumentSubstitution &&
        Inst.Kind !=
            Sema::CodeSynthesisContext::ExplicitTemplateArgumentSubstitution)
      continue;
    const auto *Substituted =
        dyn_cast_or_null<FunctionTemplateDecl>(Inst.Entity);
    if (!Substituted || !declaresSameEntity(Substituted, Template))
      continue;
    Result.addOuterTemplateArguments(
        const_cast<FunctionTemplateDecl *>(Substituted),
        Inst.template_arguments(), /*Final=*/false);
    return;
  }
}

Response HandleImplicitConceptSpecializationDecl(
    const ImplicitConceptSpecializationDecl *CSD,
    MultiLevelTemplateArgumentList &Result) {
  Result.addOuterTemplateArguments(
      const_cast<ImplicitConceptSpecializationDecl *>(CSD),
      CSD->getTemplateArguments(),
      /*Final=*/false);
  return Response::UseNextDecl(CSD);
}

Response HandleGenericDeclContext(const Decl *CurDecl) {
  return Response::UseNextDecl(CurDecl);
}
} // namespace TemplateInstArgsHelpers
} // namespace

bool Sema::isInjectedIntoSpecialization(
    const DeclContext *DC, const RedeclarableTemplateDecl *Pattern) {
  const auto *Spec = dyn_cast_or_null<ClassTemplateSpecializationDecl>(DC);
  if (!Spec || !Pattern)
    return false;

  // The function of the body of a variable template that is a member of the
  // class template (buildHiddenBodyContext) is in no lookup, and it is not
  // injected: it is made when the variable template is specialized, in the
  // class that the specialization is a member of, and what its body declares
  // names the parameters of the class as much as those of the variable
  // template. The arguments of the class are the outer levels.
  if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(Pattern))
    if (FTD->getTemplatedDecl()->isDoExprBody())
      return false;

  // A member instantiated from the class template pattern keeps a link back to
  // it; an injected one never had a counterpart in the pattern.
  if (Pattern->getInstantiatedFromMemberTemplate())
    return false;

  // That link is not set yet while an out-of-line definition is being matched
  // against its in-class declaration, so consult the pattern directly: an
  // injected member is precisely one that the pattern never declared.
  DeclarationName Name = Pattern->getDeclName();
  if (!Name)
    return false;

  ClassTemplateDecl *CTD = Spec->getSpecializedTemplate();
  if (!CTD)
    return false;

  const CXXRecordDecl *PatternRD = CTD->getTemplatedDecl();
  return PatternRD && PatternRD->lookup(Name).empty();
}

MultiLevelTemplateArgumentList Sema::getTemplateInstantiationArgs(
    const NamedDecl *ND, const DeclContext *DC, bool Final,
    std::optional<ArrayRef<TemplateArgument>> Innermost, bool RelativeToPrimary,
    const FunctionDecl *Pattern, bool ForConstraintInstantiation,
    bool SkipForSpecialization, bool ForDefaultArgumentSubstitution) {
  assert((ND || DC) && "Can't find arguments for a decl if one isn't provided");
  // Accumulate the set of template argument lists in this structure.
  MultiLevelTemplateArgumentList Result;

  using namespace TemplateInstArgsHelpers;
  const Decl *CurDecl = ND;
  // What is in \c CurDecl, and is on the way out from the declaration.
  const Decl *Inner = nullptr;

  if (Innermost) {
    Result.addOuterTemplateArguments(const_cast<NamedDecl *>(ND), *Innermost,
                                     Final);
    // Populate placeholder template arguments for TemplateTemplateParmDecls.
    // This is essential for the case e.g.
    //
    // template <class> concept Concept = false;
    // template <template <Concept C> class T> void foo(T<int>)
    //
    // where parameter C has a depth of 1 but the substituting argument `int`
    // has a depth of 0.
    if (const auto *TTP = dyn_cast<TemplateTemplateParmDecl>(CurDecl))
      HandleDefaultTempArgIntoTempTempParam(TTP, Result);
    CurDecl = DC ? Decl::castFromDeclContext(DC)
                 : Response::UseNextDecl(CurDecl).NextDecl;
  } else if (!CurDecl)
    CurDecl = Decl::castFromDeclContext(DC);

  while (!CurDecl->isFileContextDecl()) {
    Response R;
    if (ForConstraintInstantiation)
      HandleDeclarationOfGenericLambda(*this, CurDecl, Inner, Result);
    Inner = CurDecl;
    if (const auto *VarTemplSpec =
            dyn_cast<VarTemplateSpecializationDecl>(CurDecl)) {
      R = HandleVarTemplateSpec(VarTemplSpec, Result, SkipForSpecialization);
    } else if (const auto *PartialClassTemplSpec =
                   dyn_cast<ClassTemplatePartialSpecializationDecl>(CurDecl)) {
      R = HandlePartialClassTemplateSpec(PartialClassTemplSpec, Result,
                                         SkipForSpecialization);
    } else if (const auto *ClassTemplSpec =
                   dyn_cast<ClassTemplateSpecializationDecl>(CurDecl)) {
      R = HandleClassTemplateSpec(ClassTemplSpec, Result,
                                  SkipForSpecialization);
    } else if (const auto *Function = dyn_cast<FunctionDecl>(CurDecl)) {
      R = HandleFunction(*this, Function, Result, Pattern, RelativeToPrimary,
                         ForConstraintInstantiation,
                         ForDefaultArgumentSubstitution);
    } else if (const auto *Rec = dyn_cast<CXXRecordDecl>(CurDecl)) {
      R = HandleRecordDecl(*this, Rec, Result, Context,
                           ForConstraintInstantiation);
    } else if (const auto *CSD =
                   dyn_cast<ImplicitConceptSpecializationDecl>(CurDecl)) {
      R = HandleImplicitConceptSpecializationDecl(CSD, Result);
    } else if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(CurDecl)) {
      R = HandleFunctionTemplateDecl(*this, FTD, Result);
    } else if (const auto *CTD = dyn_cast<ClassTemplateDecl>(CurDecl)) {
      R = Response::ChangeDecl(CTD->getLexicalDeclContext());
    } else if (!isa<DeclContext>(CurDecl)) {
      R = Response::DontClearRelativeToPrimaryNextDecl(CurDecl);
      if (const auto *TTP = dyn_cast<TemplateTemplateParmDecl>(CurDecl)) {
        R = HandleDefaultTempArgIntoTempTempParam(TTP, Result);
      }
    } else {
      R = HandleGenericDeclContext(CurDecl);
    }

    if (R.IsDone)
      return Result;
    if (R.ClearRelativeToPrimary)
      RelativeToPrimary = false;
    assert(R.NextDecl);
    CurDecl = R.NextDecl;
  }
  return Result;
}

bool Sema::CodeSynthesisContext::isInstantiationRecord() const {
  switch (Kind) {
  case TemplateInstantiation:
  case ExceptionSpecInstantiation:
  case DefaultTemplateArgumentInstantiation:
  case DefaultFunctionArgumentInstantiation:
  case ExplicitTemplateArgumentSubstitution:
  case DeducedTemplateArgumentSubstitution:
  case PriorTemplateArgumentSubstitution:
  case ConstraintsCheck:
  case NestedRequirementConstraintsCheck:
  case ExpansionStmtInstantiation:
    return true;

  case RequirementInstantiation:
  case RequirementParameterInstantiation:
  case DefaultTemplateArgumentChecking:
  case DeclaringSpecialMember:
  case DeclaringImplicitEqualityComparison:
  case DefiningSynthesizedFunction:
  case ExceptionSpecEvaluation:
  case ConstraintSubstitution:
  case ParameterMappingSubstitution:
  case ConstraintNormalization:
  case RewritingOperatorAsSpaceship:
  case InitializingStructuredBinding:
  case MarkingClassDllexported:
  case BuildingBuiltinDumpStructCall:
  case LambdaExpressionSubstitution:
  case BuildingDeductionGuides:
  case TypeAliasTemplateInstantiation:
  case PartialOrderingTTP:
  case PatternMatchingExpansion:
    return false;

  // This function should never be called when Kind's value is Memoization.
  case Memoization:
    break;
  }

  llvm_unreachable("Invalid SynthesisKind!");
}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, CodeSynthesisContext::SynthesisKind Kind,
    SourceLocation PointOfInstantiation, SourceRange InstantiationRange,
    Decl *Entity, NamedDecl *Template, ArrayRef<TemplateArgument> TemplateArgs)
    : SemaRef(SemaRef) {
  // Don't allow further instantiation if a fatal error and an uncompilable
  // error have occurred. Any diagnostics we might have raised will not be
  // visible, and we do not need to construct a correct AST.
  if (SemaRef.Diags.hasFatalErrorOccurred() &&
      SemaRef.hasUncompilableErrorOccurred()) {
    Invalid = true;
    return;
  }

  CodeSynthesisContext Inst;
  Inst.Kind = Kind;
  Inst.PointOfInstantiation = PointOfInstantiation;
  Inst.Entity = Entity;
  Inst.Template = Template;
  Inst.TemplateArgs = TemplateArgs.data();
  Inst.NumTemplateArgs = TemplateArgs.size();
  Inst.InstantiationRange = InstantiationRange;
  Inst.InConstraintSubstitution =
      Inst.Kind == CodeSynthesisContext::ConstraintSubstitution;
  Inst.InParameterMappingSubstitution =
      Inst.Kind == CodeSynthesisContext::ParameterMappingSubstitution;
  if (!SemaRef.CodeSynthesisContexts.empty()) {
    Inst.InConstraintSubstitution |=
        SemaRef.CodeSynthesisContexts.back().InConstraintSubstitution;
    Inst.InParameterMappingSubstitution |=
        SemaRef.CodeSynthesisContexts.back().InParameterMappingSubstitution;
  }

  Invalid = SemaRef.pushCodeSynthesisContext(Inst);
  if (!Invalid)
    atTemplateBegin(SemaRef.TemplateInstCallbacks, SemaRef, Inst);
}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, Decl *Entity,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(SemaRef,
                            CodeSynthesisContext::TemplateInstantiation,
                            PointOfInstantiation, InstantiationRange, Entity) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, FunctionDecl *Entity,
    ExceptionSpecification, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::ExceptionSpecInstantiation,
          PointOfInstantiation, InstantiationRange, Entity) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, TemplateParameter Param,
    TemplateDecl *Template, ArrayRef<TemplateArgument> TemplateArgs,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef,
          CodeSynthesisContext::DefaultTemplateArgumentInstantiation,
          PointOfInstantiation, InstantiationRange, getAsNamedDecl(Param),
          Template, TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    FunctionTemplateDecl *FunctionTemplate,
    ArrayRef<TemplateArgument> TemplateArgs,
    CodeSynthesisContext::SynthesisKind Kind, SourceRange InstantiationRange)
    : InstantiatingTemplate(SemaRef, Kind, PointOfInstantiation,
                            InstantiationRange, FunctionTemplate, nullptr,
                            TemplateArgs) {
  assert(Kind == CodeSynthesisContext::ExplicitTemplateArgumentSubstitution ||
         Kind == CodeSynthesisContext::DeducedTemplateArgumentSubstitution ||
         Kind == CodeSynthesisContext::BuildingDeductionGuides);
}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, TemplateDecl *Template,
    ArrayRef<TemplateArgument> TemplateArgs, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::DeducedTemplateArgumentSubstitution,
          PointOfInstantiation, InstantiationRange, Template, nullptr,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    ClassTemplatePartialSpecializationDecl *PartialSpec,
    ArrayRef<TemplateArgument> TemplateArgs, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::DeducedTemplateArgumentSubstitution,
          PointOfInstantiation, InstantiationRange, PartialSpec, nullptr,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    VarTemplatePartialSpecializationDecl *PartialSpec,
    ArrayRef<TemplateArgument> TemplateArgs, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::DeducedTemplateArgumentSubstitution,
          PointOfInstantiation, InstantiationRange, PartialSpec, nullptr,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, ParmVarDecl *Param,
    ArrayRef<TemplateArgument> TemplateArgs, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef,
          CodeSynthesisContext::DefaultFunctionArgumentInstantiation,
          PointOfInstantiation, InstantiationRange, Param, nullptr,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, NamedDecl *Template,
    NonTypeTemplateParmDecl *Param, ArrayRef<TemplateArgument> TemplateArgs,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef,
          CodeSynthesisContext::PriorTemplateArgumentSubstitution,
          PointOfInstantiation, InstantiationRange, Param, Template,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, NamedDecl *Template,
    TemplateTemplateParmDecl *Param, ArrayRef<TemplateArgument> TemplateArgs,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef,
          CodeSynthesisContext::PriorTemplateArgumentSubstitution,
          PointOfInstantiation, InstantiationRange, Param, Template,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    TypeAliasTemplateDecl *Entity, ArrayRef<TemplateArgument> TemplateArgs,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::TypeAliasTemplateInstantiation,
          PointOfInstantiation, InstantiationRange, /*Entity=*/Entity,
          /*Template=*/nullptr, TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, TemplateDecl *Template,
    NamedDecl *Param, ArrayRef<TemplateArgument> TemplateArgs,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::DefaultTemplateArgumentChecking,
          PointOfInstantiation, InstantiationRange, Param, Template,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    concepts::Requirement *Req, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::RequirementInstantiation,
          PointOfInstantiation, InstantiationRange, /*Entity=*/nullptr,
          /*Template=*/nullptr, /*TemplateArgs=*/{}) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    CXXExpansionStmt *ExpansionStmt, ArrayRef<TemplateArgument> TArgs,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::ExpansionStmtInstantiation,
          PointOfInstantiation, InstantiationRange, /*Entity=*/nullptr,
          /*Template=*/nullptr, /*TemplateArgs=*/TArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    concepts::NestedRequirement *Req, ConstraintsCheck,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::NestedRequirementConstraintsCheck,
          PointOfInstantiation, InstantiationRange, /*Entity=*/nullptr,
          /*Template=*/nullptr, /*TemplateArgs=*/{}) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, const RequiresExpr *RE,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::RequirementParameterInstantiation,
          PointOfInstantiation, InstantiationRange, /*Entity=*/nullptr,
          /*Template=*/nullptr, /*TemplateArgs=*/{}) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    ConstraintsCheck, NamedDecl *Template,
    ArrayRef<TemplateArgument> TemplateArgs, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::ConstraintsCheck,
          PointOfInstantiation, InstantiationRange, Template, nullptr,
          TemplateArgs) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, ConstraintSubstitution,
    NamedDecl *Template, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::ConstraintSubstitution,
          PointOfInstantiation, InstantiationRange, Template, nullptr, {}) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    ConstraintNormalization, NamedDecl *Template,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::ConstraintNormalization,
          PointOfInstantiation, InstantiationRange, Template) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation,
    ParameterMappingSubstitution, NamedDecl *Template,
    SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::ParameterMappingSubstitution,
          PointOfInstantiation, InstantiationRange, Template) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation PointOfInstantiation, TemplateDecl *Entity,
    BuildingDeductionGuidesTag, SourceRange InstantiationRange)
    : InstantiatingTemplate(
          SemaRef, CodeSynthesisContext::BuildingDeductionGuides,
          PointOfInstantiation, InstantiationRange, Entity) {}

Sema::InstantiatingTemplate::InstantiatingTemplate(
    Sema &SemaRef, SourceLocation ArgLoc, PartialOrderingTTP,
    TemplateDecl *PArg, SourceRange InstantiationRange)
    : InstantiatingTemplate(SemaRef, CodeSynthesisContext::PartialOrderingTTP,
                            ArgLoc, InstantiationRange, PArg) {}

bool Sema::pushCodeSynthesisContext(CodeSynthesisContext Ctx) {
  // What is synthesized within a constraint substitution (the lambda of a
  // requires-expression, say) is part of it: its names of function parameters
  // are instantiated where they are first met (see
  // TemplateInstantiator::TransformDecl), as the names of the substitution
  // itself are. A context that is not made by InstantiatingTemplate has not
  // inherited the flags, and the parameter was not found in the scope.
  if (!CodeSynthesisContexts.empty()) {
    Ctx.InConstraintSubstitution |=
        CodeSynthesisContexts.back().InConstraintSubstitution;
    Ctx.InParameterMappingSubstitution |=
        CodeSynthesisContexts.back().InParameterMappingSubstitution;
  }

  if (!Ctx.isInstantiationRecord()) {
    ++NonInstantiationEntries;
  } else {
    assert(SemaRef.NonInstantiationEntries <=
           SemaRef.CodeSynthesisContexts.size());
    if ((SemaRef.CodeSynthesisContexts.size() -
         SemaRef.NonInstantiationEntries) >
        SemaRef.getLangOpts().InstantiationDepth) {
      SemaRef.Diag(Ctx.PointOfInstantiation,
                   diag::err_template_recursion_depth_exceeded)
          << SemaRef.getLangOpts().InstantiationDepth << Ctx.InstantiationRange;
      SemaRef.Diag(Ctx.PointOfInstantiation,
                   diag::note_template_recursion_depth)
          << SemaRef.getLangOpts().InstantiationDepth;
      return true;
    }
  }

  CodeSynthesisContexts.push_back(Ctx);

  // Check to see if we're low on stack space. We can't do anything about this
  // from here, but we can at least warn the user.
  StackHandler.warnOnStackNearlyExhausted(Ctx.PointOfInstantiation);
  return false;
}

void Sema::popCodeSynthesisContext() {
  auto &Active = CodeSynthesisContexts.back();
  if (!Active.isInstantiationRecord()) {
    assert(NonInstantiationEntries > 0);
    --NonInstantiationEntries;
  }

  // Name lookup no longer looks in this template's defining module.
  assert(CodeSynthesisContexts.size() >=
             CodeSynthesisContextLookupModules.size() &&
         "forgot to remove a lookup module for a template instantiation");
  if (CodeSynthesisContexts.size() ==
      CodeSynthesisContextLookupModules.size()) {
    if (Module *M = CodeSynthesisContextLookupModules.back())
      LookupModulesCache.erase(M);
    CodeSynthesisContextLookupModules.pop_back();
  }

  // If we've left the code synthesis context for the current context stack,
  // stop remembering that we've emitted that stack.
  if (CodeSynthesisContexts.size() ==
      LastEmittedCodeSynthesisContextDepth)
    LastEmittedCodeSynthesisContextDepth = 0;

  CodeSynthesisContexts.pop_back();
}

void Sema::InstantiatingTemplate::Clear() {
  if (!Invalid) {
    atTemplateEnd(SemaRef.TemplateInstCallbacks, SemaRef,
                  SemaRef.CodeSynthesisContexts.back());

    SemaRef.popCodeSynthesisContext();
    Invalid = true;
  }
}

static std::string convertCallArgsToString(Sema &S,
                                           llvm::ArrayRef<const Expr *> Args) {
  std::string Result;
  llvm::raw_string_ostream OS(Result);
  llvm::ListSeparator Comma;
  for (const Expr *Arg : Args) {
    OS << Comma;
    Arg->IgnoreParens()->printPretty(OS, nullptr,
                                     S.Context.getPrintingPolicy());
  }
  return Result;
}

void Sema::PrintInstantiationStack(InstantiationContextDiagFuncRef DiagFunc) {
  // Determine which template instantiations to skip, if any.
  unsigned SkipStart = CodeSynthesisContexts.size(), SkipEnd = SkipStart;
  unsigned Limit = Diags.getTemplateBacktraceLimit();
  if (Limit && Limit < CodeSynthesisContexts.size()) {
    SkipStart = Limit / 2 + Limit % 2;
    SkipEnd = CodeSynthesisContexts.size() - Limit / 2;
  }

  // FIXME: In all of these cases, we need to show the template arguments
  unsigned InstantiationIdx = 0;
  for (SmallVectorImpl<CodeSynthesisContext>::reverse_iterator
         Active = CodeSynthesisContexts.rbegin(),
         ActiveEnd = CodeSynthesisContexts.rend();
       Active != ActiveEnd;
       ++Active, ++InstantiationIdx) {
    // Skip this instantiation?
    if (InstantiationIdx >= SkipStart && InstantiationIdx < SkipEnd) {
      if (InstantiationIdx == SkipStart) {
        // Note that we're skipping instantiations.
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_instantiation_contexts_suppressed)
                     << unsigned(CodeSynthesisContexts.size() - Limit));
      }
      continue;
    }

    switch (Active->Kind) {
    case CodeSynthesisContext::TemplateInstantiation: {
      Decl *D = Active->Entity;
      if (CXXRecordDecl *Record = dyn_cast<CXXRecordDecl>(D)) {
        unsigned DiagID = diag::note_template_member_class_here;
        if (isa<ClassTemplateSpecializationDecl>(Record))
          DiagID = diag::note_template_class_instantiation_here;
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(DiagID) << Record << Active->InstantiationRange);
      } else if (FunctionDecl *Function = dyn_cast<FunctionDecl>(D)) {
        unsigned DiagID;
        if (Function->getPrimaryTemplate())
          DiagID = diag::note_function_template_spec_here;
        else
          DiagID = diag::note_template_member_function_here;
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(DiagID) << Function << Active->InstantiationRange);
      } else if (VarDecl *VD = dyn_cast<VarDecl>(D)) {
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(VD->isStaticDataMember()
                           ? diag::note_template_static_data_member_def_here
                           : diag::note_template_variable_def_here)
                     << VD << Active->InstantiationRange);
      } else if (EnumDecl *ED = dyn_cast<EnumDecl>(D)) {
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_template_enum_def_here)
                     << ED << Active->InstantiationRange);
      } else if (FieldDecl *FD = dyn_cast<FieldDecl>(D)) {
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_template_nsdmi_here)
                     << FD << Active->InstantiationRange);
      } else if (ClassTemplateDecl *CTD = dyn_cast<ClassTemplateDecl>(D)) {
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_template_class_instantiation_here)
                     << CTD << Active->InstantiationRange);
      }
      break;
    }

    case CodeSynthesisContext::DefaultTemplateArgumentInstantiation: {
      TemplateDecl *Template = cast<TemplateDecl>(Active->Template);
      SmallString<128> TemplateArgsStr;
      llvm::raw_svector_ostream OS(TemplateArgsStr);
      Template->printName(OS, getPrintingPolicy());
      printTemplateArgumentList(OS, Active->template_arguments(),
                                getPrintingPolicy());
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_default_arg_instantiation_here)
                   << OS.str() << Active->InstantiationRange);
      break;
    }

    case CodeSynthesisContext::ExplicitTemplateArgumentSubstitution: {
      FunctionTemplateDecl *FnTmpl = cast<FunctionTemplateDecl>(Active->Entity);
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_explicit_template_arg_substitution_here)
                   << FnTmpl
                   << getTemplateArgumentBindingsText(
                          FnTmpl->getTemplateParameters(), Active->TemplateArgs,
                          Active->NumTemplateArgs)
                   << Active->InstantiationRange);
      break;
    }

    case CodeSynthesisContext::DeducedTemplateArgumentSubstitution: {
      if (FunctionTemplateDecl *FnTmpl =
              dyn_cast<FunctionTemplateDecl>(Active->Entity)) {
        DiagFunc(
            Active->PointOfInstantiation,
            PDiag(diag::note_function_template_deduction_instantiation_here)
                << FnTmpl
                << getTemplateArgumentBindingsText(
                       FnTmpl->getTemplateParameters(), Active->TemplateArgs,
                       Active->NumTemplateArgs)
                << Active->InstantiationRange);
      } else {
        bool IsVar = isa<VarTemplateDecl>(Active->Entity) ||
                     isa<VarTemplateSpecializationDecl>(Active->Entity);
        bool IsTemplate = false;
        TemplateParameterList *Params;
        if (auto *D = dyn_cast<TemplateDecl>(Active->Entity)) {
          IsTemplate = true;
          Params = D->getTemplateParameters();
        } else if (auto *D = dyn_cast<ClassTemplatePartialSpecializationDecl>(
                       Active->Entity)) {
          Params = D->getTemplateParameters();
        } else if (auto *D = dyn_cast<VarTemplatePartialSpecializationDecl>(
                       Active->Entity)) {
          Params = D->getTemplateParameters();
        } else {
          llvm_unreachable("unexpected template kind");
        }

        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_deduced_template_arg_substitution_here)
                     << IsVar << IsTemplate << cast<NamedDecl>(Active->Entity)
                     << getTemplateArgumentBindingsText(Params,
                                                        Active->TemplateArgs,
                                                        Active->NumTemplateArgs)
                     << Active->InstantiationRange);
      }
      break;
    }

    case CodeSynthesisContext::DefaultFunctionArgumentInstantiation: {
      ParmVarDecl *Param = cast<ParmVarDecl>(Active->Entity);
      FunctionDecl *FD = cast<FunctionDecl>(Param->getDeclContext());

      SmallString<128> TemplateArgsStr;
      llvm::raw_svector_ostream OS(TemplateArgsStr);
      FD->printName(OS, getPrintingPolicy());
      printTemplateArgumentList(OS, Active->template_arguments(),
                                getPrintingPolicy());
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_default_function_arg_instantiation_here)
                   << OS.str() << Active->InstantiationRange);
      break;
    }

    case CodeSynthesisContext::PriorTemplateArgumentSubstitution: {
      NamedDecl *Parm = cast<NamedDecl>(Active->Entity);
      std::string Name;
      if (!Parm->getName().empty())
        Name = std::string(" '") + Parm->getName().str() + "'";

      TemplateParameterList *TemplateParams = nullptr;
      if (TemplateDecl *Template = dyn_cast<TemplateDecl>(Active->Template))
        TemplateParams = Template->getTemplateParameters();
      else
        TemplateParams =
          cast<ClassTemplatePartialSpecializationDecl>(Active->Template)
                                                      ->getTemplateParameters();
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_prior_template_arg_substitution)
                   << isa<TemplateTemplateParmDecl>(Parm) << Name
                   << getTemplateArgumentBindingsText(TemplateParams,
                                                      Active->TemplateArgs,
                                                      Active->NumTemplateArgs)
                   << Active->InstantiationRange);
      break;
    }

    case CodeSynthesisContext::DefaultTemplateArgumentChecking: {
      TemplateParameterList *TemplateParams = nullptr;
      if (TemplateDecl *Template = dyn_cast<TemplateDecl>(Active->Template))
        TemplateParams = Template->getTemplateParameters();
      else
        TemplateParams =
          cast<ClassTemplatePartialSpecializationDecl>(Active->Template)
                                                      ->getTemplateParameters();

      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_template_default_arg_checking)
                   << getTemplateArgumentBindingsText(TemplateParams,
                                                      Active->TemplateArgs,
                                                      Active->NumTemplateArgs)
                   << Active->InstantiationRange);
      break;
    }

    case CodeSynthesisContext::ExceptionSpecEvaluation:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_evaluating_exception_spec_here)
                   << cast<FunctionDecl>(Active->Entity));
      break;

    case CodeSynthesisContext::ExceptionSpecInstantiation:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_template_exception_spec_instantiation_here)
                   << cast<FunctionDecl>(Active->Entity)
                   << Active->InstantiationRange);
      break;

    case CodeSynthesisContext::RequirementInstantiation:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_template_requirement_instantiation_here)
                   << Active->InstantiationRange);
      break;
    case CodeSynthesisContext::RequirementParameterInstantiation:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_template_requirement_params_instantiation_here)
                   << Active->InstantiationRange);
      break;

    case CodeSynthesisContext::NestedRequirementConstraintsCheck:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_nested_requirement_here)
                   << Active->InstantiationRange);
      break;

    case CodeSynthesisContext::DeclaringSpecialMember:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_in_declaration_of_implicit_special_member)
                   << cast<CXXRecordDecl>(Active->Entity)
                   << Active->SpecialMember);
      break;

    case CodeSynthesisContext::DeclaringImplicitEqualityComparison:
      DiagFunc(
          Active->Entity->getLocation(),
          PDiag(diag::note_in_declaration_of_implicit_equality_comparison));
      break;

    case CodeSynthesisContext::DefiningSynthesizedFunction: {
      // FIXME: For synthesized functions that are not defaulted,
      // produce a note.
      auto *FD = dyn_cast<FunctionDecl>(Active->Entity);
      // Note: if FD is nullptr currently setting DFK to DefaultedFunctionKind()
      // will ensure that DFK.isComparison() is false. This is important because
      // we will uncondtionally dereference FD in the else if.
      DefaultedFunctionKind DFK =
          FD ? getDefaultedFunctionKind(FD) : DefaultedFunctionKind();
      if (DFK.isSpecialMember()) {
        auto *MD = cast<CXXMethodDecl>(FD);
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_member_synthesized_at)
                     << MD->isExplicitlyDefaulted() << DFK.asSpecialMember()
                     << Context.getCanonicalTagType(MD->getParent()));
      } else if (DFK.isComparison()) {
        QualType RecordType = FD->getParamDecl(0)
                                  ->getType()
                                  .getNonReferenceType()
                                  .getUnqualifiedType();
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_comparison_synthesized_at)
                     << (int)DFK.asComparison() << RecordType);
      }
      break;
    }

    case CodeSynthesisContext::RewritingOperatorAsSpaceship:
      DiagFunc(Active->Entity->getLocation(),
               PDiag(diag::note_rewriting_operator_as_spaceship));
      break;

    case CodeSynthesisContext::InitializingStructuredBinding:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_in_binding_decl_init)
                   << cast<BindingDecl>(Active->Entity));
      break;

    case CodeSynthesisContext::MarkingClassDllexported:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_due_to_dllexported_class)
                   << cast<CXXRecordDecl>(Active->Entity)
                   << !getLangOpts().CPlusPlus11);
      break;

    case CodeSynthesisContext::BuildingBuiltinDumpStructCall:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_building_builtin_dump_struct_call)
                   << convertCallArgsToString(
                          *this, llvm::ArrayRef(Active->CallArgs,
                                                Active->NumCallArgs)));
      break;

    case CodeSynthesisContext::Memoization:
      break;

    case CodeSynthesisContext::LambdaExpressionSubstitution:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_lambda_substitution_here));
      break;
    case CodeSynthesisContext::ConstraintsCheck: {
      unsigned DiagID = 0;
      if (!Active->Entity) {
        DiagFunc(Active->PointOfInstantiation,
                 PDiag(diag::note_nested_requirement_here)
                     << Active->InstantiationRange);
        break;
      }
      if (isa<ConceptDecl>(Active->Entity))
        DiagID = diag::note_concept_specialization_here;
      else if (isa<TemplateDecl>(Active->Entity))
        DiagID = diag::note_checking_constraints_for_template_id_here;
      else if (isa<VarTemplatePartialSpecializationDecl>(Active->Entity))
        DiagID = diag::note_checking_constraints_for_var_spec_id_here;
      else if (isa<ClassTemplatePartialSpecializationDecl>(Active->Entity))
        DiagID = diag::note_checking_constraints_for_class_spec_id_here;
      else {
        assert(isa<FunctionDecl>(Active->Entity));
        DiagID = diag::note_checking_constraints_for_function_here;
      }
      SmallString<128> TemplateArgsStr;
      llvm::raw_svector_ostream OS(TemplateArgsStr);
      cast<NamedDecl>(Active->Entity)->printName(OS, getPrintingPolicy());
      if (!isa<FunctionDecl>(Active->Entity)) {
        printTemplateArgumentList(OS, Active->template_arguments(),
                                  getPrintingPolicy());
      }
      DiagFunc(Active->PointOfInstantiation,
               PDiag(DiagID) << OS.str() << Active->InstantiationRange);
      break;
    }
    case CodeSynthesisContext::ConstraintSubstitution:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_constraint_substitution_here)
                   << Active->InstantiationRange);
      break;
    case CodeSynthesisContext::ConstraintNormalization:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_constraint_normalization_here)
                   << cast<NamedDecl>(Active->Entity)
                   << Active->InstantiationRange);
      break;
    case CodeSynthesisContext::ParameterMappingSubstitution:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_parameter_mapping_substitution_here)
                   << Active->InstantiationRange);
      break;
    case CodeSynthesisContext::BuildingDeductionGuides:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_building_deduction_guide_here));
      break;
    case CodeSynthesisContext::TypeAliasTemplateInstantiation:
      // Workaround for a workaround: don't produce a note if we are merely
      // instantiating some other template which contains this alias template.
      // This would be redundant either with the error itself, or some other
      // context note attached to it.
      if (Active->NumTemplateArgs == 0)
        break;
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_template_type_alias_instantiation_here)
                   << cast<TypeAliasTemplateDecl>(Active->Entity)
                   << Active->InstantiationRange);
      break;
    case CodeSynthesisContext::PartialOrderingTTP:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_template_arg_template_params_mismatch));
      if (SourceLocation ParamLoc = Active->Entity->getLocation();
          ParamLoc.isValid())
        DiagFunc(ParamLoc, PDiag(diag::note_template_prev_declaration)
                               << /*isTemplateTemplateParam=*/true
                               << Active->InstantiationRange);
      break;
    case CodeSynthesisContext::ExpansionStmtInstantiation:
      DiagFunc(Active->PointOfInstantiation,
               PDiag(diag::note_expansion_stmt_instantiation_here));
      break;
    case CodeSynthesisContext::PatternMatchingExpansion:
      break;
    }
  }
}

//===----------------------------------------------------------------------===/
// Template Instantiation for Types
//===----------------------------------------------------------------------===/
namespace {

  class TemplateInstantiator : public TreeTransform<TemplateInstantiator> {
    const MultiLevelTemplateArgumentList &TemplateArgs;
    SourceLocation Loc;
    DeclarationName Entity;
    // Whether to evaluate the C++20 constraints or simply substitute into them.
    bool EvaluateConstraints = true;
    bool EvaluateLambdaConstraint = false;
    // Whether Substitution was Incomplete, that is, we tried to substitute in
    // any user provided template arguments which were null.
    bool IsIncomplete = false;
    // Whether an incomplete substituion should be treated as an error.
    bool BailOutOnIncomplete;

    // CWG2770: Function parameters should be instantiated when they are
    // needed by a satisfaction check of an atomic constraint or
    // (recursively) by another function parameter.
    bool maybeInstantiateFunctionParameterToScope(ParmVarDecl *OldParm);

    /// Whether the code that is transformed is a copy of the handler of a case
    /// condition. The initializer of a variable is substituted by another
    /// instantiator than the one of the statement that declares it, and that
    /// one has not entered the copy: the state of Sema is what they share.
    bool copiesCaseCode() const {
      return CaseCopyDepth || SemaRef.isCopyingCaseCode();
    }

    /// Whether the entities that this instantiator declares (a closure type, a
    /// local class, a variable with static storage duration) are shared with
    /// the copies of the handler that they are in, where they are one entity
    /// (see EntityOfCopies). The code is a copy of a handler however deep in it
    /// the declaration is: the copy is made by this instantiator for the
    /// statement, or by another one for the initializer of a variable or the
    /// body of an expansion statement, which have not entered the copy (the
    /// state of Sema is what they share).
    bool declaresEntitiesOfCopies() const {
      return SemaRef.CaseCodeDiags.HandlerCopies;
    }

    /// The closure type of a lambda-expression of the code of a handler is the
    /// closure type of that lambda-expression in each copy of the handler
    /// ([expr.prim.lambda]: the closure type of a lambda-expression is one
    /// type, and the handler is one statement): \p Result is the
    /// lambda-expression that the transformation made of \p Old, with a
    /// closure type of its own, and the result is the one that has the closure
    /// type that the copies share, with the copy's captures.
    ExprResult ShareClosureTypeOfCopy(LambdaExpr *Old, ExprResult Result);

    /// The closure type \p New is what the code of the copy has for \p Old. The
    /// type leaves the body of a do-expression, the arm of a match and the body
    /// of another lambda with the value that they have: the scopes that those
    /// are combined with know it too.
    void leaveWithClosureType(CXXRecordDecl *Old, CXXRecordDecl *New) {
      LocalInstantiationScope *Inner = SemaRef.CurrentInstantiationScope;
      Inner->ReInstantiatedLocal(Old, New);
      for (LocalInstantiationScope *Outer = Inner->getOuterScope();
           Outer && Inner->isCombinedWithOuterScope();
           Inner = Outer, Outer = Outer->getOuterScope())
        Outer->ShadowLocal(Old, New);
    }

  public:
    /// Instantiates a parameter that a constraint names, if the current
    /// instantiation scope does not have it. Returns true on error.
    bool instantiateFunctionParameterOfConstraint(ParmVarDecl *OldParm) {
      return maybeInstantiateFunctionParameterToScope(OldParm);
    }

    typedef TreeTransform<TemplateInstantiator> inherited;

    /// A call whose callee is a specialization of a function template whose
    /// template arguments name a local type (the closure type of a lambda that
    /// is an argument of the call) is transformed in the copy of a handler with
    /// the arguments first: the type that the copy of the lambda has is the
    /// template argument of the callee that the copy calls.
    bool transformsArgumentsBeforeCallee(const CallExpr *E);

    /// Remember the pattern expression being instantiated: an operator or
    /// member-access rebuild that selects an expression macro uses it to
    /// reconstruct the locals visible at the invocation.
    ExprResult TransformExpr(Expr *E) {
      llvm::SaveAndRestore<const Stmt *> SavedPattern(
          SemaRef.MacroInstantiationPattern, E);
      return inherited::TransformExpr(E);
    }

    TemplateInstantiator(Sema &SemaRef,
                         const MultiLevelTemplateArgumentList &TemplateArgs,
                         SourceLocation Loc, DeclarationName Entity,
                         bool BailOutOnIncomplete = false)
        : inherited(SemaRef), TemplateArgs(TemplateArgs), Loc(Loc),
          Entity(Entity), BailOutOnIncomplete(BailOutOnIncomplete) {}

    void setEvaluateConstraints(bool B) {
      EvaluateConstraints = B;
    }
    bool getEvaluateConstraints() {
      return EvaluateConstraints;
    }

    inline static struct ForParameterMappingSubstitution_t {
    } ForParameterMappingSubstitution;

    inline static struct ForConstraintSubstitution_t {
    } ForConstraintSubstitution;

    TemplateInstantiator(ForParameterMappingSubstitution_t, Sema &SemaRef,
                         SourceLocation Loc,
                         const MultiLevelTemplateArgumentList &TemplateArgs)
        : inherited(SemaRef), TemplateArgs(TemplateArgs), Loc(Loc),
          EvaluateLambdaConstraint(true), BailOutOnIncomplete(false) {}

    TemplateInstantiator(ForConstraintSubstitution_t, Sema &SemaRef,
                         const MultiLevelTemplateArgumentList &TemplateArgs,
                         SourceLocation Loc, DeclarationName Entity,
                         bool BailOutOnIncomplete = false)
        : inherited(SemaRef), TemplateArgs(TemplateArgs), Loc(Loc),
          EvaluateLambdaConstraint(true), BailOutOnIncomplete(false) {}

    /// Determine whether the given type \p T has already been
    /// transformed.
    ///
    /// For the purposes of template instantiation, a type has already been
    /// transformed if it is NULL or if it is not dependent.
    bool AlreadyTransformed(QualType T);

    /// Returns the location of the entity being instantiated, if known.
    SourceLocation getBaseLocation() { return Loc; }

    /// Returns the name of the entity being instantiated, if any.
    DeclarationName getBaseEntity() { return Entity; }

    /// Returns whether any substitution so far was incomplete.
    bool getIsIncomplete() const { return IsIncomplete; }

    /// Sets the "base" location and entity when that
    /// information is known based on another transformation.
    void setBase(SourceLocation Loc, DeclarationName Entity) {
      this->Loc = Loc;
      this->Entity = Entity;
    }

    unsigned TransformTemplateDepth(unsigned Depth) {
      unsigned NewDepth = TemplateArgs.getNewDepth(Depth);
      // Nothing is substituted, and nothing is retained: the expression is
      // transformed to be what the context that it ends up in says (the
      // satisfaction of an atomic constraint that uses no template parameter
      // of its concept is worked out with no arguments, in the context the
      // concept is in), not what it was where it was written. A do-expression
      // that is written in a template is dependent, and one that is no more in
      // one is not: the constraint was taken as satisfied for it.
      if (getSema().inConstraintSubstitution() &&
          !TemplateArgs.getNumLevels() &&
          !TemplateArgs.getNumRetainedOuterLevels())
        NewDepth = std::min(
            NewDepth, cast<Decl>(getSema().CurContext)->getTemplateDepth());
      return NewDepth;
    }

    bool TryExpandParameterPacks(SourceLocation EllipsisLoc,
                                 SourceRange PatternRange,
                                 ArrayRef<UnexpandedParameterPack> Unexpanded,
                                 bool FailOnPackProducingTemplates,
                                 bool &ShouldExpand, bool &RetainExpansion,
                                 UnsignedOrNone &NumExpansions) {
      if (SemaRef.CurrentInstantiationScope &&
          (SemaRef.inConstraintSubstitution() ||
           SemaRef.inParameterMappingSubstitution())) {
        for (UnexpandedParameterPack ParmPack : Unexpanded) {
          NamedDecl *VD = ParmPack.first.dyn_cast<NamedDecl *>();
          if (auto *PVD = dyn_cast_if_present<ParmVarDecl>(VD);
              PVD && maybeInstantiateFunctionParameterToScope(PVD))
            return true;
        }
      }

      return getSema().CheckParameterPacksForExpansion(
          EllipsisLoc, PatternRange, Unexpanded, TemplateArgs,
          FailOnPackProducingTemplates, ShouldExpand, RetainExpansion,
          NumExpansions);
    }

    void ExpandingFunctionParameterPack(ParmVarDecl *Pack) {
      SemaRef.CurrentInstantiationScope->MakeInstantiatedLocalArgPack(Pack);
    }

    TemplateArgument ForgetPartiallySubstitutedPack() {
      TemplateArgument Result;
      if (NamedDecl *PartialPack = SemaRef.CurrentInstantiationScope
                                       ->getPartiallySubstitutedPack()) {
        MultiLevelTemplateArgumentList &TemplateArgs =
            const_cast<MultiLevelTemplateArgumentList &>(this->TemplateArgs);
        unsigned Depth, Index;
        std::tie(Depth, Index) = getDepthAndIndex(PartialPack);
        if (TemplateArgs.hasTemplateArgument(Depth, Index)) {
          Result = TemplateArgs(Depth, Index);
          TemplateArgs.setArgument(Depth, Index, TemplateArgument());
        } else {
          IsIncomplete = true;
          if (BailOutOnIncomplete)
            return TemplateArgument();
        }
      }

      return Result;
    }

    void RememberPartiallySubstitutedPack(TemplateArgument Arg) {
      if (Arg.isNull())
        return;

      if (NamedDecl *PartialPack = SemaRef.CurrentInstantiationScope
                                       ->getPartiallySubstitutedPack()) {
        MultiLevelTemplateArgumentList &TemplateArgs =
            const_cast<MultiLevelTemplateArgumentList &>(this->TemplateArgs);
        unsigned Depth, Index;
        std::tie(Depth, Index) = getDepthAndIndex(PartialPack);
        TemplateArgs.setArgument(Depth, Index, Arg);
      }
    }

    MultiLevelTemplateArgumentList ForgetSubstitution() {
      MultiLevelTemplateArgumentList New;
      New.addOuterRetainedLevels(this->TemplateArgs.getNumLevels());

      MultiLevelTemplateArgumentList Old =
          const_cast<MultiLevelTemplateArgumentList &>(this->TemplateArgs);
      const_cast<MultiLevelTemplateArgumentList &>(this->TemplateArgs) =
          std::move(New);
      return Old;
    }

    void RememberSubstitution(MultiLevelTemplateArgumentList Old) {
      const_cast<MultiLevelTemplateArgumentList &>(this->TemplateArgs) = Old;
    }

    TemplateArgument
    getTemplateArgumentPackPatternForRewrite(const TemplateArgument &TA) {
      if (TA.getKind() != TemplateArgument::Pack)
        return TA;
      if (SemaRef.ArgPackSubstIndex)
        return SemaRef.getPackSubstitutedTemplateArgument(TA);
      assert(TA.pack_size() == 1 && TA.pack_begin()->isPackExpansion() &&
             "unexpected pack arguments in template rewrite");
      TemplateArgument Arg = *TA.pack_begin();
      if (Arg.isPackExpansion())
        Arg = Arg.getPackExpansionPattern();
      return Arg;
    }

    /// Transform the given declaration by instantiating a reference to
    /// this declaration.
    Decl *TransformDecl(SourceLocation Loc, Decl *D);

    /// A type alias local to a function template that is named by a
    /// constraint or lambda substituted after the instantiation of that
    /// function has finished is no longer in the local instantiation scope
    /// (#268); an alias is transparent, so substitute its underlying type.
    QualType TransformTypedefType(TypeLocBuilder &TLB, TypedefTypeLoc TL) {
      TypedefNameDecl *TD = TL.getDecl();
      DeclContext *DC = TD->getDeclContext();
      // The same test as Sema::FindInstantiatedDecl uses to decide that the
      // declaration is a local of the substitution; the typedefs of deduction
      // guides are instantiated on demand there and left to it.
      unsigned Retained = TemplateArgs.getNumRetainedOuterLevels();
      if (DC->isFunctionOrMethod() && !isa<CXXDeductionGuideDecl>(DC) &&
          DC->isDependentContext() &&
          (!Retained || cast<Decl>(DC)->getTemplateDepth() > Retained) &&
          SemaRef.CurrentInstantiationScope &&
          !SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(TD))
        if (TypeSourceInfo *Underlying = TD->getTypeSourceInfo())
          return getDerived().TransformType(TLB, Underlying->getTypeLoc());
      return inherited::TransformTypedefType(TLB, TL);
    }

    void transformAttrs(Decl *Old, Decl *New) {
      SemaRef.InstantiateAttrs(TemplateArgs, Old, New);
    }

    /// Declare again the labels written in \p S, for a copy of it. A label
    /// belongs to the copy that is made of the statement it is in: copies that
    /// share it would jump into each other, and a function whose context does
    /// not depend on the template arguments leaves its labels alone otherwise
    /// (the handler of a case condition is a copy for each candidate, and so is
    /// the body of a lambda in it). The labels of lambdas in \p S are the
    /// business of the transformation of the lambda.
    void declareLabelCopies(
        Stmt *S, SmallVectorImpl<std::pair<LabelDecl *, LabelDecl *>> &Copies) {
      if (!S || isa<LambdaExpr>(S) || !SemaRef.CurrentInstantiationScope)
        return;
      if (auto *Label = dyn_cast<LabelStmt>(S)) {
        LabelDecl *Old = Label->getDecl();
        // A local label is declared by a statement of its own.
        if (!Old->isGnuLocal())
          if (auto *New = cast_or_null<LabelDecl>(
                  SemaRef.SubstDecl(Old, SemaRef.CurContext, TemplateArgs))) {
            SemaRef.CurrentInstantiationScope->ReInstantiatedLocal(Old, New);
            Copies.emplace_back(Old, New);
          }
      }
      // A statement that the transformation expands (a nested case condition
      // with candidates, a match) declares the labels of its own handlers, for
      // each of its candidates.
      Stmt *ExpandedHandler = nullptr;
      if (isa<MatchSelectExpr>(S))
        return;
      if (auto *If = dyn_cast<IfStmt>(S)) {
        if (MatchTestExpr::findCaseConditionRequiringInstantiation(
                If->getCond()))
          ExpandedHandler = If->getThen();
      } else if (auto *While = dyn_cast<WhileStmt>(S)) {
        if (MatchTestExpr::findCaseConditionRequiringInstantiation(
                While->getCond()))
          ExpandedHandler = While->getBody();
      } else if (auto *For = dyn_cast<ForStmt>(S)) {
        if (MatchTestExpr::findCaseConditionRequiringInstantiation(
                For->getCond()))
          ExpandedHandler = For->getBody();
      }
      for (Stmt *Child : S->children())
        if (Child != ExpandedHandler)
          declareLabelCopies(Child, Copies);
    }

    /// The copy of a handler has labels of its own (see declareLabelCopies). A
    /// jump from outside of the handler to a label in it names the label that
    /// was written; where the statement keeps no handler but its copies, that
    /// label designates the statement of the last copy, and the jump is
    /// diagnosed as entering the statement of a case condition.
    StmtResult TransformCaseHandler(Stmt *Handler, StmtDiscardKind SDK,
                                    bool SourceKept) {
      SmallVector<std::pair<LabelDecl *, LabelDecl *>, 2> Copies;
      declareLabelCopies(Handler, Copies);
      StmtResult Result = inherited::TransformCaseHandler(Handler, SDK);
      if (!SourceKept)
        for (auto [Old, New] : Copies)
          if (New->getStmt() && !Old->getDeclContext()->isDependentContext())
            Old->setStmt(New->getStmt());
      return Result;
    }

    /// The default argument of a parameter of a member template is substituted
    /// when the class it is a member of is instantiated, and again when the
    /// member template is: a match in it is transformed again, like one in the
    /// body of a generic lambda, and keeps its arms for that transformation.
    ///
    /// The declaration of a function template specialization is substituted
    /// into by the deduction with the function template's pattern as the
    /// current context (a dependent one), and nothing of that substitution is
    /// transformed again: the match in its trailing return type is settled by
    /// it, whatever the context it is made in is.
    bool caseConditionsStayUnattached() const {
      if (TemplateArgs.isPartialSubstitution())
        return true;
      if (llvm::any_of(SemaRef.CodeSynthesisContexts,
                       [&](const Sema::CodeSynthesisContext &Ctx) {
                         if (Ctx.Kind != Sema::CodeSynthesisContext::
                                             DeducedTemplateArgumentSubstitution &&
                             Ctx.Kind != Sema::CodeSynthesisContext::
                                             ExplicitTemplateArgumentSubstitution)
                           return false;
                         const auto *FTD =
                             dyn_cast_or_null<FunctionTemplateDecl>(Ctx.Entity);
                         return FTD && FTD->getTemplatedDecl() ==
                                           SemaRef.CurContext;
                       }))
        return false;
      if (isInArgumentsOfPartialSpecialization(SemaRef.CurContext))
        return false;
      // A do-expression in the declaration of a template that is a member of
      // what is instantiated is transformed again with the arguments of that
      // template. (Its body is a context of its own, which is no dependent
      // one.)
      if (isWithinDoExprBody(SemaRef.CurContext) &&
          !SemaRef.DoExprStack.empty() &&
          SemaRef.DoExprStack.back().TemplateDepth != 0)
        return true;
      return inherited::caseConditionsStayUnattached();
    }

    /// The expansion of case conditions and matches in the code of a function
    /// that does not depend on template arguments (Sema::ExpandMatchCondition,
    /// Sema::ExpandDeferredMatchSelectExpr) transforms code that was parsed in
    /// that function: a match in it that was expanded already has the arms that
    /// were written, and is expanded again from them. The transformation of a
    /// lambda in that code is part of the expansion (it is a context of its own,
    /// the only one that the transformation itself pushes).
    bool transformsExpandedMatchFromWrittenArms() const {
      if (TemplateArgs.getNumLevels() != 0)
        return false;
      using Context = Sema::CodeSynthesisContext;
      for (const Context &Ctx : llvm::reverse(SemaRef.CodeSynthesisContexts)) {
        if (Ctx.Kind == Context::PatternMatchingExpansion) {
          if (Ctx.Arms != Context::ArmsToExpand::OfContext)
            return Ctx.Arms == Context::ArmsToExpand::Written;
        } else if (Ctx.Kind != Context::LambdaExpressionSubstitution) {
          return false;
        }
      }
      return true;
    }

    void transformedLocalDecl(Decl *Old, ArrayRef<Decl *> NewDecls) {
      if (Old->isParameterPack() &&
          (NewDecls.size() != 1 || !NewDecls.front()->isParameterPack())) {
        SemaRef.CurrentInstantiationScope->MakeInstantiatedLocalArgPack(Old);
        for (auto *New : NewDecls)
          SemaRef.CurrentInstantiationScope->InstantiatedLocalPackArg(
              Old, cast<VarDecl>(New));
        return;
      }

      assert(NewDecls.size() == 1 &&
             "should only have multiple expansions for a pack");
      Decl *New = NewDecls.front();

      // If we've instantiated the call operator of a lambda or the call
      // operator template of a generic lambda, update the "instantiation of"
      // information.
      auto *NewMD = dyn_cast<CXXMethodDecl>(New);
      if (NewMD && isLambdaCallOperator(NewMD)) {
        auto *OldMD = dyn_cast<CXXMethodDecl>(Old);
        if (auto *NewTD = NewMD->getDescribedFunctionTemplate())
          NewTD->setInstantiatedFromMemberTemplate(
              OldMD->getDescribedFunctionTemplate());
        else
          NewMD->setInstantiationOfMemberFunction(OldMD,
                                                  TSK_ImplicitInstantiation);
      }

      // The closure type of a lambda-expression of a handler stays known after
      // the lambda-expression (see TransformLambdaExpr): what is transformed
      // again (the pattern of a pack expansion, for the next element) replaces
      // it.
      if (auto *Class = dyn_cast<CXXRecordDecl>(Old);
          Class && Class->isLambda() &&
          (declaresEntitiesOfCopies() || copiesCaseCode()))
        SemaRef.CurrentInstantiationScope->ReInstantiatedLocal(Old, New);
      else
        SemaRef.CurrentInstantiationScope->InstantiatedLocal(Old, New);

      // We recreated a local declaration, but not by instantiating it. There
      // may be pending dependent diagnostics to produce.
      if (auto *DC = dyn_cast<DeclContext>(Old);
          DC && DC->isDependentContext() && DC->isFunctionOrMethod())
        SemaRef.PerformDependentDiagnostics(DC, TemplateArgs);
    }

    void remapTransformedLocalDecl(Decl *Old, Decl *New) {
      if (Old != New) {
        const auto *Source = cast<NamedDecl>(Old);
        if (const NamedDecl *First =
                SemaRef.Context.SourceOfPatternBinding.lookup(Source))
          Source = First;
        SemaRef.Context.SourceOfPatternBinding[cast<NamedDecl>(New)] = Source;
      }
      SemaRef.CurrentInstantiationScope->ReInstantiatedLocal(Old, New);
    }

    void remapTransformedLocalDeclPack(Decl *Old, ArrayRef<ValueDecl *> New) {
      SemaRef.CurrentInstantiationScope->ReInstantiatedLocalPack(Old, New);
    }

    /// Transform the definition of the given declaration by
    /// instantiating it.
    Decl *TransformDefinition(SourceLocation Loc, Decl *D);

    /// Transform the first qualifier within a scope by instantiating the
    /// declaration.
    NamedDecl *TransformFirstQualifierInScope(NamedDecl *D, SourceLocation Loc);

    bool TransformExceptionSpec(SourceLocation Loc,
                                FunctionProtoType::ExceptionSpecInfo &ESI,
                                SmallVectorImpl<QualType> &Exceptions,
                                bool &Changed);

    ResultNameDecl *TransformResultNameDecl(ResultNameDecl *RND);

    /// Rebuild the result name declaration and register the declaration
    /// as an instantiated local.
    ResultNameDecl *RebuildResultName(ResultNameDecl *Old,
                                      const FunctionDecl *NewFD);

    /// Rebuild the exception declaration and register the declaration
    /// as an instantiated local.
    VarDecl *RebuildExceptionDecl(VarDecl *ExceptionDecl,
                                  TypeSourceInfo *Declarator,
                                  SourceLocation StartLoc,
                                  SourceLocation NameLoc,
                                  IdentifierInfo *Name);

    /// Rebuild the Objective-C exception declaration and register the
    /// declaration as an instantiated local.
    VarDecl *RebuildObjCExceptionDecl(VarDecl *ExceptionDecl,
                                      TypeSourceInfo *TSInfo, QualType T);

    TemplateName
    TransformTemplateName(NestedNameSpecifierLoc &QualifierLoc,
                          SourceLocation TemplateKWLoc, TemplateName Name,
                          SourceLocation NameLoc,
                          QualType ObjectType = QualType(),
                          NamedDecl *FirstQualifierInScope = nullptr,
                          bool AllowInjectedClassName = false);

    const AnnotateAttr *TransformAnnotateAttr(const AnnotateAttr *AA);
    const CXXAssumeAttr *TransformCXXAssumeAttr(const CXXAssumeAttr *AA);
    const LoopHintAttr *TransformLoopHintAttr(const LoopHintAttr *LH);
    const NoInlineAttr *TransformStmtNoInlineAttr(const Stmt *OrigS,
                                                  const Stmt *InstS,
                                                  const NoInlineAttr *A);
    const AlwaysInlineAttr *
    TransformStmtAlwaysInlineAttr(const Stmt *OrigS, const Stmt *InstS,
                                  const AlwaysInlineAttr *A);
    const CodeAlignAttr *TransformCodeAlignAttr(const CodeAlignAttr *CA);
    const OpenACCRoutineDeclAttr *
    TransformOpenACCRoutineDeclAttr(const OpenACCRoutineDeclAttr *A);
    ExprResult TransformPredefinedExpr(PredefinedExpr *E);
    ExprResult TransformDeclRefExpr(DeclRefExpr *E);
    ExprResult TransformCXXReflectExpr(CXXReflectExpr *E);
    ExprResult TransformCXXTokenSequenceExpr(CXXTokenSequenceExpr *E);

    void TransformUnparsedMacroEnvironment(CXXMacroInvocationExpr *Old,
                                           CXXMacroInvocationExpr *New) {
      // Parameters substituted here are gone (their uses in the captured
      // tokens were replaced); the others may have been re-created.
      SmallVector<NamedDecl *, 4> Params;
      for (NamedDecl *P : Old->getUnparsedTemplateParams()) {
        auto [Depth, Index] = getDepthAndIndex(P);
        if (Depth < TemplateArgs.getNumLevels() &&
            TemplateArgs.hasTemplateArgument(Depth, Index))
          continue;
        if (LocalInstantiationScope *Scope = SemaRef.CurrentInstantiationScope)
          if (auto *Inst = Scope->getInstantiationOfIfExists(P))
            if (auto *D =
                    dyn_cast_if_present<NamedDecl>(Inst->dyn_cast<Decl *>()))
              P = D;
        Params.push_back(P);
      }
      New->setUnparsedEnvironment(SemaRef.Context, SemaRef.CurContext, Params);
    }
    ExprResult TransformCXXDefaultArgExpr(CXXDefaultArgExpr *E);

    ExprResult TransformTemplateParmRefExpr(Expr *E,
                                            NonTypeTemplateParmDecl *D);

    /// Rebuild a DeclRefExpr for a VarDecl reference.
    ExprResult RebuildVarDeclRefExpr(ValueDecl *PD, SourceLocation Loc);

    /// Transform a reference to a function or init-capture parameter pack.
    ExprResult TransformFunctionParmPackRefExpr(Expr *E, ValueDecl *PD);
    bool isPackOfTemplateBeingDefined(VarDecl *PD);

    /// Transform a FunctionParmPackExpr which was built when we couldn't
    /// expand a function parameter pack reference which refers to an expanded
    /// pack.
    ExprResult TransformFunctionParmPackExpr(FunctionParmPackExpr *E);

    QualType TransformFunctionProtoType(TypeLocBuilder &TLB,
                                        FunctionProtoTypeLoc TL) {
      // Call the base version; it will forward to our overridden version below.
      return inherited::TransformFunctionProtoType(TLB, TL);
    }

    QualType TransformTagType(TypeLocBuilder &TLB, TagTypeLoc TL) {
      auto Type = inherited::TransformTagType(TLB, TL);
      if (!Type.isNull())
        return Type;
      // Special case for transforming a deduction guide, we return a
      // transformed TemplateSpecializationType.
      // FIXME: Why is this hack necessary?
      if (const auto *ICNT = dyn_cast<InjectedClassNameType>(TL.getTypePtr());
          ICNT && SemaRef.CodeSynthesisContexts.back().Kind ==
                      Sema::CodeSynthesisContext::BuildingDeductionGuides) {
        Type = inherited::TransformType(
            ICNT->getDecl()->getCanonicalTemplateSpecializationType(
                SemaRef.Context));
        TLB.pushTrivial(SemaRef.Context, Type, TL.getNameLoc());
      }
      return Type;
    }

    // Override the default version to handle a rewrite-template-arg-pack case
    // for building a deduction guide.
    bool TransformTemplateArgument(const TemplateArgumentLoc &Input,
                                   TemplateArgumentLoc &Output,
                                   bool Uneval = false) {
      const TemplateArgument &Arg = Input.getArgument();
      std::vector<TemplateArgument> TArgs;
      switch (Arg.getKind()) {
      case TemplateArgument::Pack:
        assert(SemaRef.CodeSynthesisContexts.empty() ||
               SemaRef.CodeSynthesisContexts.back().Kind ==
                   Sema::CodeSynthesisContext::BuildingDeductionGuides);
        // Literally rewrite the template argument pack, instead of unpacking
        // it.
        for (auto &pack : Arg.getPackAsArray()) {
          TemplateArgumentLoc Input = SemaRef.getTrivialTemplateArgumentLoc(
              pack, QualType(), SourceLocation{});
          TemplateArgumentLoc Output;
          if (TransformTemplateArgument(Input, Output, Uneval))
            return true; // fails
          TArgs.push_back(Output.getArgument());
        }
        Output = SemaRef.getTrivialTemplateArgumentLoc(
            TemplateArgument(llvm::ArrayRef(TArgs).copy(SemaRef.Context)),
            QualType(), SourceLocation{});
        return false;
      default:
        break;
      }
      return inherited::TransformTemplateArgument(Input, Output, Uneval);
    }

    using TreeTransform::TransformTemplateSpecializationType;
    QualType
    TransformTemplateSpecializationType(TypeLocBuilder &TLB,
                                        TemplateSpecializationTypeLoc TL) {
      auto *T = TL.getTypePtr();
      if (!getSema().ArgPackSubstIndex || !T->isSugared() ||
          !isPackProducingBuiltinTemplateName(T->getTemplateName()))
        return TreeTransform::TransformTemplateSpecializationType(TLB, TL);
      // Look through sugar to get to the SubstBuiltinTemplatePackType that we
      // need to substitute into.

      // `TransformType` code below will handle picking the element from a pack
      // with the index `ArgPackSubstIndex`.
      // FIXME: add ability to represent sugarred type for N-th element of a
      // builtin pack and produce the sugar here.
      QualType R = TransformType(T->desugar());
      TLB.pushTrivial(getSema().getASTContext(), R, TL.getBeginLoc());
      return R;
    }

    UnsignedOrNone ComputeSizeOfPackExprWithoutSubstitution(
        ArrayRef<TemplateArgument> PackArgs) {
      // Don't do this when rewriting template parameters for CTAD:
      //   1) The heuristic needs the unpacked Subst* nodes to figure out the
      //   expanded size, but this never applies since Subst* nodes are not
      //   created in rewrite scenarios.
      //
      //   2) The heuristic substitutes into the pattern with pack expansion
      //   suppressed, which does not meet the requirements for argument
      //   rewriting when template arguments include a non-pack matching against
      //   a pack, particularly when rewriting an alias CTAD.
      if (TemplateArgs.isRewrite())
        return std::nullopt;

      return inherited::ComputeSizeOfPackExprWithoutSubstitution(PackArgs);
    }

    template<typename Fn>
    QualType TransformFunctionProtoType(TypeLocBuilder &TLB,
                                        FunctionProtoTypeLoc TL,
                                        CXXRecordDecl *ThisContext,
                                        Qualifiers ThisTypeQuals,
                                        bool ThisIsStaticDeclaration,
                                        Fn TransformExceptionSpec);

    ParmVarDecl *TransformFunctionTypeParam(ParmVarDecl *OldParm,
                                            int indexAdjustment,
                                            UnsignedOrNone NumExpansions,
                                            bool ExpectParameterPack);

    using inherited::TransformTemplateTypeParmType;
    /// Transforms a template type parameter type by performing
    /// substitution of the corresponding template type argument.
    QualType TransformTemplateTypeParmType(TypeLocBuilder &TLB,
                                           TemplateTypeParmTypeLoc TL,
                                           bool SuppressObjCLifetime);

    QualType BuildSubstTemplateTypeParmType(
        TypeLocBuilder &TLB, bool SuppressObjCLifetime, bool Final,
        Decl *AssociatedDecl, unsigned Index, UnsignedOrNone PackIndex,
        TemplateArgument Arg, SourceLocation NameLoc);

    /// Transforms an already-substituted template type parameter pack
    /// into either itself (if we aren't substituting into its pack expansion)
    /// or the appropriate substituted argument.
    using inherited::TransformSubstTemplateTypeParmPackType;
    QualType
    TransformSubstTemplateTypeParmPackType(TypeLocBuilder &TLB,
                                           SubstTemplateTypeParmPackTypeLoc TL,
                                           bool SuppressObjCLifetime);
    QualType
    TransformSubstBuiltinTemplatePackType(TypeLocBuilder &TLB,
                                          SubstBuiltinTemplatePackTypeLoc TL);

    bool substitutesDependentArguments() const {
      return TemplateArgs.isAnyArgInstantiationDependent() ||
             (TemplateArgs.getNumRetainedOuterLevels() != 0 &&
              TemplateArgs.getNumSubstitutedLevels() == 1 &&
              isa_and_nonnull<ExpansionStmtDecl>(
                  TemplateArgs
                      .getAssociatedDecl(
                          TemplateArgs.getNumRetainedOuterLevels())
                      .first));
    }

    /// The arguments of a partial specialization of a class template are
    /// substituted in the context of the partial specialization, which is
    /// dependent, and what is made does not depend on anything if none of the
    /// arguments that were deduced does (the partial ordering has some that
    /// do).
    bool isInArgumentsOfPartialSpecialization(const DeclContext *DC) const {
      while (isDoExprBodyContext(DC))
        DC = DC->getParent();
      const auto *Partial =
          dyn_cast<ClassTemplatePartialSpecializationDecl>(DC);
      return Partial &&
             llvm::any_of(
                 SemaRef.CodeSynthesisContexts,
                 [&](const Sema::CodeSynthesisContext &Ctx) {
                   return Ctx.Kind == Sema::CodeSynthesisContext::
                                          DeducedTemplateArgumentSubstitution &&
                          Ctx.Entity == Partial &&
                          llvm::none_of(Ctx.template_arguments(),
                                        [](const TemplateArgument &Arg) {
                                          return Arg.isNull() ||
                                                 Arg.isInstantiationDependent();
                                        });
                 });
    }

    /// The declaration of a specialization of the call operator of a generic
    /// lambda is substituted with the arguments of all the template parameters
    /// of the call operator, once they are all known and are not dependent
    /// (the transformation of a lambda-expression that is a template is not:
    /// the arguments of its own parameters are not there yet).
    ///
    /// The call operator is that of a lambda that is complete: the one that the
    /// transformation of a lambda-expression is making is not (its template
    /// parameters are numbered for what is left to substitute, so that their
    /// depth is one of an argument that is not theirs).
    bool isGenericLambdaFullySubstituted(const DeclContext *DC) {
      const auto *Method = dyn_cast<CXXMethodDecl>(DC);
      const FunctionTemplateDecl *CallOperator =
          Method ? Method->getDescribedFunctionTemplate() : nullptr;
      if (!CallOperator || Method->getParent()->isBeingDefined() ||
          TemplateArgs.getNumRetainedOuterLevels() ||
          TemplateArgs.isPartialSubstitution())
        return false;
      const TemplateParameterList *Params = CallOperator->getTemplateParameters();
      return Params->getDepth() < TemplateArgs.getNumLevels() &&
             TemplateArgs.getNumSubsitutedArgs(Params->getDepth()) ==
                 Params->size() &&
             !TemplateArgs.isAnyArgInstantiationDependent();
    }

    /// Whether what is substituted is written in a function (in its contracts,
    /// or in the declaration of a function template that is substituted with
    /// deduced arguments), and not in a template that the function uses.
    bool isCodeOfFunction() {
      for (const Sema::CodeSynthesisContext &Context :
           llvm::reverse(SemaRef.CodeSynthesisContexts))
        if (Context.Entity)
          return isa<FunctionDecl, FunctionTemplateDecl>(Context.Entity);
      return false;
    }

    /// The return type or the constraint of a function template is substituted
    /// in the context of the template, which is a dependent one: a class that a
    /// do-expression in it declares would be as one of the template is, with
    /// all the arguments there are.
    ///
    /// The body of a do-expression that is in no function of the program (in
    /// the type that an alias template names) is in none where the template is
    /// used either: it is not a part of the function that has `A<int>` in it,
    /// and a class that it declares is not a local class of that function,
    /// which can have the equally named one of another template (or of another
    /// specialization). The copy of the body has a function of its own.
    /// (The contracts of a function, and its default arguments, are its own.)
    DeclContext *getContextOfBodyInDeclaration(Expr *E) {
      DeclContext *DC = SemaRef.CurContext;
      if (const FunctionDecl *Body = getHiddenBodyOf(E);
          Body && SemaRef.getFunctionLevelDeclContext(/*AllowLambda=*/true)
                      ->isFunctionOrMethod()) {
        // (The copy of the hidden function is where the function is.)
        bool InCopy =
            SemaRef.isInDefaultArgumentOfFunction() || isCodeOfFunction();
        for (const DeclContext *Outer = DC; !InCopy && Outer;
             Outer = Outer->getParent())
          InCopy =
              isDoExprBodyContext(Outer) &&
              cast<FunctionDecl>(Outer)->getLocation() == Body->getLocation();
        if (!InCopy) {
          const DeclContext *Parent = Body->getParent();
          while (Parent->isDependentContext())
            Parent = Parent->getParent();
          if (!Parent->isFunctionOrMethod())
            return const_cast<DeclContext *>(Parent);
        }
      }
      if (!DC->isDependentContext() ||
          TemplateArgs.getNumSubstitutedLevels() == 0 ||
          TemplateArgs.getNumRetainedOuterLevels() ||
          TemplateArgs.isPartialSubstitution() ||
          TemplateArgs.isAnyArgInstantiationDependent())
        return nullptr;
      struct Finder : DynamicRecursiveASTVisitor {
        std::optional<unsigned> Depth;
        bool Found = false;
        bool VisitDoExpr(DoExpr *E) override {
          if (!Depth)
            Depth = E->getTemplateDepth();
          return true;
        }
        bool VisitDeclStmt(DeclStmt *S) override {
          for (const Decl *D : S->decls())
            if (const auto *Tag = dyn_cast<TagDecl>(D))
              Found |= Tag->isDependentContext();
            else
              // What the body of an expansion statement names is substituted
              // for each element when the statement is complete: a variable of
              // the template would be one that is looked for.
              Found |= isa<ExpansionStmtDecl>(D);
          return !Found;
        }
        // (As what the body of a generic lambda names is when it is called.)
        bool VisitLambdaExpr(LambdaExpr *L) override {
          Found |= L->isGenericLambda();
          return !Found;
        }
      } Search;
      Search.TraverseStmt(E);
      if (!Search.Found || !Search.Depth ||
          TransformTemplateDepth(*Search.Depth) != 0)
        return nullptr;
      while (DC->isDependentContext())
        DC = DC->getParent();
      return DC;
    }

    /// The arguments that are substituted can depend on the parameters of the
    /// template that names what is substituted: `X<T>` in the declaration of a
    /// template, where the default argument of another parameter of X has a
    /// do-expression. The do-expression depends on them if its body names one.
    unsigned getDepthOfTransformedBody(unsigned Depth, Stmt *Body) {
      if (Depth || !TemplateArgs.isAnyArgInstantiationDependent())
        return Depth;
      struct Finder : DynamicRecursiveASTVisitor {
        unsigned Depth = 0;
        void add(unsigned ParameterDepth) {
          Depth = std::max(Depth, ParameterDepth + 1);
        }
        bool VisitTemplateTypeParmType(TemplateTypeParmType *T) override {
          add(T->getDepth());
          return true;
        }
        bool VisitDeclRefExpr(DeclRefExpr *E) override {
          // (The parameter of an expansion statement is no template's.)
          if (const auto *NTTP =
                  dyn_cast<NonTypeTemplateParmDecl>(E->getDecl());
              NTTP && !isa<ExpansionStmtDecl>(NTTP->getDeclContext()))
            add(NTTP->getDepth());
          return true;
        }
        bool TraverseTemplateName(TemplateName Name,
                                  bool TraverseQualifier) override {
          if (const auto *TTP = dyn_cast_or_null<TemplateTemplateParmDecl>(
                  Name.getAsTemplateDecl()))
            add(TTP->getDepth());
          return DynamicRecursiveASTVisitor::TraverseTemplateName(
              Name, TraverseQualifier);
        }
      } Search;
      Search.TraverseStmt(Body);
      return Search.Depth;
    }

    CXXRecordDecl::LambdaDependencyKind
    ComputeLambdaDependency(LambdaScopeInfo *LSI) {
      if (auto TypeAlias =
              TemplateInstArgsHelpers::getEnclosingTypeAliasTemplateDecl(
                  getSema());
          TypeAlias && TemplateInstArgsHelpers::isLambdaEnclosedByTypeAliasDecl(
                           LSI->CallOperator, TypeAlias.PrimaryTypeAliasDecl)) {
        unsigned TypeAliasDeclDepth = TypeAlias.Template->getTemplateDepth();
        if (TypeAliasDeclDepth >= TemplateArgs.getNumSubstitutedLevels())
          return CXXRecordDecl::LambdaDependencyKind::LDK_AlwaysDependent;
        for (const TemplateArgument &TA : TypeAlias.AssociatedTemplateArguments)
          if (TA.isDependent())
            return CXXRecordDecl::LambdaDependencyKind::LDK_AlwaysDependent;
      }
      if (auto *CD = dyn_cast_if_present<ImplicitConceptSpecializationDecl>(
              LSI->Lambda->getLambdaContextDecl())) {
        if (llvm::any_of(CD->getTemplateArguments(),
                         [](const auto &TA) { return TA.isDependent(); }))
          return CXXRecordDecl::LambdaDependencyKind::LDK_AlwaysDependent;
      }
      return inherited::ComputeLambdaDependency(LSI);
    }

    ResultNameDecl *getTransformedResultName(ResultNameDecl *Name) {
      if (LocalInstantiationScope *Scope = SemaRef.CurrentInstantiationScope)
        if (auto *Found = Scope->getInstantiationOfIfExists(Name))
          return dyn_cast_if_present<ResultNameDecl>(Found->dyn_cast<Decl *>());
      return inherited::getTransformedResultName(Name);
    }

    ExprResult TransformLambdaConstraint(Expr *AC) {
      if (AC && EvaluateLambdaConstraint)
        return TransformExpr(const_cast<Expr *>(AC));

      return AC;
    }

    ExprResult TransformLambdaExpr(LambdaExpr *E) {
      // Do not rebuild lambdas to avoid creating a new type.
      // Lambdas have already been processed inside their eval contexts.
      if (SemaRef.RebuildingImmediateInvocation)
        return E;
      ExprResult Result;
      {
        LocalInstantiationScope Scope(SemaRef, /*CombineWithOuterScope=*/true,
                                      /*InstantiatingLambdaOrBlock=*/true);
        llvm::SaveAndRestore RAII(EvaluateConstraints,
                                  EvaluateLambdaConstraint);
        Result = inherited::TransformLambdaExpr(E);
      }
      // The closure type of the copy that a handler's lambda-expression is
      // transformed to outlives the scope of the lambda: the specialization of
      // a function template that the lambda is an argument of is one for the
      // type of the copy (see transformsArgumentsBeforeCallee).
      if ((declaresEntitiesOfCopies() || copiesCaseCode()) &&
          !Result.isInvalid()) {
        if (declaresEntitiesOfCopies())
          Result = ShareClosureTypeOfCopy(E, Result);
        if (!Result.isInvalid()) {
          Expr *Transformed = Result.get();
          if (auto *Bind = dyn_cast<CXXBindTemporaryExpr>(Transformed))
            Transformed = Bind->getSubExpr();
          if (auto *Copy = dyn_cast<LambdaExpr>(Transformed);
              Copy && Copy != E) {
            leaveWithClosureType(E->getLambdaClass(), Copy->getLambdaClass());
          }
        }
      }
      return Result;
    }

    ExprResult TransformBlockExpr(BlockExpr *E) {
      LocalInstantiationScope Scope(SemaRef, /*CombineWithOuterScope=*/true,
                                    /*InstantiatingLambdaOrBlock=*/true);
      return inherited::TransformBlockExpr(E);
    }

    ExprResult RebuildLambdaExpr(SourceLocation StartLoc, SourceLocation EndLoc,
                                 LambdaScopeInfo *LSI) {
      CXXMethodDecl *MD = LSI->CallOperator;
      for (ParmVarDecl *PVD : MD->parameters()) {
        assert(PVD && "null in a parameter list");
        if (!PVD->hasDefaultArg())
          continue;
        Expr *UninstExpr = PVD->getUninstantiatedDefaultArg();
        // FIXME: Obtain the source location for the '=' token.
        SourceLocation EqualLoc = UninstExpr->getBeginLoc();
        if (SemaRef.SubstDefaultArgument(EqualLoc, PVD, TemplateArgs)) {
          // If substitution fails, the default argument is set to a
          // RecoveryExpr that wraps the uninstantiated default argument so
          // that downstream diagnostics are omitted.
          ExprResult ErrorResult = SemaRef.CreateRecoveryExpr(
              UninstExpr->getBeginLoc(), UninstExpr->getEndLoc(), {UninstExpr},
              UninstExpr->getType());
          if (ErrorResult.isUsable())
            PVD->setDefaultArg(ErrorResult.get());
        }
      }
      return inherited::RebuildLambdaExpr(StartLoc, EndLoc, LSI);
    }

    StmtResult TransformLambdaBody(LambdaExpr *E, Stmt *Body) {
      // Currently, we instantiate the body when instantiating the lambda
      // expression. However, `EvaluateConstraints` is disabled during the
      // instantiation of the lambda expression, causing the instantiation
      // failure of the return type requirement in the body. If p0588r1 is fully
      // implemented, the body will be lazily instantiated, and this problem
      // will not occur. Here, `EvaluateConstraints` is temporarily set to
      // `true` to temporarily fix this issue.
      // FIXME: This temporary fix can be removed after fully implementing
      // p0588r1.
      llvm::SaveAndRestore _(EvaluateConstraints, true);
      // A lambda that is rebuilt although nothing in it depends on the
      // template arguments (one in the handler of a case condition) has labels
      // of its own, as each of its copies does.
      SmallVector<std::pair<LabelDecl *, LabelDecl *>, 2> Copies;
      if (!E->getCallOperator()->isDependentContext())
        declareLabelCopies(Body, Copies);
      return inherited::TransformLambdaBody(E, Body);
    }

    ExprResult TransformRequiresExpr(RequiresExpr *E) {
      LocalInstantiationScope Scope(SemaRef, /*CombineWithOuterScope=*/true);
      ExprResult TransReq = inherited::TransformRequiresExpr(E);
      if (TransReq.isInvalid())
        return TransReq;
      assert(TransReq.get() != E &&
             "Do not change value of isSatisfied for the existing expression. "
             "Create a new expression instead.");
      if (E->getBody()->isDependentContext()) {
        Sema::SFINAETrap Trap(SemaRef);
        // We recreate the RequiresExpr body, but not by instantiating it.
        // Produce pending diagnostics for dependent access check.
        SemaRef.PerformDependentDiagnostics(E->getBody(), TemplateArgs);
        // FIXME: Store SFINAE diagnostics in RequiresExpr for diagnosis.
        if (Trap.hasErrorOccurred())
          TransReq.getAs<RequiresExpr>()->setSatisfied(false);
      }
      return TransReq;
    }

    bool TransformRequiresExprRequirements(
        ArrayRef<concepts::Requirement *> Reqs,
        SmallVectorImpl<concepts::Requirement *> &Transformed) {
      bool SatisfactionDetermined = false;
      for (concepts::Requirement *Req : Reqs) {
        concepts::Requirement *TransReq = nullptr;
        if (!SatisfactionDetermined) {
          if (auto *TypeReq = dyn_cast<concepts::TypeRequirement>(Req))
            TransReq = TransformTypeRequirement(TypeReq);
          else if (auto *ExprReq = dyn_cast<concepts::ExprRequirement>(Req))
            TransReq = TransformExprRequirement(ExprReq);
          else
            TransReq = TransformNestedRequirement(
                cast<concepts::NestedRequirement>(Req));
          if (!TransReq)
            return true;
          if (!TransReq->isDependent() && !TransReq->isSatisfied())
            // [expr.prim.req]p6
            //   [...]  The substitution and semantic constraint checking
            //   proceeds in lexical order and stops when a condition that
            //   determines the result of the requires-expression is
            //   encountered. [..]
            SatisfactionDetermined = true;
        } else
          TransReq = Req;
        Transformed.push_back(TransReq);
      }
      return false;
    }

    TemplateParameterList *TransformTemplateParameterList(
                              TemplateParameterList *OrigTPL)  {
      if (!OrigTPL || !OrigTPL->size()) return OrigTPL;

      DeclContext *Owner = OrigTPL->getParam(0)->getDeclContext();
      TemplateDeclInstantiator  DeclInstantiator(getSema(),
                        /* DeclContext *Owner */ Owner, TemplateArgs);
      DeclInstantiator.setEvaluateConstraints(EvaluateConstraints);
      return DeclInstantiator.SubstTemplateParams(OrigTPL);
    }

    concepts::TypeRequirement *
    TransformTypeRequirement(concepts::TypeRequirement *Req);
    concepts::ExprRequirement *
    TransformExprRequirement(concepts::ExprRequirement *Req);
    concepts::NestedRequirement *
    TransformNestedRequirement(concepts::NestedRequirement *Req);
    ExprResult TransformRequiresTypeParams(
        SourceLocation KWLoc, SourceLocation RBraceLoc, const RequiresExpr *RE,
        RequiresExprBodyDecl *Body, ArrayRef<ParmVarDecl *> Params,
        SmallVectorImpl<QualType> &PTypes,
        SmallVectorImpl<ParmVarDecl *> &TransParams,
        Sema::ExtParameterInfoBuilder &PInfos);
  };
}

namespace {
bool typeNamesLocalType(QualType T);
} // namespace

bool TemplateInstantiator::AlreadyTransformed(QualType T) {
  if (T.isNull())
    return true;

  if (T->isInstantiationDependentType() || T->isVariablyModifiedType() ||
      T->containsUnexpandedParameterPack())
    return false;

  // A type that is local to a function, or unnamed, may be the closure type of
  // a lambda-expression that a copy of a handler makes again (a template
  // argument of a specialization that the lambda is passed to): the type of the
  // copy is another.
  if (copiesCaseCode() && typeNamesLocalType(T))
    return false;

  getSema().MarkDeclarationsReferencedInType(Loc, T);
  return true;
}

namespace {
bool typeNamesLocalType(QualType T);

/// Whether \p RD is a specialization of a class template with a template
/// argument that names a local type, or a member of one (the iterator of a view
/// of a closure type).
bool classNamesLocalType(const CXXRecordDecl *RD);

/// Whether the template argument \p Arg names a type that is local to a
/// function or unnamed (the closure type of a lambda-expression is both).
bool templateArgumentNamesLocalType(const TemplateArgument &Arg) {
  switch (Arg.getKind()) {
  case TemplateArgument::Type:
    return typeNamesLocalType(Arg.getAsType());
  case TemplateArgument::Pack:
    return llvm::any_of(Arg.pack_elements(), templateArgumentNamesLocalType);
  default:
    return false;
  }
}

/// Whether \p T is, or is made of, a type that is local to a function or
/// unnamed. The specialization of a class template with such a type as a
/// template argument is not one itself (it has the external linkage of the
/// class template, in the way that its arguments give it), and names one.
bool typeNamesLocalType(QualType T) {
  while (!T.isNull()) {
    if (T->hasUnnamedOrLocalType())
      return true;
    if (const CXXRecordDecl *RD = T->getAsCXXRecordDecl())
      if (classNamesLocalType(RD))
        return true;
    if (T->isPointerType() || T->isReferenceType() ||
        T->isMemberPointerType()) {
      T = T->getPointeeType();
      continue;
    }
    if (const auto *Array = T->getAsArrayTypeUnsafe()) {
      T = Array->getElementType();
      continue;
    }
    break;
  }
  return false;
}

bool classNamesLocalType(const CXXRecordDecl *RD) {
  auto NamesLocalType = [](const DeclContext *DC) {
    const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(DC);
    return Spec && !isa<ClassTemplatePartialSpecializationDecl>(Spec) &&
           llvm::any_of(Spec->getTemplateArgs().asArray(),
                        templateArgumentNamesLocalType);
  };
  for (const DeclContext *DC = RD; DC && DC->isRecord(); DC = DC->getParent())
    if (NamesLocalType(DC))
      return true;
  return false;
}

/// Whether \p FD is a specialization of a function template with a template
/// argument that names a local type.
bool specializationNamesLocalType(const FunctionDecl *FD) {
  const TemplateArgumentList *Args = FD->getTemplateSpecializationArgs();
  return Args && llvm::any_of(Args->asArray(), templateArgumentNamesLocalType);
}

/// The class that \p D is a member of, when it is a specialization of a class
/// template whose template arguments name a local type, or a member of one (the
/// iterator of a view of a closure type).
const CXXRecordDecl *memberOfClassNamingLocalType(const Decl *D) {
  // A friend function that the class defines is in the namespace, and
  // declared by the class.
  const auto *RD = dyn_cast<CXXRecordDecl>(
      D->getFriendObjectKind() != Decl::FOK_None ? D->getLexicalDeclContext()
                                                 : D->getDeclContext());
  return RD && classNamesLocalType(RD) ? RD : nullptr;
}

/// The declaration in the class template that the member \p D of a
/// specialization is an instantiation of (null for a member that the compiler
/// declares).
const Decl *patternOfMember(const NamedDecl *D) {
  if (const auto *Method = dyn_cast<CXXMethodDecl>(D))
    return Method->getInstantiatedFromMemberFunction();
  if (const auto *Template = dyn_cast<FunctionTemplateDecl>(D))
    return Template->getInstantiatedFromMemberTemplate();
  return nullptr;
}

/// Finds out whether the initializer of a variable with static storage
/// duration is the same code in every copy of a handler: it names nothing that
/// the copy declares (an automatic variable, the variable of a pattern), and
/// no lambda-expression, whose closure type each copy has of its own.
class StaticInitializerIsCopyIndependent : public DynamicRecursiveASTVisitor {
public:
  bool Independent = true;

  bool VisitDeclRefExpr(DeclRefExpr *E) override {
    ValueDecl *D = E->getDecl();
    if (isa<BindingDecl>(D) || isa<ResultNameDecl>(D) ||
        (isa<VarDecl>(D) && cast<VarDecl>(D)->hasLocalStorage() &&
         !isa<ParmVarDecl>(D)))
      Independent = false;
    return Independent;
  }
  bool VisitLambdaExpr(LambdaExpr *) override {
    Independent = false;
    return false;
  }
};

/// The names in code of a handler that the copy of the handler that is being
/// made declares again (the variable of a pattern, a variable of the handler),
/// with the types that the copy gives them, and the values of the constants:
/// what the entities that the code declares (a closure type, a class) depend
/// on, when these are not the same for each copy.
class NamesThatTheCopyDeclaresAgain : public DynamicRecursiveASTVisitor {
public:
  Sema &SemaRef;
  /// The types and the values, in the order of the names.
  llvm::FoldingSetNodeID Key;
  /// Whether the declaration is the same entity whatever the types are: false
  /// when what one of the names is in the copy is not known.
  bool Shareable = true;
  /// Whether one of the names has a type that depends on the candidate (the
  /// type of a variable that a pattern declares with a placeholder).
  bool DependsOnCandidate = false;

private:
  /// The class or enumeration whose names these are, if it is not a closure
  /// type: it can name itself.
  const TagDecl *Tag = nullptr;
  /// The closure type of the lambda-expression whose names these are.
  const CXXRecordDecl *Closure = nullptr;
  /// What findInCopy found.
  llvm::SmallDenseMap<const NamedDecl *, const NamedDecl *, 4> InCopy;

public:
  explicit NamesThatTheCopyDeclaresAgain(Sema &SemaRef) : SemaRef(SemaRef) {
    ShouldVisitImplicitCode = true;
  }

  /// The names in the class or enumeration \p D, and in the ones that it was
  /// instantiated from: what is instantiated when it is needed (a constraint, a
  /// default member initializer, an exception specification) is in those only.
  void collect(TagDecl *D) {
    Tag = D;
    while (D) {
      TraverseDecl(D);
      if (auto *Record = dyn_cast<CXXRecordDecl>(D))
        D = Record->getInstantiatedFromMemberClass();
      else
        D = cast<EnumDecl>(D)->getInstantiatedFromMemberEnum();
      if (D && D->getDefinition())
        D = D->getDefinition();
    }
  }

  /// The names in the lambda-expression \p Lambda.
  void collect(LambdaExpr *Lambda) {
    Closure = Lambda->getLambdaClass();
    TraverseStmt(Lambda);
  }

  void addType(QualType T) {
    Key.AddPointer(T.isNull()
                       ? nullptr
                       : SemaRef.Context.getCanonicalType(T).getAsOpaquePtr());
  }

  bool VisitDeclRefExpr(DeclRefExpr *E) override {
    ValueDecl *D = E->getDecl();
    if (!isa<VarDecl, BindingDecl, EnumConstantDecl>(D) ||
        !SemaRef.CurrentInstantiationScope)
      return true;
    if (visitPack(D)) {
      if (E->isNonOdrUse() == NOUR_Constant)
        Shareable = false;
      return true;
    }
    auto *Found =
        SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(D);
    const ValueDecl *Mapped = nullptr;
    if (Found) {
      Mapped = dyn_cast<ValueDecl>(cast<Decl *>(*Found));
      if (Mapped == D)
        return true;
      Mapped = cast_or_null<ValueDecl>(followToCopy(D, Mapped));
      if (!Mapped) {
        Shareable = false;
        return true;
      }
      // The name has another type in the copy (a closure type, a type that the
      // alternative deduced).
      DependsOnCandidate |=
          D->getType()->isDependentType() || D->getType()->isUndeducedType() ||
          Mapped->getType().isNull() ||
          !SemaRef.Context.hasSameType(D->getType(), Mapped->getType());
    } else {
      // A variable that a copy of the code declared (the code of the pattern
      // of an expansion statement that a copy of the handler has is
      // substituted for each iteration: the names in it are the copy's own), or
      // the one of the copy where the code names what was parsed (a
      // constraint). What it is, is what the code that names it depends on, as
      // for a name that the copy declares again. (A name that the code
      // declares itself is in no scope.)
      if (isa<ParmVarDecl>(D) || !isLocal(D))
        return true;
      Mapped = cast_or_null<ValueDecl>(findInCopy(D));
      if (!Mapped)
        return true;
      DependsOnCandidate |= Mapped != D;
    }
    if (Mapped->getType().isNull() || Mapped->getType()->isUndeducedType()) {
      Shareable = false;
      return true;
    }
    addType(Mapped->getType());
    addValue(Mapped, E);
    return true;
  }

  bool VisitSizeOfPackExpr(SizeOfPackExpr *E) override {
    if (SemaRef.CurrentInstantiationScope && isa<ValueDecl>(E->getPack()))
      visitPack(cast<ValueDecl>(E->getPack()));
    return true;
  }

  // A class or enumeration that the code names, which the copy declares again
  // (a local class that names what the candidate gives another type), or a
  // typedef of the handler that is another type in the copy.
  bool VisitTypeLoc(TypeLoc TL) override {
    TypeDecl *Named = nullptr;
    if (auto TagLoc = TL.getAs<TagTypeLoc>())
      Named = TagLoc.getDecl();
    else if (auto TypedefLoc = TL.getAs<TypedefTypeLoc>())
      Named = TypedefLoc.getTypePtr()->getDecl();
    if (!Named || !SemaRef.CurrentInstantiationScope || isOfClosure(Named))
      return true;
    auto *Found =
        SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(Named);
    const TypeDecl *Mapped = nullptr;
    if (Found) {
      Mapped = dyn_cast_or_null<TypeDecl>(Found->dyn_cast<Decl *>());
      if (Mapped == Named)
        return true;
      if (!isTag(Named))
        Mapped = cast_or_null<TypeDecl>(followToCopy(Named, Mapped));
      if (!Mapped) {
        Shareable = false;
        return true;
      }
      // (A typedef that names a type that is the same in each copy is not what
      // the candidate changes. The closure type of a lambda-expression of the
      // handler is not a dependent type, and is another one in the copy.)
      if (auto *Typedef = dyn_cast<TypedefNameDecl>(Named);
          Typedef && !Typedef->getUnderlyingType()->isDependentType() &&
          SemaRef.Context.hasSameType(
              Typedef->getUnderlyingType(),
              cast<TypedefNameDecl>(Mapped)->getUnderlyingType()))
        return true;
      DependsOnCandidate = true;
    } else {
      // (The code that is substituted for an iteration is the code of one copy,
      // and nothing is mapped for what that copy declared.)
      if (!isLocal(Named) || isTag(Named))
        return true;
      Mapped = cast_or_null<TypeDecl>(findInCopy(Named));
      if (!Mapped || isTag(Mapped))
        return true;
      DependsOnCandidate |= Mapped != Named;
    }
    addType(SemaRef.Context.getTypeDeclType(Mapped));
    return true;
  }

private:
  /// Whether \p D is declared in a function, and not in a class of it.
  static bool isLocal(const NamedDecl *D) {
    const DeclContext *DC = D->getDeclContext();
    if (isa<EnumDecl>(DC))
      DC = DC->getParent();
    while (isa<ExpansionStmtDecl>(DC))
      DC = DC->getParent();
    return DC->isFunctionOrMethod();
  }

  /// Whether \p D is the class or enumeration whose names these are, or what
  /// another copy made of it.
  bool isTag(const NamedDecl *D) const {
    return Tag && D->getLocation() == Tag->getLocation() &&
           D->getDeclName() == Tag->getDeclName();
  }

  /// Whether \p D is the closure type of the lambda-expression whose names
  /// these are, or is declared in the lambda-expression. (The members that the
  /// compiler declares name the closure type, and the one of another copy can
  /// be what is known for it.)
  bool isOfClosure(const TypeDecl *D) const {
    if (!Closure)
      return false;
    if (D == Closure)
      return true;
    for (const DeclContext *DC = D->getDeclContext(); !DC->isFileContext();
         DC = DC->getParent())
      if (DC == Closure)
        return true;
    return false;
  }

  /// Whether \p D is, in the copy, what is declared in its place: not a name
  /// of the code that the copy is made of.
  bool isOfCopy(const NamedDecl *D) const {
    if (!D->getDeclContext()->Encloses(SemaRef.CurContext))
      return false;
    if (const auto *Type = dyn_cast<TypeDecl>(D))
      return !SemaRef.Context.getTypeDeclType(Type)->isDependentType();
    const auto *Value = cast<ValueDecl>(D);
    if (Value->getType()->isUndeducedType() ||
        Value->getType()->isDependentType())
      return false;
    if (const auto *Enumerator = dyn_cast<EnumConstantDecl>(D))
      return !Enumerator->getInitExpr() ||
             !Enumerator->getInitExpr()->isValueDependent();
    const VarDecl *Var = Value->getPotentiallyDecomposedVarDecl();
    return !Var || !Var->getInit() || !Var->getInit()->isValueDependent();
  }

  /// The declaration of the copy that \p D is, where it is mapped to
  /// \p Mapped: what was parsed is mapped to the declaration in the pattern of
  /// an expansion statement that the copy has, and that to the one of the
  /// iteration.
  const NamedDecl *followToCopy(const NamedDecl *D, const NamedDecl *Mapped) {
    while (Mapped && !isOfCopy(Mapped)) {
      auto *Next =
          SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(Mapped);
      const auto *New =
          Next ? dyn_cast_or_null<NamedDecl>(Next->dyn_cast<Decl *>())
               : nullptr;
      if (!New || New == Mapped) {
        const NamedDecl *Found = isLocal(D) ? findInCopy(D) : nullptr;
        return Found ? Found : Mapped;
      }
      Mapped = New;
    }
    return Mapped;
  }

  /// The declaration of the copy of the local declaration \p D, that nothing
  /// maps: \p D itself, or the last one in the functions around the copy that
  /// was made of it (the copies are made one after the other).
  const NamedDecl *findInCopy(const NamedDecl *D) {
    if (isOfCopy(D))
      return D;
    auto [It, Inserted] = InCopy.try_emplace(D, nullptr);
    if (!Inserted)
      return It->second;
    // An enumerator is a declaration of its enumeration.
    if (isa<EnumConstantDecl>(D)) {
      const auto *Old = cast<EnumDecl>(D->getDeclContext());
      const auto *New = cast_or_null<EnumDecl>(findInCopy(Old));
      const NamedDecl *Found = nullptr;
      if (New && New != Old)
        for (const EnumConstantDecl *Enumerator : New->enumerators())
          if (Enumerator->getDeclName() == D->getDeclName())
            Found = Enumerator;
      return InCopy[D] = Found;
    }
    // A binding of an or-pattern is the one of the alternative that the copy is
    // for, at another location than the one that names in the code name.
    const NamedDecl *Found = nullptr;
    bool FromPattern = false;
    auto Consider = [&](const NamedDecl *New) {
      if (!New || New == D || New->getDeclName() != D->getDeclName())
        return;
      if (const NamedDecl *Source =
              SemaRef.Context.SourceOfPatternBinding.lookup(New)) {
        if (Source->getLocation() != D->getLocation())
          return;
        FromPattern = true;
      } else if (FromPattern || New->getKind() != D->getKind() ||
                 New->getLocation() != D->getLocation()) {
        return;
      }
      Found = New;
    };
    for (const DeclContext *DC = SemaRef.CurContext;
         DC && !DC->isFileContext() && !Found; DC = DC->getParent())
      for (const Decl *Local : DC->decls()) {
        Consider(dyn_cast<NamedDecl>(Local));
        if (auto *Bindings = dyn_cast<DecompositionDecl>(Local))
          for (const BindingDecl *Binding : Bindings->bindings())
            Consider(Binding);
      }
    return InCopy[D] = Found;
  }

  /// Adds the value of \p Mapped, which \p E names, if it is a constant that
  /// the code can depend on the value of: one that is read without a use of the
  /// object, or that \p E, which is not substituted yet, can read so.
  void addValue(const ValueDecl *Mapped, const DeclRefExpr *E) {
    if (const auto *Enumerator = dyn_cast<EnumConstantDecl>(Mapped)) {
      Enumerator->getInitVal().Profile(Key);
      return;
    }
    if (E->isNonOdrUse() != NOUR_Constant && !E->isValueDependent())
      return;
    const APValue *Value = nullptr;
    const VarDecl *Var = Mapped->getPotentiallyDecomposedVarDecl();
    if (Var && Var->getInit() && !Var->getInit()->isValueDependent() &&
        Var->isUsableInConstantExpressions(SemaRef.Context))
      Value = Var->evaluateValue();
    if (Value)
      Value->Profile(Key);
    else if (E->isNonOdrUse() == NOUR_Constant ||
             (Var && Var->getInit() && Var->getInit()->isValueDependent()))
      Shareable = false;
  }

  /// If \p D is a pack that the copy has the elements of (a function parameter
  /// pack, a pack that a pattern declares), the types of all of them are what
  /// the code depends on: an alternative can give the pack other elements.
  bool visitPack(ValueDecl *D) {
    auto *Found =
        SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(D);
    if (!Found)
      return false;
    SmallVector<ValueDecl *, 4> Elements;
    if (auto *Pack =
            Found->dyn_cast<LocalInstantiationScope::DeclArgumentPack *>())
      Elements.append(Pack->begin(), Pack->end());
    else if (auto *Binding = dyn_cast<BindingDecl>(cast<Decl *>(*Found));
             Binding && Binding != D && Binding->isParameterPack() &&
             Binding->getBinding())
      llvm::append_range(Elements, Binding->getBindingPackDecls());
    else
      return false;
    DependsOnCandidate |=
        D->getType()->isDependentType() || D->getType()->isUndeducedType();
    for (ValueDecl *Element : Elements) {
      if (Element->getType().isNull() ||
          Element->getType()->isUndeducedType()) {
        Shareable = false;
        return true;
      }
      addType(Element->getType());
    }
    // The end of the pack: the types of the next name are not elements.
    addType(QualType());
    return true;
  }
};
} // namespace

Decl *TemplateInstantiator::TransformDecl(SourceLocation Loc, Decl *D) {
  if (!D)
    return nullptr;
  if (isa<TranslationUnitDecl>(D))
    return D;

  // Substitutes the template arguments of a specialization (see below), and
  // tells whether any of them is another one (Changed).
  auto TransformArguments = [&](ArrayRef<TemplateArgument> Args,
                                SmallVectorImpl<TemplateArgument> &NewArgs,
                                bool &Changed) {
    auto TransformArg = [&](auto &&Self,
                            const TemplateArgument &Arg) -> TemplateArgument {
      if (Arg.getKind() == TemplateArgument::Pack) {
        SmallVector<TemplateArgument, 4> Pack;
        for (const auto &Element : Arg.pack_elements()) {
          TemplateArgument New = Self(Self, Element);
          if (New.isNull())
            return {};
          Pack.push_back(New);
        }
        return TemplateArgument::CreatePackCopy(SemaRef.Context, Pack);
      }
      TemplateArgumentLoc Input, Output;
      InventTemplateArgumentLoc(Arg, Input);
      if (TransformTemplateArgument(Input, Output))
        return {};
      return Output.getArgument();
    };
    for (const auto &Arg : Args) {
      TemplateArgument New = TransformArg(TransformArg, Arg);
      if (New.isNull())
        return false;
      Changed |= !New.structurallyEquals(Arg);
      NewArgs.push_back(New);
    }
    return true;
  };

  // The closure type that a specialization of a function template declares
  // (its return type is deduced: `twice(l)` returns the closure type of a
  // lambda that `twice` has) is another one in the specialization of the copy
  // of a handler, when the specialization is for a closure type of the handler
  // (`twice(twice(l))` names it: the type that the inner call has in the copy
  // is the argument of the outer one). It is the closure type of the same
  // lambda-expression in that specialization.
  if (copiesCaseCode())
    if (auto *Closure = dyn_cast<CXXRecordDecl>(D);
        Closure && Closure->isLambda())
      if (auto *Old = dyn_cast<FunctionDecl>(Closure->getDeclContext());
          Old && Old->isTemplateInstantiation() &&
          (specializationNamesLocalType(Old) ||
           memberOfClassNamingLocalType(Old)))
        if (auto *New = dyn_cast_or_null<FunctionDecl>(TransformDecl(Loc, Old));
            New && New != Old) {
          if (New->getReturnType()->isUndeducedType())
            SemaRef.DeduceReturnType(New, Loc, /*Diagnose=*/false);
          else
            SemaRef.InstantiateFunctionDefinition(Loc, New);
          for (Decl *Member : New->decls())
            if (auto *Other = dyn_cast<CXXRecordDecl>(Member);
                Other && Other->isLambda() &&
                Other->getLocation() == Closure->getLocation())
              return Other;
        }

  // A non-dependent expression can bind a reference template parameter to a
  // local static in a template. The resulting specialization still depends on
  // the identity of that local, even though its enclosing context does not.
  // Substitute its converted arguments, including deduced and defaulted ones,
  // rather than retaining a specialization bound to the pattern declaration.
  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    const auto *Args = FD->getTemplateSpecializationArgs();
    // The same holds in a copy of a handler for a specialization whose
    // template arguments name a local type: the closure type of a lambda in the
    // handler is a type of the copy (see transformsArgumentsBeforeCallee), and
    // the specialization that the lambda is passed to is the one of that type.
    // So does a member template of a class that names one (see below).
    bool MemberOfCopiedClass =
        copiesCaseCode() && memberOfClassNamingLocalType(FD);
    if (Args && (llvm::any_of(Args->asArray(),
                              [](const TemplateArgument &Arg) {
                                return Arg.isInstantiationDependent();
                              }) ||
                 (copiesCaseCode() && specializationNamesLocalType(FD)) ||
                 MemberOfCopiedClass)) {
      SmallVector<TemplateArgument, 4> NewArgs;
      bool Changed = false;
      if (!TransformArguments(Args->asArray(), NewArgs, Changed))
        return nullptr;
      if (Changed || MemberOfCopiedClass) {
        auto *FTD = cast_or_null<FunctionTemplateDecl>(
            TransformDecl(Loc, FD->getPrimaryTemplate()));
        if (!FTD)
          return nullptr;
        if (Changed || FTD != FD->getPrimaryTemplate())
          return SemaRef.InstantiateFunctionDeclaration(
              FTD, TemplateArgumentList::CreateCopy(SemaRef.Context, NewArgs),
              Loc);
      }
    }
  }

  // The class that is a specialization of a class template whose template
  // arguments name a local type is another class in a copy of a handler, for
  // the type of the copy (`std::optional<decltype(l)>` of a lambda that the
  // handler declares, the `overloaded<A, B>` that a class template argument
  // deduction makes of two of them).
  if (auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(D);
      Spec && !isa<ClassTemplatePartialSpecializationDecl>(Spec) &&
      copiesCaseCode() &&
      llvm::any_of(Spec->getTemplateArgs().asArray(),
                   templateArgumentNamesLocalType)) {
    SmallVector<TemplateArgument, 4> NewArgs;
    bool Changed = false;
    if (!TransformArguments(Spec->getTemplateArgs().asArray(), NewArgs,
                            Changed))
      return nullptr;
    if (Changed) {
      // The arguments are the converted ones: a pack is the elements that it
      // stands for, as they are written.
      TemplateArgumentListInfo ArgInfo(Loc, Loc);
      auto AddArgument = [&](auto &&Self, const TemplateArgument &Arg) -> void {
        if (Arg.getKind() == TemplateArgument::Pack) {
          for (const TemplateArgument &Element : Arg.pack_elements())
            Self(Self, Element);
          return;
        }
        ArgInfo.addArgument(
            SemaRef.getTrivialTemplateArgumentLoc(Arg, QualType(), Loc));
      };
      for (const TemplateArgument &Arg : NewArgs)
        AddArgument(AddArgument, Arg);
      QualType Type = SemaRef.CheckTemplateIdType(
          ElaboratedTypeKeyword::None,
          TemplateName(Spec->getSpecializedTemplate()), Loc, ArgInfo,
          /*Scope=*/nullptr, /*ForNestedNameSpecifier=*/false);
      if (Type.isNull())
        return nullptr;
      if (CXXRecordDecl *New = Type->getAsCXXRecordDecl())
        return New;
    }
  }

  // A member of such a class (a constructor, a member function, a member
  // template) that the code of the copy names is the member of the class of the
  // copy: the one that is declared for the same member of the class template.
  if (copiesCaseCode() && isa<NamedDecl>(D))
    if (const auto *Old = memberOfClassNamingLocalType(D)) {
      auto *New = dyn_cast_or_null<CXXRecordDecl>(
          TransformDecl(Loc, const_cast<CXXRecordDecl *>(Old)));
      if (!New)
        return nullptr;
      if (New != Old) {
        if (SemaRef.RequireCompleteType(Loc,
                                        SemaRef.Context.getCanonicalTagType(New),
                                        diag::err_incomplete_type))
          return nullptr;
        New = New->getDefinitionOrSelf();
        SemaRef.ForceDeclarationOfImplicitMembers(New);
        auto *Member = cast<NamedDecl>(D);
        DeclarationName Name = Member->getDeclName();
        // The names of constructors and destructors are the names of the class.
        CanQualType NewType = SemaRef.Context.getCanonicalTagType(New);
        if (Name.getNameKind() == DeclarationName::CXXConstructorName)
          Name = SemaRef.Context.DeclarationNames.getCXXConstructorName(NewType);
        else if (Name.getNameKind() == DeclarationName::CXXDestructorName)
          Name = SemaRef.Context.DeclarationNames.getCXXDestructorName(NewType);
        else if (Name.getNameKind() == DeclarationName::CXXConversionFunctionName)
          return D;
        // A friend function that the class defines (the comparison of the
        // iterator of a view): the one that the class of the copy defines
        // in the place of that one.
        if (Member->getFriendObjectKind() != Decl::FOK_None) {
          auto FriendsNamed = [&](const CXXRecordDecl *Class) {
            SmallVector<NamedDecl *, 4> Result;
            for (const FriendDecl *Friend : Class->friends())
              if (NamedDecl *Declared = Friend->getFriendDecl();
                  Declared && Declared->getDeclName() == Member->getDeclName())
                Result.push_back(Declared);
            return Result;
          };
          SmallVector<NamedDecl *, 4> OldFriends = FriendsNamed(Old);
          SmallVector<NamedDecl *, 4> NewFriends = FriendsNamed(New);
          for (auto [Index, Declared] : llvm::enumerate(OldFriends))
            if (Declared->getCanonicalDecl() == Member->getCanonicalDecl() &&
                Index < NewFriends.size())
              return NewFriends[Index];
          return D;
        }
        // A class that the class declares (a specialization of a member
        // template, such as the iterator of a view, or a nested class).
        if (auto *Nested = dyn_cast<CXXRecordDecl>(Member)) {
          auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(Nested);
          for (NamedDecl *Candidate : New->lookup(Name)) {
            if (Spec) {
              auto *NewTemplate = dyn_cast<ClassTemplateDecl>(Candidate);
              ClassTemplateDecl *OldTemplate = Spec->getSpecializedTemplate();
              if (!NewTemplate ||
                  !OldTemplate->getInstantiatedFromMemberTemplate() ||
                  !NewTemplate->getInstantiatedFromMemberTemplate() ||
                  OldTemplate->getInstantiatedFromMemberTemplate()
                          ->getCanonicalDecl() !=
                      NewTemplate->getInstantiatedFromMemberTemplate()
                          ->getCanonicalDecl())
                continue;
              SmallVector<TemplateArgument, 4> NewArgs;
              bool Changed = false;
              if (!TransformArguments(Spec->getTemplateArgs().asArray(),
                                      NewArgs, Changed))
                return nullptr;
              TemplateArgumentListInfo ArgInfo(Loc, Loc);
              auto AddArgument = [&](auto &&Self,
                                     const TemplateArgument &Arg) -> void {
                if (Arg.getKind() == TemplateArgument::Pack) {
                  for (const TemplateArgument &Element : Arg.pack_elements())
                    Self(Self, Element);
                  return;
                }
                ArgInfo.addArgument(SemaRef.getTrivialTemplateArgumentLoc(
                    Arg, QualType(), Loc));
              };
              for (const TemplateArgument &Arg : NewArgs)
                AddArgument(AddArgument, Arg);
              QualType Type = SemaRef.CheckTemplateIdType(
                  ElaboratedTypeKeyword::None, TemplateName(NewTemplate), Loc,
                  ArgInfo, /*Scope=*/nullptr, /*ForNestedNameSpecifier=*/false);
              if (Type.isNull())
                return nullptr;
              if (CXXRecordDecl *Found = Type->getAsCXXRecordDecl())
                return Found;
              continue;
            }
            auto *NewNested = dyn_cast<CXXRecordDecl>(Candidate);
            if (NewNested && Nested->getInstantiatedFromMemberClass() &&
                NewNested->getInstantiatedFromMemberClass() ==
                    Nested->getInstantiatedFromMemberClass())
              return NewNested;
          }
          return D;
        }
        for (NamedDecl *Candidate : New->lookup(Name)) {
          if (Candidate->getKind() != Member->getKind())
            continue;
          const Decl *Pattern = patternOfMember(Member);
          if (Pattern) {
            const Decl *CandidatePattern = patternOfMember(Candidate);
            if (CandidatePattern &&
                CandidatePattern->getCanonicalDecl() ==
                    Pattern->getCanonicalDecl())
              return Candidate;
            continue;
          }
          // What the compiler declares (the copy constructor) or a member of
          // another kind that has the name of its own.
          if (const auto *Method = dyn_cast<CXXMethodDecl>(Member)) {
            const auto *Other = cast<CXXMethodDecl>(Candidate);
            if (Other->isImplicit() == Method->isImplicit() &&
                Other->getNumParams() == Method->getNumParams() &&
                Other->isCopyAssignmentOperator() ==
                    Method->isCopyAssignmentOperator() &&
                Other->isMoveAssignmentOperator() ==
                    Method->isMoveAssignmentOperator() &&
                (!isa<CXXConstructorDecl>(Method) ||
                 (cast<CXXConstructorDecl>(Method)->isCopyConstructor() ==
                      cast<CXXConstructorDecl>(Other)->isCopyConstructor() &&
                  cast<CXXConstructorDecl>(Method)->isMoveConstructor() ==
                      cast<CXXConstructorDecl>(Other)->isMoveConstructor())))
              return Candidate;
            continue;
          }
          return Candidate;
        }
      }
    }

  if (TemplateTemplateParmDecl *TTP = dyn_cast<TemplateTemplateParmDecl>(D)) {
    if (TTP->getDepth() < TemplateArgs.getNumLevels()) {
      // If the corresponding template argument is NULL or non-existent, it's
      // because we are performing instantiation from explicitly-specified
      // template arguments in a function template, but there were some
      // arguments left unspecified.
      if (!TemplateArgs.hasTemplateArgument(TTP->getDepth(),
                                            TTP->getPosition())) {
        IsIncomplete = true;
        return BailOutOnIncomplete ? nullptr : D;
      }

      TemplateArgument Arg = TemplateArgs(TTP->getDepth(), TTP->getPosition());

      if (TTP->isParameterPack()) {
        assert(Arg.getKind() == TemplateArgument::Pack &&
               "Missing argument pack");
        Arg = SemaRef.getPackSubstitutedTemplateArgument(Arg);
      }

      TemplateName Template = Arg.getAsTemplate();
      assert(!Template.isNull() && Template.getAsTemplateDecl() &&
             "Wrong kind of template template argument");
      return Template.getAsTemplateDecl();
    }

    // Fall through to find the instantiated declaration for this template
    // template parameter.
  }

  if (ParmVarDecl *PVD = dyn_cast<ParmVarDecl>(D);
      PVD && SemaRef.CurrentInstantiationScope &&
      (SemaRef.inConstraintSubstitution() ||
       SemaRef.inParameterMappingSubstitution()) &&
      maybeInstantiateFunctionParameterToScope(PVD))
    return nullptr;

  return SemaRef.FindInstantiatedDecl(Loc, cast<NamedDecl>(D), TemplateArgs);
}

bool TemplateInstantiator::maybeInstantiateFunctionParameterToScope(
    ParmVarDecl *OldParm) {
  if (SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(OldParm))
    return false;

  if (!OldParm->isParameterPack())
    return !TransformFunctionTypeParam(OldParm, /*indexAdjustment=*/0,
                                       /*NumExpansions=*/std::nullopt,
                                       /*ExpectParameterPack=*/false);

  SmallVector<UnexpandedParameterPack, 2> Unexpanded;

  // Find the parameter packs that could be expanded.
  TypeLoc TL = OldParm->getTypeSourceInfo()->getTypeLoc();
  PackExpansionTypeLoc ExpansionTL = TL.castAs<PackExpansionTypeLoc>();
  TypeLoc Pattern = ExpansionTL.getPatternLoc();
  SemaRef.collectUnexpandedParameterPacks(Pattern, Unexpanded);
  assert(!Unexpanded.empty() && "Pack expansion without parameter packs?");

  bool ShouldExpand = false;
  bool RetainExpansion = false;
  UnsignedOrNone OrigNumExpansions =
      ExpansionTL.getTypePtr()->getNumExpansions();
  UnsignedOrNone NumExpansions = OrigNumExpansions;
  if (TryExpandParameterPacks(ExpansionTL.getEllipsisLoc(),
                              Pattern.getSourceRange(), Unexpanded,
                              /*FailOnPackProducingTemplates=*/true,
                              ShouldExpand, RetainExpansion, NumExpansions))
    return true;

  assert(ShouldExpand && !RetainExpansion &&
         "Shouldn't preserve pack expansion when evaluating constraints");
  ExpandingFunctionParameterPack(OldParm);
  for (unsigned I = 0; I != *NumExpansions; ++I) {
    Sema::ArgPackSubstIndexRAII SubstIndex(getSema(), I);
    if (!TransformFunctionTypeParam(OldParm, /*indexAdjustment=*/0,
                                    /*NumExpansions=*/OrigNumExpansions,
                                    /*ExpectParameterPack=*/false))
      return true;
  }
  return false;
}

bool Sema::InstantiateFunctionParameterPacksOfConstraint(
    SourceLocation Loc, ArrayRef<UnexpandedParameterPack> Unexpanded,
    const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!CurrentInstantiationScope)
    return false;
  TemplateInstantiator Instantiator(*this, TemplateArgs, Loc,
                                    DeclarationName());
  return llvm::any_of(Unexpanded, [&](const UnexpandedParameterPack &Pack) {
    auto *Parm =
        dyn_cast_if_present<ParmVarDecl>(Pack.first.dyn_cast<NamedDecl *>());
    return Parm && Instantiator.instantiateFunctionParameterOfConstraint(Parm);
  });
}

bool TemplateInstantiator::transformsArgumentsBeforeCallee(const CallExpr *E) {
  return copiesCaseCode() && callsSpecializationForLocalType(E);
}

bool clang::callsSpecializationForLocalType(const CallExpr *E) {
  const Expr *Callee = E->getCallee()->IgnoreParenImpCasts();
  const ValueDecl *D = nullptr;
  if (const auto *Ref = dyn_cast<DeclRefExpr>(Callee))
    D = Ref->getDecl();
  else if (const auto *Member = dyn_cast<MemberExpr>(Callee))
    D = Member->getMemberDecl();
  const auto *FD = dyn_cast_or_null<FunctionDecl>(D);
  return FD && specializationNamesLocalType(FD);
}

FunctionDecl *clang::getHiddenBodyOf(Expr *E) {
  struct Finder : DynamicRecursiveASTVisitor {
    FunctionDecl *Body = nullptr;
    bool Found = false;
    bool declaredIn(DeclContext *DC) {
      while (isa<ExpansionStmtDecl, CapturedDecl>(DC))
        DC = DC->getParent();
      Found = true;
      if (isDoExprBodyContext(DC))
        Body = cast<FunctionDecl>(DC);
      return false;
    }
    bool TraverseDecl(Decl *D) override {
      return !D || declaredIn(D->getDeclContext());
    }
    bool TraverseLambdaExpr(LambdaExpr *L) override {
      return declaredIn(L->getLambdaClass()->getDeclContext());
    }
  } Search;
  Search.TraverseStmt(E);
  return Search.Body;
}

Decl *clang::getDeclInCopyOfCode(Sema &S, SourceLocation Loc, Decl *D) {
  auto OfSpecialization = [](const Decl *D) {
    const auto *FD = dyn_cast<FunctionDecl>(D);
    const auto *RD = dyn_cast<CXXRecordDecl>(D);
    return (FD && specializationNamesLocalType(FD)) ||
           (RD && classNamesLocalType(RD)) || memberOfClassNamingLocalType(D);
  };
  // (The closure type of a lambda-expression in a specialization is another
  // one in the specialization of the copy.)
  auto *Closure = dyn_cast<CXXRecordDecl>(D);
  if (!OfSpecialization(D) &&
      !(Closure && Closure->isLambda() &&
        OfSpecialization(cast<Decl>(Closure->getDeclContext()))))
    return D;
  MultiLevelTemplateArgumentList NoArgs;
  TemplateInstantiator Instantiator(S, NoArgs, Loc, DeclarationName());
  return Instantiator.TransformDecl(Loc, D);
}

namespace {
/// The entity that a declaration of the code of a handler is, in the copy of
/// the handler that is being made: the copies of the code declare one entity
/// for a declaration of it (the code is one statement, however many copies are
/// made), when what the entity is does not depend on the copy. A declaration is
/// told by the function that the copy is in (the specialization, for a function
/// that is an instantiation), where it was written and its name. The entity of
/// it is told by the path of iterations that the copy is made for (the index of
/// the iteration of each expansion statement that is being substituted,
/// outermost first, and of the element of each pack that is being expanded: the
/// code of another iteration declares the entities of that iteration) and by
/// the key, the types and values that the entity depends on, which are not the
/// same for each copy when they depend on the candidate (the type of a name
/// that an alternative declares with a placeholder). One rule for every kind of
/// declaration that has an entity: a closure type, a local class, union or
/// enumeration, a variable with static storage duration.
class EntityOfCopies {
  Sema &SemaRef;
  Sema::CaseCodeDiagnostics::SharedEntityId Id;
  SmallVector<unsigned, 4> Path;
  llvm::FoldingSetNodeID Key;

public:
  EntityOfCopies(Sema &SemaRef, const Decl *Declaration,
                 const llvm::FoldingSetNodeID &Key)
      : SemaRef(SemaRef), Key(Key) {
    const void *Name = nullptr;
    if (const auto *Named = dyn_cast<NamedDecl>(Declaration))
      Name = Named->getDeclName().getAsOpaquePtr();
    Id = {SemaRef.CurContext, Declaration->getLocation().getRawEncoding(),
          Name};
    // The iterations that are being substituted: each of them has a context of
    // its own on the stack, with the index as the argument.
    for (const Sema::CodeSynthesisContext &Context :
         SemaRef.CodeSynthesisContexts) {
      if (Context.Kind !=
              Sema::CodeSynthesisContext::ExpansionStmtInstantiation ||
          Context.template_arguments().empty())
        continue;
      const TemplateArgument &Index = Context.template_arguments().front();
      if (Index.getKind() == TemplateArgument::Integral)
        Path.push_back(Index.getAsIntegral().getZExtValue());
    }
    // The elements of the packs that are being expanded (all of them: the
    // pattern of an expansion can be in the pattern of another).
    Path.push_back(~0u);
    SemaRef.getIndicesOfPackExpansions(Path);
  }

  /// The entity that an earlier copy declared for the declaration.
  NamedDecl *find() const {
    auto Found = SemaRef.CaseCodeDiags.SharedEntities.find(Id);
    if (Found == SemaRef.CaseCodeDiags.SharedEntities.end())
      return nullptr;
    for (const Sema::CaseCodeDiagnostics::SharedEntity &Entity : Found->second)
      if (llvm::equal(Entity.Path, Path) && Entity.Key == Key)
        return Entity.Entity;
    return nullptr;
  }

  void record(NamedDecl *Entity) const {
    SemaRef.CaseCodeDiags.SharedEntities[Id].push_back(
        {llvm::SmallVector<unsigned, 2>(Path.begin(), Path.end()), Key,
         Entity});
  }
};
} // namespace

ExprResult TemplateInstantiator::ShareClosureTypeOfCopy(LambdaExpr *Old,
                                                        ExprResult Result) {
  Expr *Transformed = Result.get();
  auto *Bind = dyn_cast<CXXBindTemporaryExpr>(Transformed);
  auto *Copy = dyn_cast<LambdaExpr>(Bind ? Bind->getSubExpr() : Transformed);
  if (!Copy || Copy == Old)
    return Result;

  CXXRecordDecl *OldClass = Old->getLambdaClass();
  CXXRecordDecl *NewClass = Copy->getLambdaClass();
  if (NewClass->isInvalidDecl())
    return Result;

  NamesThatTheCopyDeclaresAgain Names(SemaRef);
  Names.collect(Old);
  if (!Names.Shareable)
    return Result;

  // The first copy that has the closure type declares it, with the body that
  // that copy has (the code that the handler was parsed with is completed for
  // each copy: the case conditions that it has are expanded for the
  // candidates), and the copies that have it too use it.
  // (The closure type of a copy that is made where the code of an outer pattern
  // is parsed is still a dependent one, and is not that of the copies that are
  // made when that pattern is expanded.)
  CXXRecordDecl *Shared = nullptr;
  Names.Key.AddBoolean(
      SemaRef.isCopyInUnexpandedPattern(OldClass->getLocation()));
  EntityOfCopies Entity(SemaRef, OldClass, Names.Key);
  if (auto *Found = Entity.find()) {
    Shared = cast<CXXRecordDecl>(Found);
  } else {
    Entity.record(NewClass);
    return Result;
  }
  if (Shared == NewClass)
    return Result;

  // The captures that the copies make are those that the closure type has.
  auto SharedFields = Shared->fields(), NewFields = NewClass->fields();
  if (std::distance(SharedFields.begin(), SharedFields.end()) !=
          std::distance(NewFields.begin(), NewFields.end()) ||
      !llvm::all_of(llvm::zip(SharedFields, NewFields), [&](auto Fields) {
        return SemaRef.Context.hasSameType(std::get<0>(Fields)->getType(),
                                           std::get<1>(Fields)->getType());
      }))
    return Result;

  // The lambda-expressions in the body are those of the shared closure type as
  // well, for a value of the type of one of them that the body returns.
  struct LambdasInBody : DynamicRecursiveASTVisitor {
    SmallVector<CXXRecordDecl *, 4> Classes;
    explicit LambdasInBody(CXXRecordDecl *Class) {
      if (CXXMethodDecl *Call = Class->getLambdaCallOperator())
        TraverseStmt(Call->getBody());
    }
    bool VisitLambdaExpr(LambdaExpr *Lambda) override {
      Classes.push_back(Lambda->getLambdaClass());
      return true;
    }
  } SharedLambdas(Shared), NewLambdas(NewClass);
  if (SharedLambdas.Classes.size() == NewLambdas.Classes.size())
    for (CXXRecordDecl *Class : LambdasInBody(OldClass).Classes)
      if (auto *Found =
              SemaRef.CurrentInstantiationScope->getInstantiationOfIfExists(
                  Class))
        for (auto [New, InShared] :
             llvm::zip_equal(NewLambdas.Classes, SharedLambdas.Classes))
          if (Found->dyn_cast<Decl *>() == New &&
              New->getLocation() == InShared->getLocation())
            leaveWithClosureType(Class, InShared);

  SmallVector<Expr *, 4> Inits(Copy->capture_inits().begin(),
                               Copy->capture_inits().end());
  LambdaExpr *Rebuilt = LambdaExpr::Create(
      SemaRef.Context, Shared, Copy->getIntroducerRange(),
      Copy->getCaptureDefault(), Copy->getCaptureDefaultLoc(),
      Copy->hasExplicitParameters(), Copy->hasExplicitResultType(), Inits,
      Copy->getEndLoc(), Copy->containsUnexpandedParameterPack());
  if (Bind)
    return SemaRef.MaybeBindToTemporary(Rebuilt);
  return Rebuilt;
}

Decl *TemplateInstantiator::TransformDefinition(SourceLocation Loc, Decl *D) {
  // A local class or enumeration of a function that does not depend on the
  // template arguments (the handler of a case condition that is expanded for
  // each of its candidates is such a function) is not substituted: nothing in
  // it depends on the candidate, and the names that the transformed code uses
  // for its members and enumerators are those of the declaration that was
  // parsed. An instantiation would be a second type next to the first one.
  //
  // That is not so for the class that names what the candidate gives a type of
  // its own (`decltype(a)` of a name that an alternative of an or-pattern
  // declares with a placeholder: a member, a base, the underlying type of an
  // enumeration): a copy of the handler has the class that has that type, and
  // the copies that give the names the same types have the same class. The
  // class of a function that is a template is declared by the instantiation of
  // the function, and the copies of its handler have one class for the
  // declaration too, however many of them there are.
  //
  // The class of the body of an expansion statement is not one that is declared
  // once where it is written: the body is substituted for each iteration, which
  // declares the class again (and the copies of the handler that the iteration
  // makes share that one).
  const DeclContext *TagContext = D->getDeclContext();
  bool InExpansionBody = false;
  while (isa<ExpansionStmtDecl>(TagContext)) {
    TagContext = TagContext->getParent();
    InExpansionBody = true;
  }
  if (auto *Tag = dyn_cast<TagDecl>(D);
      Tag && TagContext->isFunctionOrMethod() &&
      (!isa<CXXRecordDecl>(Tag) || !cast<CXXRecordDecl>(Tag)->isLambda())) {
    // (A class of the code of a pattern whose names have no type yet is
    // declared by every copy, whatever it names: it is a dependent type until
    // then, and no object of it can be made from the parsed one.)
    bool OfNonTemplate = !TagContext->isDependentContext() &&
                         !InExpansionBody && !Tag->dependsOnPattern();
    if (OfNonTemplate && (!copiesCaseCode() || !Tag->isCompleteDefinition()))
      return D;
    // (The declaration of a class that is declared before it is defined is an
    // entity of its own: the copies that name it name the same class, as the
    // one that is defined is made from it.)
    if (OfNonTemplate || declaresEntitiesOfCopies()) {
      // A class that is declared before it is defined is the class that is
      // defined: the declaration is of the entity that the definition makes
      // for the types that the copy has, one entity for each.
      TagDecl *Defined = Tag->getDefinition();
      NamesThatTheCopyDeclaresAgain Names(SemaRef);
      Names.collect(Defined ? Defined : Tag);
      if (OfNonTemplate && (!Names.DependsOnCandidate || !Names.Shareable))
        return D;
      if (Names.Shareable) {
        // The types of the bases and the members that the class has make it
        // another class for a copy where they name something of the copy in a
        // way that the code does not show (the code that is substituted for an
        // iteration is the code of one copy). A type that is not known yet
        // depends on names that the code does show.
        auto AddType = [&](QualType T) {
          Names.addType(T.isNull() || T->isDependentType() ? QualType() : T);
        };
        AddType(QualType());
        if (auto *Record = dyn_cast<CXXRecordDecl>(Defined ? Defined : Tag);
            Record && Record->hasDefinition()) {
          for (const CXXBaseSpecifier &Base : Record->bases())
            AddType(Base.getType());
          for (const FieldDecl *Field : Record->fields())
            AddType(Field->getType());
        } else if (auto *Enum = dyn_cast<EnumDecl>(Defined ? Defined : Tag)) {
          AddType(Enum->getIntegerType());
        }
        // (Nor is the class that is still a dependent type, in a copy that is
        // made where the code of an outer pattern is parsed, the one of the
        // copies that are made when that pattern is expanded.)
        Names.Key.AddBoolean(
            SemaRef.isCopyInUnexpandedPattern(Tag->getLocation()));
        EntityOfCopies Entity(SemaRef, Tag, Names.Key);
        if (auto *Shared = Entity.find()) {
          getSema().CurrentInstantiationScope->ReInstantiatedLocal(D, Shared);
          return Shared;
        }
        Decl *Inst = getSema().SubstDecl(D, getSema().CurContext, TemplateArgs);
        if (!Inst)
          return nullptr;
        getSema().CurrentInstantiationScope->InstantiatedLocal(D, Inst);
        Entity.record(cast<NamedDecl>(Inst));
        return Inst;
      }
    }
  }

  // A variable with static storage duration that the handler of a case
  // condition declares is one variable, however many copies of the handler
  // the expansion makes ([stmt.dcl]: the handler is one statement): the
  // copies do not declare a variable each. The first copy declares it, and
  // the others name it, when the declaration is the same code in each of
  // them, or have a declaration of their own and the number that makes the
  // variables one for the code generator (see numberStaticLocalOfCaseCopy).
  //
  // The copies that give the variable another type declare another variable
  // (`static decltype(a) n;`, where `a` has a type that depends on the
  // candidate): the one that has their type is the one that they share. So do
  // the iterations of an expansion statement, which each have a variable.
  auto *Var = dyn_cast<VarDecl>(D);
  std::optional<EntityOfCopies> Entity;
  if (Var && Var->isStaticLocal() && !Var->isInvalidDecl() &&
      declaresEntitiesOfCopies()) {
    NamesThatTheCopyDeclaresAgain Names(SemaRef);
    // The type of an anonymous union is declared with the variable, and is no
    // type of the copies until then: what it names tells whether it is the
    // same one.
    CXXRecordDecl *Union = Var->getType()->getAsCXXRecordDecl();
    if (Union && !Union->isAnonymousStructOrUnion())
      Union = nullptr;
    if (Union) {
      Names.collect(Union);
    } else {
      QualType Type = Var->getType();
      if (TypeSourceInfo *Written = Var->getTypeSourceInfo()) {
        TypeSourceInfo *Substituted = TransformType(Written);
        Type = Substituted ? Substituted->getType() : QualType();
      }
      if (Type.isNull())
        Names.Shareable = false;
      else
        Names.addType(Type);
    }
    if (Names.Shareable) {
      Entity.emplace(SemaRef, Var, Names.Key);
      if (auto *Shared = cast_or_null<VarDecl>(Entity->find());
          Shared && !isa<DecompositionDecl>(Var)) {
        // Not a variable whose initializer is not the same code in each copy.
        StaticInitializerIsCopyIndependent Check;
        if (const Expr *Init = Var->getInit())
          Check.TraverseStmt(const_cast<Expr *>(Init));
        if (Check.Independent) {
          getSema().CurrentInstantiationScope->ReInstantiatedLocal(D, Shared);
          if (Union)
            getSema().CurrentInstantiationScope->ReInstantiatedLocal(
                Union, Shared->getType()->getAsCXXRecordDecl());
          return Shared;
        }
      }
    }
  }

  Decl *Inst = getSema().SubstDecl(D, getSema().CurContext, TemplateArgs);
  if (!Inst)
    return nullptr;

  getSema().CurrentInstantiationScope->InstantiatedLocal(D, Inst);
  if (Entity) {
    auto *Earlier = cast_or_null<VarDecl>(Entity->find());
    getSema().numberStaticLocalOfCaseCopy(cast<VarDecl>(Inst), Earlier);
    if (!Earlier)
      Entity->record(cast<VarDecl>(Inst));
  }
  return Inst;
}

bool TemplateInstantiator::TransformExceptionSpec(
    SourceLocation Loc, FunctionProtoType::ExceptionSpecInfo &ESI,
    SmallVectorImpl<QualType> &Exceptions, bool &Changed) {
  if (ESI.Type == EST_Uninstantiated) {
    ESI.instantiate();
    Changed = true;
  }
  return inherited::TransformExceptionSpec(Loc, ESI, Exceptions, Changed);
}

NamedDecl *
TemplateInstantiator::TransformFirstQualifierInScope(NamedDecl *D,
                                                     SourceLocation Loc) {
  // If the first part of the nested-name-specifier was a template type
  // parameter, instantiate that type parameter down to a tag type.
  if (TemplateTypeParmDecl *TTPD = dyn_cast_or_null<TemplateTypeParmDecl>(D)) {
    const TemplateTypeParmType *TTP
      = cast<TemplateTypeParmType>(getSema().Context.getTypeDeclType(TTPD));

    if (TTP->getDepth() < TemplateArgs.getNumLevels()) {
      // FIXME: This needs testing w/ member access expressions.
      TemplateArgument Arg = TemplateArgs(TTP->getDepth(), TTP->getIndex());

      if (TTP->isParameterPack()) {
        assert(Arg.getKind() == TemplateArgument::Pack &&
               "Missing argument pack");

        if (!getSema().ArgPackSubstIndex)
          return nullptr;

        Arg = SemaRef.getPackSubstitutedTemplateArgument(Arg);
      }

      QualType T = Arg.getAsType();
      if (T.isNull())
        return cast_or_null<NamedDecl>(TransformDecl(Loc, D));

      if (const TagType *Tag = T->getAs<TagType>())
        return Tag->getDecl();

      // The resulting type is not a tag; complain.
      getSema().Diag(Loc, diag::err_nested_name_spec_non_tag) << T;
      return nullptr;
    }
  }

  return cast_or_null<NamedDecl>(TransformDecl(Loc, D));
}

VarDecl *
TemplateInstantiator::RebuildExceptionDecl(VarDecl *ExceptionDecl,
                                           TypeSourceInfo *Declarator,
                                           SourceLocation StartLoc,
                                           SourceLocation NameLoc,
                                           IdentifierInfo *Name) {
  VarDecl *Var = inherited::RebuildExceptionDecl(ExceptionDecl, Declarator,
                                                 StartLoc, NameLoc, Name);
  if (Var)
    getSema().CurrentInstantiationScope->InstantiatedLocal(ExceptionDecl, Var);
  return Var;
}

VarDecl *TemplateInstantiator::RebuildObjCExceptionDecl(VarDecl *ExceptionDecl,
                                                        TypeSourceInfo *TSInfo,
                                                        QualType T) {
  VarDecl *Var = inherited::RebuildObjCExceptionDecl(ExceptionDecl, TSInfo, T);
  if (Var)
    getSema().CurrentInstantiationScope->InstantiatedLocal(ExceptionDecl, Var);
  return Var;
}

TemplateName TemplateInstantiator::TransformTemplateName(
    NestedNameSpecifierLoc &QualifierLoc, SourceLocation TemplateKWLoc,
    TemplateName Name, SourceLocation NameLoc, QualType ObjectType,
    NamedDecl *FirstQualifierInScope, bool AllowInjectedClassName) {
  if (Name.getKind() == TemplateName::Template) {
    assert(!QualifierLoc && "Unexpected qualifier");
    if (auto *TTP =
            dyn_cast<TemplateTemplateParmDecl>(Name.getAsTemplateDecl());
        TTP && TTP->getDepth() < TemplateArgs.getNumLevels()) {
      // If the corresponding template argument is NULL or non-existent, it's
      // because we are performing instantiation from explicitly-specified
      // template arguments in a function template, but there were some
      // arguments left unspecified.
      if (!TemplateArgs.hasTemplateArgument(TTP->getDepth(),
                                            TTP->getPosition())) {
        IsIncomplete = true;
        return BailOutOnIncomplete ? TemplateName() : Name;
      }

      TemplateArgument Arg = TemplateArgs(TTP->getDepth(), TTP->getPosition());

      if (TemplateArgs.isRewrite()) {
        // We're rewriting the template parameter as a reference to another
        // template parameter.
        Arg = getTemplateArgumentPackPatternForRewrite(Arg);
        assert(Arg.getKind() == TemplateArgument::Template &&
               "unexpected nontype template argument kind in template rewrite");
        return Arg.getAsTemplate();
      }

      auto [AssociatedDecl, Final] =
          TemplateArgs.getAssociatedDecl(TTP->getDepth());
      UnsignedOrNone PackIndex = std::nullopt;
      if (TTP->isParameterPack()) {
        assert(Arg.getKind() == TemplateArgument::Pack &&
               "Missing argument pack");

        if (!getSema().ArgPackSubstIndex) {
          // We have the template argument pack to substitute, but we're not
          // actually expanding the enclosing pack expansion yet. So, just
          // keep the entire argument pack.
          return getSema().Context.getSubstTemplateTemplateParmPack(
              Arg, AssociatedDecl, TTP->getIndex(), Final);
        }

        PackIndex = SemaRef.getPackIndex(Arg);
        Arg = SemaRef.getPackSubstitutedTemplateArgument(Arg);
      }

      //Arg.dump();
      TemplateName Template = Arg.getAsTemplate();
      assert(!Template.isNull() && "Null template template argument");
      return getSema().Context.getSubstTemplateTemplateParm(
          Template, AssociatedDecl, TTP->getIndex(), PackIndex, Final);
    }
  }

  if (SubstTemplateTemplateParmPackStorage *SubstPack
      = Name.getAsSubstTemplateTemplateParmPack()) {
    if (!getSema().ArgPackSubstIndex)
      return Name;

    TemplateArgument Pack = SubstPack->getArgumentPack();
    TemplateName Template =
        SemaRef.getPackSubstitutedTemplateArgument(Pack).getAsTemplate();
    return getSema().Context.getSubstTemplateTemplateParm(
        Template, SubstPack->getAssociatedDecl(), SubstPack->getIndex(),
        SemaRef.getPackIndex(Pack), SubstPack->getFinal());
  }

  return inherited::TransformTemplateName(
      QualifierLoc, TemplateKWLoc, Name, NameLoc, ObjectType,
      FirstQualifierInScope, AllowInjectedClassName);
}

ExprResult
TemplateInstantiator::TransformPredefinedExpr(PredefinedExpr *E) {
  if (!E->isTypeDependent())
    return E;

  return getSema().BuildPredefinedExpr(E->getLocation(), E->getIdentKind());
}

ExprResult
TemplateInstantiator::TransformTemplateParmRefExpr(Expr *E,
                                               NonTypeTemplateParmDecl *NTTP) {
  if (TemplateArgs.retainInnerDepths() &&
      NTTP->getDepth() >= TemplateArgs.getNumLevels())
    return E;
  // If the corresponding template argument is NULL or non-existent, it's
  // because we are performing instantiation from explicitly-specified
  // template arguments in a function template, but there were some
  // arguments left unspecified.
  if (!TemplateArgs.hasTemplateArgument(NTTP->getDepth(),
                                        NTTP->getPosition())) {
    IsIncomplete = true;
    return BailOutOnIncomplete ? ExprError() : E;
  }

  TemplateArgument Arg = TemplateArgs(NTTP->getDepth(), NTTP->getPosition());

  if (TemplateArgs.isRewrite()) {
    // We're rewriting the template parameter as a reference to another
    // template parameter.
    Arg = getTemplateArgumentPackPatternForRewrite(Arg);
    assert(Arg.getKind() == TemplateArgument::Expression &&
           "unexpected nontype template argument kind in template rewrite");
    // FIXME: This can lead to the same subexpression appearing multiple times
    // in a complete expression.
    return Arg.getAsExpr();
  }

  auto [AssociatedDecl, Final] =
      TemplateArgs.getAssociatedDecl(NTTP->getDepth());
  UnsignedOrNone PackIndex = std::nullopt;
  if (NTTP->isParameterPack()) {
    assert(Arg.getKind() == TemplateArgument::Pack &&
           "Missing argument pack");

    if (!getSema().ArgPackSubstIndex) {
      // We have an argument pack, but we can't select a particular argument
      // out of it yet. Therefore, we'll build an expression to hold on to that
      // argument pack.
      QualType TargetType = SemaRef.SubstType(NTTP->getType(), TemplateArgs,
                                              E->getExprLoc(),
                                              NTTP->getDeclName());
      if (TargetType.isNull())
        return ExprError();

      QualType ExprType = TargetType.getNonLValueExprType(SemaRef.Context);
      if (TargetType->isRecordType())
        ExprType.addConst();
      return new (SemaRef.Context) SubstNonTypeTemplateParmPackExpr(
          ExprType, TargetType->isReferenceType() ? VK_LValue : VK_PRValue,
          E->getExprLoc(), Arg, AssociatedDecl, NTTP->getPosition(), Final);
    }
    PackIndex = SemaRef.getPackIndex(Arg);
    Arg = SemaRef.getPackSubstitutedTemplateArgument(Arg);
  }
  return SemaRef.BuildSubstNonTypeTemplateParmExpr(
      AssociatedDecl, NTTP, E->getExprLoc(), Arg, PackIndex, Final);
}

const AnnotateAttr *
TemplateInstantiator::TransformAnnotateAttr(const AnnotateAttr *AA) {
  SmallVector<Expr *> Args;
  for (Expr *Arg : AA->args()) {
    ExprResult Res = getDerived().TransformExpr(Arg);
    if (Res.isUsable())
      Args.push_back(Res.get());
  }
  return AnnotateAttr::CreateImplicit(getSema().Context, AA->getAnnotation(),
                                      Args.data(), Args.size(), AA->getRange());
}

const CXXAssumeAttr *
TemplateInstantiator::TransformCXXAssumeAttr(const CXXAssumeAttr *AA) {
  ExprResult Res = getDerived().TransformExpr(AA->getAssumption());
  if (!Res.isUsable())
    return AA;

  if (!(Res.get()->getDependence() & ExprDependence::TypeValueInstantiation)) {
    Res = getSema().BuildCXXAssumeExpr(Res.get(), AA->getAttrName(),
                                       AA->getRange());
    if (!Res.isUsable())
      return AA;
  }

  return CXXAssumeAttr::CreateImplicit(getSema().Context, Res.get(),
                                       AA->getRange());
}

const LoopHintAttr *
TemplateInstantiator::TransformLoopHintAttr(const LoopHintAttr *LH) {
  Expr *TransformedExpr = getDerived().TransformExpr(LH->getValue()).get();

  if (TransformedExpr == LH->getValue())
    return LH;

  // Generate error if there is a problem with the value.
  if (getSema().CheckLoopHintExpr(TransformedExpr, LH->getLocation(),
                                  LH->getSemanticSpelling() ==
                                      LoopHintAttr::Pragma_unroll))
    return LH;

  LoopHintAttr::OptionType Option = LH->getOption();
  LoopHintAttr::LoopHintState State = LH->getState();

  llvm::APSInt ValueAPS =
      TransformedExpr->EvaluateKnownConstInt(getSema().getASTContext());
  // The values of 0 and 1 block any unrolling of the loop.
  if (ValueAPS.isZero() || ValueAPS.isOne()) {
    Option = LoopHintAttr::Unroll;
    State = LoopHintAttr::Disable;
  }

  // Create new LoopHintValueAttr with integral expression in place of the
  // non-type template parameter.
  return LoopHintAttr::CreateImplicit(getSema().Context, Option, State,
                                      TransformedExpr, *LH);
}
const NoInlineAttr *TemplateInstantiator::TransformStmtNoInlineAttr(
    const Stmt *OrigS, const Stmt *InstS, const NoInlineAttr *A) {
  if (!A || getSema().CheckNoInlineAttr(OrigS, InstS, *A))
    return nullptr;

  return A;
}
const AlwaysInlineAttr *TemplateInstantiator::TransformStmtAlwaysInlineAttr(
    const Stmt *OrigS, const Stmt *InstS, const AlwaysInlineAttr *A) {
  if (!A || getSema().CheckAlwaysInlineAttr(OrigS, InstS, *A))
    return nullptr;

  return A;
}

const CodeAlignAttr *
TemplateInstantiator::TransformCodeAlignAttr(const CodeAlignAttr *CA) {
  Expr *TransformedExpr = getDerived().TransformExpr(CA->getAlignment()).get();
  return getSema().BuildCodeAlignAttr(*CA, TransformedExpr);
}
const OpenACCRoutineDeclAttr *
TemplateInstantiator::TransformOpenACCRoutineDeclAttr(
    const OpenACCRoutineDeclAttr *A) {
  llvm_unreachable("RoutineDecl should only be a declaration attribute, as it "
                   "applies to a Function Decl (and a few places for VarDecl)");
}

ExprResult TemplateInstantiator::RebuildVarDeclRefExpr(ValueDecl *PD,
                                                       SourceLocation Loc) {
  DeclarationNameInfo NameInfo(PD->getDeclName(), Loc);
  return getSema().BuildDeclarationNameExpr(CXXScopeSpec(), NameInfo, PD);
}

ExprResult
TemplateInstantiator::TransformFunctionParmPackExpr(FunctionParmPackExpr *E) {
  if (getSema().ArgPackSubstIndex) {
    // We can expand this parameter pack now.
    ValueDecl *D = E->getExpansion(*getSema().ArgPackSubstIndex);
    ValueDecl *VD = cast_or_null<ValueDecl>(TransformDecl(E->getExprLoc(), D));
    if (!VD)
      return ExprError();
    return RebuildVarDeclRefExpr(VD, E->getExprLoc());
  }

  QualType T = TransformType(E->getType());
  if (T.isNull())
    return ExprError();

  // Transform each of the parameter expansions into the corresponding
  // parameters in the instantiation of the function decl.
  SmallVector<ValueDecl *, 8> Vars;
  Vars.reserve(E->getNumExpansions());
  for (FunctionParmPackExpr::iterator I = E->begin(), End = E->end();
       I != End; ++I) {
    ValueDecl *D = cast_or_null<ValueDecl>(TransformDecl(E->getExprLoc(), *I));
    if (!D)
      return ExprError();
    Vars.push_back(D);
  }

  auto *PackExpr =
      FunctionParmPackExpr::Create(getSema().Context, T, E->getParameterPack(),
                                   E->getParameterPackLocation(), Vars);
  getSema().MarkFunctionParmPackReferenced(PackExpr);
  return PackExpr;
}

ExprResult
TemplateInstantiator::TransformFunctionParmPackRefExpr(Expr *E,
                                                       ValueDecl *PD) {
  typedef LocalInstantiationScope::DeclArgumentPack DeclArgumentPack;
  llvm::PointerUnion<Decl *, DeclArgumentPack *> *Found
    = getSema().CurrentInstantiationScope->findInstantiationOf(PD);
  assert(Found && "no instantiation for parameter pack");

  Decl *TransformedDecl;
  if (DeclArgumentPack *Pack = dyn_cast<DeclArgumentPack *>(*Found)) {
    // If this is a reference to a function parameter pack which we can
    // substitute but can't yet expand, build a FunctionParmPackExpr for it.
    if (!getSema().ArgPackSubstIndex) {
      QualType T = TransformType(E->getType());
      if (T.isNull())
        return ExprError();
      auto *PackExpr = FunctionParmPackExpr::Create(getSema().Context, T, PD,
                                                    E->getExprLoc(), *Pack);
      getSema().MarkFunctionParmPackReferenced(PackExpr);
      return PackExpr;
    }

    TransformedDecl = (*Pack)[*getSema().ArgPackSubstIndex];
  } else {
    TransformedDecl = cast<Decl *>(*Found);
  }

  // We have either an unexpanded pack or a specific expansion.
  return RebuildVarDeclRefExpr(cast<ValueDecl>(TransformedDecl),
                               E->getExprLoc());
}

/// Whether \p Current is in a generic lambda that is in \p Outer, the function
/// that declares a name that the lambda uses.
static bool isInGenericLambdaWithin(const DeclContext *Current,
                                    const DeclContext *Outer) {
  for (; Current && !Current->isFileContext() && !Current->Equals(Outer);
       Current = Current->getParent())
    if (isLambdaCallOperator(Current) &&
        cast<CXXRecordDecl>(Current->getParent())->isGenericLambda())
      return true;
  return false;
}

ExprResult
TemplateInstantiator::TransformDeclRefExpr(DeclRefExpr *E) {
  NamedDecl *D = E->getDecl();

  // Handle references to non-type template parameters and non-type template
  // parameter packs.
  if (NonTypeTemplateParmDecl *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D)) {
    if (NTTP->getDepth() < TemplateArgs.getNumLevels())
      return TransformTemplateParmRefExpr(E, NTTP);

    // We have a non-type template parameter that isn't fully substituted;
    // FindInstantiatedDecl will find it in the local instantiation scope.
  }

  // Handle references to function parameter packs.
  if (VarDecl *PD = dyn_cast<VarDecl>(D))
    if (PD->isParameterPack() && !isPackOfTemplateBeingDefined(PD))
      return TransformFunctionParmPackRefExpr(E, PD);

  // A reference to a structured binding pack that cannot be expanded yet is
  // one to the elements of the pack, as it is for a function parameter pack,
  // in a generic lambda that names the pack and has a pack of its own: the fold
  // expression that has both is expanded when the lambda is called. The lambda
  // captures the elements, and the call operator that is specialized names
  // them.
  if (auto *BD = dyn_cast<BindingDecl>(D); BD && BD->isParameterPack() &&
                                           !getSema().ArgPackSubstIndex &&
                                           getSema().CurrentInstantiationScope)
    if (auto *Found =
            getSema().CurrentInstantiationScope->getInstantiationOfIfExists(BD))
      if (auto *Instantiated =
              dyn_cast_or_null<BindingDecl>(Found->dyn_cast<Decl *>());
          Instantiated &&
          isa_and_nonnull<FunctionParmPackExpr>(Instantiated->getBinding()) &&
          isInGenericLambdaWithin(getSema().CurContext,
                                  Instantiated->getDeclContext())) {
        QualType T = TransformType(E->getType());
        if (T.isNull())
          return ExprError();
        SmallVector<ValueDecl *, 8> Elements;
        llvm::append_range(Elements, Instantiated->getBindingPackDecls());
        auto *PackExpr = FunctionParmPackExpr::Create(
            getSema().Context, T, BD, E->getExprLoc(), Elements);
        getSema().MarkFunctionParmPackReferenced(PackExpr);
        return PackExpr;
      }

  return inherited::TransformDeclRefExpr(E);
}

bool TemplateInstantiator::isPackOfTemplateBeingDefined(VarDecl *PD) {
  // A pack that no scope has an instantiation for, of a function that the
  // arguments being substituted are not the arguments of: the code that is
  // transformed where it is written (the copies of the body of an expansion
  // statement whose range does not depend on the template) names the pack of
  // the code that is being defined, and what names it stays as it is until that
  // code is instantiated. The pack is a parameter or an init-capture of a
  // template that is instantiated, or a pack that the pattern of an arm or of a
  // case condition declares, whose handler is made for its elements.
  if (getSema().CurrentInstantiationScope &&
      getSema().CurrentInstantiationScope->getInstantiationOfIfExists(PD))
    return false;
  const DeclContext *DC = PD->getDeclContext();
  unsigned Level = TemplateArgs.getNumRetainedOuterLevels();
  return !DC->isDependentContext() ||
         (Level && cast<Decl>(DC)->getTemplateDepth() <= Level);
}

ExprResult
TemplateInstantiator::TransformCXXReflectExpr(CXXReflectExpr *E) {
  Sema::ConstevalOnlyRecorder RecordConsteval(getSema());
  EnterExpressionEvaluationContext Context(
      getSema(), Sema::ExpressionEvaluationContext::ReflectionContext);

  if (E->hasDependentSubExpr()) {
    ExprResult Result = TransformExpr(E->getDependentSubExpr());
    if (Result.isInvalid())
      return ExprError();

    return RecordConsteval.RecordAndReturn(
            getSema().BuildCXXReflectExpr(E->getOperatorLoc(), Result.get()));
  }

  if (E->getReflection().isReflectedDecl() ||
      E->getReflection().isReflectedParameter()) {
    // A reflection of a ParmVarDecl surfaces as ReflectionKind::Parameter
    // rather than ReflectionKind::Declaration (see Sema::BuildCXXReflectExpr),
    // but it still needs the same non-type-template-parameter-pack and
    // function-parameter-pack handling below, since ParmVarDecl is a VarDecl.
    Decl *D = E->getReflection().isReflectedDecl()
                  ? E->getReflection().getReflectedDecl()
                  : E->getReflection().getReflectedParameter();

    // Handle references to non-type template parameters and non-type template
    // parameter packs.
    if (NonTypeTemplateParmDecl *NTTP = dyn_cast<NonTypeTemplateParmDecl>(D);
        NTTP && NTTP->getDepth() < TemplateArgs.getNumLevels()) {
      ExprResult Result = TransformTemplateParmRefExpr(E, NTTP);
      if (Result.isInvalid())
        return ExprError();

      return RecordConsteval.RecordAndReturn(
              getSema().BuildCXXReflectExpr(E->getOperatorLoc(), Result.get()));
    }

    // Handle references to function parameter packs.
    if (VarDecl *PD = dyn_cast<VarDecl>(D); PD && PD->isParameterPack()) {
      ExprResult Result = TransformFunctionParmPackRefExpr(E, PD);
      if (Result.isInvalid())
        return ExprError();

      return RecordConsteval.RecordAndReturn(
              getSema().BuildCXXReflectExpr(E->getOperatorLoc(), Result.get()));
    }
  }

  return RecordConsteval.RecordAndReturn(inherited::TransformCXXReflectExpr(E));
}

ExprResult
TemplateInstantiator::TransformCXXTokenSequenceExpr(CXXTokenSequenceExpr *E) {
  Sema::ConstevalOnlyRecorder RecordConsteval(getSema());
  EnterExpressionEvaluationContext Context(
      getSema(), Sema::ExpressionEvaluationContext::ReflectionContext);

  TokenSequenceData TSD = E->getTokenSequence();
  ArrayRef<TokenSequenceParamBinding> Bindings = E->getParamBindings();

  // Interpolated expressions always need transforming: they may reference
  // local declarations of the template, which have been instantiated to new
  // declarations.
  bool HasInterpolations = llvm::any_of(
      TSD, [](const Token &Tok) { return Tok.is(tok::annot_token_seq_expr); });
  if (Bindings.empty() && !HasInterpolations)
    return RecordConsteval.RecordAndReturn(
        inherited::TransformCXXTokenSequenceExpr(E));

  ASTContext &Ctx = getSema().Context;
  SmallVector<Token, 16> NewTokens(TSD.begin(), TSD.end());
  for (Token &Tok : NewTokens) {
    if (!Tok.is(tok::annot_token_seq_expr))
      continue;
    Expr *SubExpr = static_cast<Expr *>(Tok.getAnnotationValue());
    if (!SubExpr)
      continue;
    ExprResult Transformed = TransformExpr(SubExpr);
    if (Transformed.isInvalid())
      return ExprError();

    // TransformExpr may strip implicit conversions inserted by the
    // original ActOnTokenSequenceInterpolation (e.g., when the
    // operand had a user-defined conversion to token_sequence/info).
    // Re-apply the same conversion logic so the substituted operand
    // carries the conversion in the new instantiation.
    Transformed = getSema().ActOnTokenSequenceInterpolation(Transformed.get());
    if (Transformed.isInvalid())
      return ExprError();

    // Force instantiation of any consteval function definitions in the
    // expression. These will be evaluated later during consteval
    // evaluation of the token sequence, but the definitions must be
    // available at that point.
    ConstevalFunctionInstantiator Instantiator(getSema(),
                                               Transformed.get()->getExprLoc());
    Instantiator.TraverseStmt(Transformed.get());

    Tok.setAnnotationValue(static_cast<void *>(Transformed.get()));
  }

  // Replace each identifier that named a template parameter where the
  // sequence was written by that parameter's argument. (Matching on
  // spelling instead would also replace member names that share it, and
  // miss parameters renamed by an out-of-line definition.)
  SmallVector<TokenSequenceParamBinding, 4> NewBindings;
  for (const TokenSequenceParamBinding &B : Bindings) {
    Token &Tok = NewTokens[B.TokenIndex];
    SourceLocation Loc = Tok.getLocation();
    auto [Depth, Index] = getDepthAndIndex(B.Param);
    if (Depth >= TemplateArgs.getNumLevels() ||
        !TemplateArgs.hasTemplateArgument(Depth, Index)) {
      // Not substituted here (a parameter of a template nested within the
      // one being instantiated). The instantiation may have re-created its
      // declaration, at a new depth.
      NamedDecl *Param = B.Param;
      if (LocalInstantiationScope *Scope = getSema().CurrentInstantiationScope)
        if (auto *Inst = Scope->getInstantiationOfIfExists(Param))
          if (auto *D =
                  dyn_cast_if_present<NamedDecl>(Inst->dyn_cast<Decl *>()))
            Param = D;
      NewBindings.push_back({B.TokenIndex, Param});
      continue;
    }

    // A token stands for one entity; a pack has no single replacement.
    if (B.Param->isParameterPack()) {
      getSema().Diag(Loc, diag::err_token_sequence_param_pack) << B.Param;
      return ExprError();
    }

    if (auto *TTP = dyn_cast<TemplateTypeParmDecl>(B.Param)) {
      QualType T = TransformType(QualType(TTP->getTypeForDecl(), 0));
      if (T.isNull())
        return ExprError();
      Tok.setKind(tok::annot_typename);
      Tok.setAnnotationEndLoc(Loc);
      Tok.setAnnotationValue(T.getAsOpaquePtr());
    } else if (auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(B.Param)) {
      ExprResult Ref = getSema().BuildDeclarationNameExpr(
          CXXScopeSpec(), DeclarationNameInfo(NTTP->getDeclName(), Loc), NTTP);
      if (!Ref.isInvalid())
        Ref = TransformExpr(Ref.get());
      if (Ref.isInvalid())
        return ExprError();
      Tok.setKind(tok::annot_token_seq_expr);
      Tok.setAnnotationEndLoc(Loc);
      Tok.setAnnotationValue(static_cast<void *>(Ref.get()));
    }
    // A template template parameter is left to lookup in the expansion.
  }

  TokenSequenceData NewTSD = CreateTokenSequenceData(Ctx, NewTokens);

  return RecordConsteval.RecordAndReturn(CXXTokenSequenceExpr::Create(
      Ctx, E->getOperatorLoc(), E->getOperandRange(), NewTSD, NewBindings,
      E->getType()));
}

ExprResult TemplateInstantiator::TransformCXXDefaultArgExpr(
    CXXDefaultArgExpr *E) {
  assert(!cast<FunctionDecl>(E->getParam()->getDeclContext())->
             getDescribedFunctionTemplate() &&
         "Default arg expressions are never formed in dependent cases.");
  return SemaRef.BuildCXXDefaultArgExpr(
      E->getUsedLocation(), cast<FunctionDecl>(E->getParam()->getDeclContext()),
      E->getParam());
}

template<typename Fn>
QualType TemplateInstantiator::TransformFunctionProtoType(TypeLocBuilder &TLB,
                                 FunctionProtoTypeLoc TL,
                                 CXXRecordDecl *ThisContext,
                                 Qualifiers ThisTypeQuals,
                                 bool ThisIsStaticDeclaration,
                                 Fn TransformExceptionSpec) {
  // If this is a lambda or block, the transformation MUST be done in the
  // CurrentInstantiationScope since it introduces a mapping of
  // the original to the newly created transformed parameters.
  //
  // In that case, TemplateInstantiator::TransformLambdaExpr will
  // have already pushed a scope for this prototype, so don't create
  // a second one.
  //
  // Any other function type in the lambda needs one of its own: it can be
  // transformed twice, as the modified and as the equivalent type of an
  // attributed type.
  LocalInstantiationScope *Current = getSema().CurrentInstantiationScope;
  std::optional<LocalInstantiationScope> Scope;
  const ParmVarDecl *FirstParam = TL.getNumParams() ? TL.getParam(0) : nullptr;
  if (!Current || !Current->isLambdaOrBlock() ||
      (FirstParam && !isLambdaCallOperator(FirstParam->getDeclContext())))
    Scope.emplace(SemaRef, /*CombineWithOuterScope=*/true);

  return inherited::TransformFunctionProtoType(
      TLB, TL, ThisContext, ThisTypeQuals, ThisIsStaticDeclaration,
      TransformExceptionSpec);
}

ParmVarDecl *TemplateInstantiator::TransformFunctionTypeParam(
    ParmVarDecl *OldParm, int indexAdjustment, UnsignedOrNone NumExpansions,
    bool ExpectParameterPack) {
  auto NewParm = SemaRef.SubstParmVarDecl(
      OldParm, TemplateArgs, indexAdjustment, NumExpansions,
      ExpectParameterPack, EvaluateConstraints);
  if (NewParm && SemaRef.getLangOpts().OpenCL)
    SemaRef.deduceOpenCLAddressSpace(NewParm);
  return NewParm;
}

QualType TemplateInstantiator::BuildSubstTemplateTypeParmType(
    TypeLocBuilder &TLB, bool SuppressObjCLifetime, bool Final,
    Decl *AssociatedDecl, unsigned Index, UnsignedOrNone PackIndex,
    TemplateArgument Arg, SourceLocation NameLoc) {
  QualType Replacement = Arg.getAsType();

  // If the template parameter had ObjC lifetime qualifiers,
  // then any such qualifiers on the replacement type are ignored.
  if (SuppressObjCLifetime) {
    Qualifiers RQs;
    RQs = Replacement.getQualifiers();
    RQs.removeObjCLifetime();
    Replacement =
        SemaRef.Context.getQualifiedType(Replacement.getUnqualifiedType(), RQs);
  }

  // TODO: only do this uniquing once, at the start of instantiation.
  QualType Result = getSema().Context.getSubstTemplateTypeParmType(
      Replacement, AssociatedDecl, Index, PackIndex, Final);
  SubstTemplateTypeParmTypeLoc NewTL =
      TLB.push<SubstTemplateTypeParmTypeLoc>(Result);
  NewTL.setNameLoc(NameLoc);
  return Result;
}

QualType
TemplateInstantiator::TransformTemplateTypeParmType(TypeLocBuilder &TLB,
                                                    TemplateTypeParmTypeLoc TL,
                                                    bool SuppressObjCLifetime) {
  const TemplateTypeParmType *T = TL.getTypePtr();
  if (T->getDepth() < TemplateArgs.getNumLevels()) {
    // Replace the template type parameter with its corresponding
    // template argument.

    // If the corresponding template argument is NULL or doesn't exist, it's
    // because we are performing instantiation from explicitly-specified
    // template arguments in a function template class, but there were some
    // arguments left unspecified.
    if (!TemplateArgs.hasTemplateArgument(T->getDepth(), T->getIndex())) {
      IsIncomplete = true;
      if (BailOutOnIncomplete)
        return QualType();

      TemplateTypeParmTypeLoc NewTL
        = TLB.push<TemplateTypeParmTypeLoc>(TL.getType());
      NewTL.setNameLoc(TL.getNameLoc());
      return TL.getType();
    }

    TemplateArgument Arg = TemplateArgs(T->getDepth(), T->getIndex());

    if (TemplateArgs.isRewrite()) {
      // We're rewriting the template parameter as a reference to another
      // template parameter.
      Arg = getTemplateArgumentPackPatternForRewrite(Arg);
      assert(Arg.getKind() == TemplateArgument::Type &&
             "unexpected nontype template argument kind in template rewrite");
      QualType NewT = Arg.getAsType();
      TLB.pushTrivial(SemaRef.Context, NewT, TL.getNameLoc());
      return NewT;
    }

    auto [AssociatedDecl, Final] =
        TemplateArgs.getAssociatedDecl(T->getDepth());
    UnsignedOrNone PackIndex = std::nullopt;
    if (T->isParameterPack() ||
        // In concept parameter mapping for fold expressions, packs that aren't
        // expanded in place are treated as having non-pack dependency, so that
        // a PackExpansionType won't prevent expanding the packs outside the
        // TreeTransform. However, we still need to unpack the arguments during
        // any template argument substitution, so we check the associated
        // declaration instead.
        (T->getDecl() && T->getDecl()->isTemplateParameterPack())) {
      assert(Arg.getKind() == TemplateArgument::Pack &&
             "Missing argument pack");

      if (!getSema().ArgPackSubstIndex) {
        // We have the template argument pack, but we're not expanding the
        // enclosing pack expansion yet. Just save the template argument
        // pack for later substitution.
        QualType Result = getSema().Context.getSubstTemplateTypeParmPackType(
            AssociatedDecl, T->getIndex(), Final, Arg);
        SubstTemplateTypeParmPackTypeLoc NewTL
          = TLB.push<SubstTemplateTypeParmPackTypeLoc>(Result);
        NewTL.setNameLoc(TL.getNameLoc());
        return Result;
      }

      // PackIndex starts from last element.
      PackIndex = SemaRef.getPackIndex(Arg);
      Arg = SemaRef.getPackSubstitutedTemplateArgument(Arg);
    }

    assert(Arg.getKind() == TemplateArgument::Type &&
           "Template argument kind mismatch");

    return BuildSubstTemplateTypeParmType(TLB, SuppressObjCLifetime, Final,
                                          AssociatedDecl, T->getIndex(),
                                          PackIndex, Arg, TL.getNameLoc());
  }

  // The template type parameter comes from an inner template (e.g.,
  // the template parameter list of a member template inside the
  // template we are instantiating). Create a new template type
  // parameter with the template "level" reduced by one.
  TemplateTypeParmDecl *NewTTPDecl = nullptr;
  if (TemplateTypeParmDecl *OldTTPDecl = T->getDecl())
    NewTTPDecl = cast_or_null<TemplateTypeParmDecl>(
        TransformDecl(TL.getNameLoc(), OldTTPDecl));
  QualType Result = getSema().Context.getTemplateTypeParmType(
      T->getDepth() - (TemplateArgs.retainInnerDepths()
                           ? 0
                           : TemplateArgs.getNumSubstitutedLevels()),
      T->getIndex(), T->isParameterPack(), NewTTPDecl);
  TemplateTypeParmTypeLoc NewTL = TLB.push<TemplateTypeParmTypeLoc>(Result);
  NewTL.setNameLoc(TL.getNameLoc());
  return Result;
}

QualType TemplateInstantiator::TransformSubstTemplateTypeParmPackType(
    TypeLocBuilder &TLB, SubstTemplateTypeParmPackTypeLoc TL,
    bool SuppressObjCLifetime) {
  const SubstTemplateTypeParmPackType *T = TL.getTypePtr();

  Decl *NewReplaced = TransformDecl(TL.getNameLoc(), T->getAssociatedDecl());

  if (!getSema().ArgPackSubstIndex) {
    // We aren't expanding the parameter pack, so just return ourselves.
    QualType Result = TL.getType();
    if (NewReplaced != T->getAssociatedDecl())
      Result = getSema().Context.getSubstTemplateTypeParmPackType(
          NewReplaced, T->getIndex(), T->getFinal(), T->getArgumentPack());
    SubstTemplateTypeParmPackTypeLoc NewTL =
        TLB.push<SubstTemplateTypeParmPackTypeLoc>(Result);
    NewTL.setNameLoc(TL.getNameLoc());
    return Result;
  }

  TemplateArgument Pack = T->getArgumentPack();
  TemplateArgument Arg = SemaRef.getPackSubstitutedTemplateArgument(Pack);
  return BuildSubstTemplateTypeParmType(
      TLB, SuppressObjCLifetime, T->getFinal(), NewReplaced, T->getIndex(),
      SemaRef.getPackIndex(Pack), Arg, TL.getNameLoc());
}

QualType TemplateInstantiator::TransformSubstBuiltinTemplatePackType(
    TypeLocBuilder &TLB, SubstBuiltinTemplatePackTypeLoc TL) {
  if (!getSema().ArgPackSubstIndex)
    return TreeTransform::TransformSubstBuiltinTemplatePackType(TLB, TL);
  TemplateArgument Result = SemaRef.getPackSubstitutedTemplateArgument(
      TL.getTypePtr()->getArgumentPack());
  TLB.pushTrivial(SemaRef.getASTContext(), Result.getAsType(),
                  TL.getBeginLoc());
  return Result.getAsType();
}

static concepts::Requirement::SubstitutionDiagnostic *
createSubstDiag(Sema &S, TemplateDeductionInfo &Info,
                Sema::EntityPrinter Printer) {
  SmallString<128> Message;
  SourceLocation ErrorLoc;
  if (Info.hasSFINAEDiagnostic()) {
    PartialDiagnosticAt PDA(SourceLocation(),
                            PartialDiagnostic::NullDiagnostic{});
    Info.takeSFINAEDiagnostic(PDA);
    PDA.second.EmitToString(S.getDiagnostics(), Message);
    ErrorLoc = PDA.first;
  } else {
    ErrorLoc = Info.getLocation();
  }
  SmallString<128> Entity;
  llvm::raw_svector_ostream OS(Entity);
  Printer(OS);
  const ASTContext &C = S.Context;
  return new (C) concepts::Requirement::SubstitutionDiagnostic{
      C.backupStr(Entity), ErrorLoc, C.backupStr(Message)};
}

concepts::Requirement::SubstitutionDiagnostic *
Sema::createSubstDiagAt(SourceLocation Location, EntityPrinter Printer) {
  SmallString<128> Entity;
  llvm::raw_svector_ostream OS(Entity);
  Printer(OS);
  const ASTContext &C = Context;
  return new (C) concepts::Requirement::SubstitutionDiagnostic{
      /*SubstitutedEntity=*/C.backupStr(Entity),
      /*DiagLoc=*/Location, /*DiagMessage=*/StringRef()};
}

ExprResult TemplateInstantiator::TransformRequiresTypeParams(
    SourceLocation KWLoc, SourceLocation RBraceLoc, const RequiresExpr *RE,
    RequiresExprBodyDecl *Body, ArrayRef<ParmVarDecl *> Params,
    SmallVectorImpl<QualType> &PTypes,
    SmallVectorImpl<ParmVarDecl *> &TransParams,
    Sema::ExtParameterInfoBuilder &PInfos) {

  TemplateDeductionInfo Info(KWLoc);
  Sema::InstantiatingTemplate TypeInst(SemaRef, KWLoc, RE,
                                       SourceRange{KWLoc, RBraceLoc});
  Sema::SFINAETrap Trap(SemaRef, Info);

  unsigned ErrorIdx;
  if (getDerived().TransformFunctionTypeParams(
          KWLoc, Params, /*ParamTypes=*/nullptr, /*ParamInfos=*/nullptr, PTypes,
          &TransParams, PInfos, &ErrorIdx) ||
      Trap.hasErrorOccurred()) {
    SmallVector<concepts::Requirement *, 4> TransReqs;
    ParmVarDecl *FailedDecl = Params[ErrorIdx];
    // Add a 'failed' Requirement to contain the error that caused the failure
    // here.
    TransReqs.push_back(RebuildTypeRequirement(createSubstDiag(
        SemaRef, Info, [&](llvm::raw_ostream &OS) { OS << *FailedDecl; })));
    return getDerived().RebuildRequiresExpr(KWLoc, Body, RE->getLParenLoc(),
                                            TransParams, RE->getRParenLoc(),
                                            TransReqs, RBraceLoc);
  }

  return ExprResult{};
}

concepts::TypeRequirement *
TemplateInstantiator::TransformTypeRequirement(concepts::TypeRequirement *Req) {
  if (!Req->isDependent() && !AlwaysRebuild())
    return Req;
  if (Req->isSubstitutionFailure()) {
    if (AlwaysRebuild())
      return RebuildTypeRequirement(
              Req->getSubstitutionDiagnostic());
    return Req;
  }

  TemplateDeductionInfo Info(Req->getType()->getTypeLoc().getBeginLoc());
  Sema::SFINAETrap Trap(SemaRef, Info);
  Sema::InstantiatingTemplate TypeInst(
      SemaRef, Req->getType()->getTypeLoc().getBeginLoc(), Req,
      Req->getType()->getTypeLoc().getSourceRange());
  if (TypeInst.isInvalid())
    return nullptr;
  TypeSourceInfo *TransType = TransformType(Req->getType());
  if (!TransType || Trap.hasErrorOccurred())
    return RebuildTypeRequirement(createSubstDiag(SemaRef, Info,
        [&] (llvm::raw_ostream& OS) {
            Req->getType()->getType().print(OS, SemaRef.getPrintingPolicy());
        }));
  return RebuildTypeRequirement(TransType);
}

concepts::ExprRequirement *
TemplateInstantiator::TransformExprRequirement(concepts::ExprRequirement *Req) {
  if (!Req->isDependent() && !AlwaysRebuild())
    return Req;

  llvm::PointerUnion<Expr *, concepts::Requirement::SubstitutionDiagnostic *>
      TransExpr;
  if (Req->isExprSubstitutionFailure())
    TransExpr = Req->getExprSubstitutionDiagnostic();
  else {
    Expr *E = Req->getExpr();
    TemplateDeductionInfo Info(E->getBeginLoc());
    Sema::SFINAETrap Trap(SemaRef, Info);
    Sema::InstantiatingTemplate ExprInst(SemaRef, E->getBeginLoc(), Req,
                                         E->getSourceRange());
    if (ExprInst.isInvalid())
      return nullptr;
    ExprResult TransExprRes = TransformExpr(E);
    if (!TransExprRes.isInvalid() && !Trap.hasErrorOccurred() &&
        TransExprRes.get()->hasPlaceholderType())
      TransExprRes = SemaRef.CheckPlaceholderExpr(TransExprRes.get());
    if (TransExprRes.isInvalid() || Trap.hasErrorOccurred())
      TransExpr = createSubstDiag(SemaRef, Info, [&](llvm::raw_ostream &OS) {
        E->printPretty(OS, nullptr, SemaRef.getPrintingPolicy());
      });
    else
      TransExpr = TransExprRes.get();
  }

  // P3822R2: substitution into the constant-expression of the
  // noexcept-specifier follows that into the expression; a failure makes the
  // requirement unsatisfied like one in the expression.
  Expr *TransNoexceptCond = nullptr;
  if (Expr *Cond = Req->getNoexceptCondition();
      Cond && isa<Expr *>(TransExpr)) {
    TemplateDeductionInfo Info(Cond->getBeginLoc());
    Sema::SFINAETrap Trap(SemaRef, Info);
    Sema::InstantiatingTemplate CondInst(SemaRef, Cond->getBeginLoc(), Req,
                                         Cond->getSourceRange());
    if (CondInst.isInvalid())
      return nullptr;
    EnterExpressionEvaluationContext ConstantContext(
        SemaRef, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    ExprResult TransCond = TransformExpr(Cond);
    if (!TransCond.isInvalid() && !Trap.hasErrorOccurred()) {
      ExceptionSpecificationType EST;
      TransCond = SemaRef.ActOnNoexceptSpec(TransCond.get(), EST);
    }
    if (TransCond.isInvalid() || Trap.hasErrorOccurred())
      TransExpr = createSubstDiag(SemaRef, Info, [&](llvm::raw_ostream &OS) {
        Cond->printPretty(OS, nullptr, SemaRef.getPrintingPolicy());
      });
    else
      TransNoexceptCond = TransCond.get();
  }

  std::optional<concepts::ExprRequirement::ReturnTypeRequirement> TransRetReq;
  const auto &RetReq = Req->getReturnTypeRequirement();
  if (RetReq.isEmpty())
    TransRetReq.emplace();
  else if (RetReq.isSubstitutionFailure())
    TransRetReq.emplace(RetReq.getSubstitutionDiagnostic());
  else if (RetReq.isTypeConstraint()) {
    TemplateParameterList *OrigTPL =
        RetReq.getTypeConstraintTemplateParameterList();
    TemplateDeductionInfo Info(OrigTPL->getTemplateLoc());
    Sema::SFINAETrap Trap(SemaRef, Info);
    Sema::InstantiatingTemplate TPLInst(SemaRef, OrigTPL->getTemplateLoc(), Req,
                                        OrigTPL->getSourceRange());
    if (TPLInst.isInvalid())
      return nullptr;
    TemplateParameterList *TPL = TransformTemplateParameterList(OrigTPL);
    if (!TPL || Trap.hasErrorOccurred())
      TransRetReq.emplace(createSubstDiag(SemaRef, Info,
          [&] (llvm::raw_ostream& OS) {
              RetReq.getTypeConstraint()->getImmediatelyDeclaredConstraint()
                  ->printPretty(OS, nullptr, SemaRef.getPrintingPolicy());
          }));
    else {
      TPLInst.Clear();
      TransRetReq.emplace(TPL);
    }
  }
  assert(TransRetReq && "All code paths leading here must set TransRetReq");
  if (Expr *E = TransExpr.dyn_cast<Expr *>())
    return RebuildExprRequirement(E, Req->isSimple(), Req->getNoexceptLoc(),
                                  TransNoexceptCond, std::move(*TransRetReq));
  return RebuildExprRequirement(
      cast<concepts::Requirement::SubstitutionDiagnostic *>(TransExpr),
      Req->isSimple(), Req->getNoexceptLoc(), Req->getNoexceptCondition(),
      std::move(*TransRetReq));
}

concepts::NestedRequirement *
TemplateInstantiator::TransformNestedRequirement(
    concepts::NestedRequirement *Req) {

  ASTContext &C = SemaRef.Context;

  Expr *Constraint = Req->getConstraintExpr();
  ConstraintSatisfaction Satisfaction;

  auto NestedReqWithDiag = [&C, this](Expr *E,
                                      ConstraintSatisfaction Satisfaction) {
    Satisfaction.IsSatisfied = false;
    SmallString<128> Entity;
    llvm::raw_svector_ostream OS(Entity);
    E->printPretty(OS, nullptr, SemaRef.getPrintingPolicy());
    return new (C) concepts::NestedRequirement(
        SemaRef.Context, C.backupStr(Entity), std::move(Satisfaction));
  };

  if (Req->hasInvalidConstraint()) {
    if (AlwaysRebuild())
      return RebuildNestedRequirement(Req->getInvalidConstraintEntity(),
                                      Req->getConstraintSatisfaction());
    return Req;
  }

  if (!getEvaluateConstraints()) {
    ExprResult TransConstraint = TransformExpr(Req->getConstraintExpr());
    if (TransConstraint.isInvalid() || !TransConstraint.get())
      return nullptr;
    if (TransConstraint.get()->isInstantiationDependent())
      return new (SemaRef.Context)
          concepts::NestedRequirement(TransConstraint.get());
    ConstraintSatisfaction Satisfaction;
    return new (SemaRef.Context) concepts::NestedRequirement(
        SemaRef.Context, TransConstraint.get(), Satisfaction);
  }

  bool Success;
  Expr *NewConstraint;
  {
    EnterExpressionEvaluationContext ContextRAII(
        SemaRef, Sema::ExpressionEvaluationContext::ConstantEvaluated);
    Sema::InstantiatingTemplate ConstrInst(
        SemaRef, Constraint->getBeginLoc(), Req,
        Sema::InstantiatingTemplate::ConstraintsCheck(),
        Constraint->getSourceRange());

    if (ConstrInst.isInvalid())
      return nullptr;

    Success = !SemaRef.CheckConstraintSatisfaction(
        Req, AssociatedConstraint(Constraint), TemplateArgs,
        Constraint->getSourceRange(), Satisfaction,
        /*TopLevelConceptId=*/nullptr, &NewConstraint);
  }

  if (!Success || Satisfaction.HasSubstitutionFailure())
    return NestedReqWithDiag(Constraint, Satisfaction);

  // FIXME: const correctness
  // MLTAL might be dependent.
  if (!NewConstraint) {
    if (!Satisfaction.IsSatisfied)
      return NestedReqWithDiag(Constraint, Satisfaction);

    NewConstraint = Constraint;
  }
  return new (C) concepts::NestedRequirement(C, NewConstraint, Satisfaction);
}

/// Whether substituting into \p T has something to do. A type that is local to
/// a function has something: in a copy of the handler of a case condition the
/// closure type of a lambda-expression (`decltype(l)`, a class template
/// specialization that has it as an argument) is the type of the copy.
static bool needsSubstitution(Sema &S, QualType T) {
  return T->isInstantiationDependentType() || T->isVariablyModifiedType() ||
         (S.isCopyingCaseCode() && typeNamesLocalType(T));
}

TypeSourceInfo *Sema::SubstType(TypeSourceInfo *T,
                                const MultiLevelTemplateArgumentList &Args,
                                SourceLocation Loc,
                                DeclarationName Entity,
                                bool AllowDeducedTST) {
  assert(!CodeSynthesisContexts.empty() &&
         "Cannot perform an instantiation without some context on the "
         "instantiation stack");

  if (!needsSubstitution(*this, T->getType()))
    return T;

  TemplateInstantiator Instantiator(*this, Args, Loc, Entity);
  return AllowDeducedTST ? Instantiator.TransformTypeWithDeducedTST(T)
                         : Instantiator.TransformType(T);
}

TypeSourceInfo *Sema::SubstType(TypeLoc TL,
                                const MultiLevelTemplateArgumentList &Args,
                                SourceLocation Loc,
                                DeclarationName Entity) {
  assert(!CodeSynthesisContexts.empty() &&
         "Cannot perform an instantiation without some context on the "
         "instantiation stack");

  if (TL.getType().isNull())
    return nullptr;

  if (!needsSubstitution(*this, TL.getType())) {
    // FIXME: Make a copy of the TypeLoc data here, so that we can
    // return a new TypeSourceInfo. Inefficient!
    TypeLocBuilder TLB;
    TLB.pushFullCopy(TL);
    return TLB.getTypeSourceInfo(Context, TL.getType());
  }

  TemplateInstantiator Instantiator(*this, Args, Loc, Entity);
  TypeLocBuilder TLB;
  TLB.reserve(TL.getFullDataSize());
  QualType Result = Instantiator.TransformType(TLB, TL);
  if (Result.isNull())
    return nullptr;

  return TLB.getTypeSourceInfo(Context, Result);
}

/// Deprecated form of the above.
QualType Sema::SubstType(QualType T,
                         const MultiLevelTemplateArgumentList &TemplateArgs,
                         SourceLocation Loc, DeclarationName Entity,
                         bool *IsIncompleteSubstitution) {
  assert(!CodeSynthesisContexts.empty() &&
         "Cannot perform an instantiation without some context on the "
         "instantiation stack");

  // If T is not a dependent type or a variably-modified type, there
  // is nothing to do.
  if (!needsSubstitution(*this, T))
    return T;

  TemplateInstantiator Instantiator(
      *this, TemplateArgs, Loc, Entity,
      /*BailOutOnIncomplete=*/IsIncompleteSubstitution != nullptr);
  QualType QT = Instantiator.TransformType(T);
  if (IsIncompleteSubstitution && Instantiator.getIsIncomplete())
    *IsIncompleteSubstitution = true;
  return QT;
}

static bool NeedsInstantiationAsFunctionType(TypeSourceInfo *T) {
  if (T->getType()->isInstantiationDependentType() ||
      T->getType()->isVariablyModifiedType())
    return true;

  TypeLoc TL = T->getTypeLoc().IgnoreParens();
  if (!TL.getAs<FunctionProtoTypeLoc>())
    return false;

  FunctionProtoTypeLoc FP = TL.castAs<FunctionProtoTypeLoc>();
  for (ParmVarDecl *P : FP.getParams()) {
    // This must be synthesized from a typedef.
    if (!P) continue;

    // If there are any parameters, a new TypeSourceInfo that refers to the
    // instantiated parameters must be built.
    return true;
  }

  return false;
}

TypeSourceInfo *Sema::SubstFunctionDeclType(TypeSourceInfo *T,
                                const MultiLevelTemplateArgumentList &Args,
                                SourceLocation Loc,
                                DeclarationName Entity,
                                CXXRecordDecl *ThisContext,
                                Qualifiers ThisTypeQuals,
                                bool EvaluateConstraints,
                                bool ThisIsStaticDeclaration) {
  assert(!CodeSynthesisContexts.empty() &&
         "Cannot perform an instantiation without some context on the "
         "instantiation stack");

  if (!NeedsInstantiationAsFunctionType(T))
    return T;

  TemplateInstantiator Instantiator(*this, Args, Loc, Entity);
  Instantiator.setEvaluateConstraints(EvaluateConstraints);

  TypeLocBuilder TLB;

  TypeLoc TL = T->getTypeLoc();
  TLB.reserve(TL.getFullDataSize());

  QualType Result;

  if (FunctionProtoTypeLoc Proto =
          TL.IgnoreParens().getAs<FunctionProtoTypeLoc>()) {
    // Instantiate the type, other than its exception specification. The
    // exception specification is instantiated in InitFunctionInstantiation
    // once we've built the FunctionDecl.
    // FIXME: Set the exception specification to EST_Uninstantiated here,
    // instead of rebuilding the function type again later.
    Result = Instantiator.TransformFunctionProtoType(
        TLB, Proto, ThisContext, ThisTypeQuals, ThisIsStaticDeclaration,
        [](FunctionProtoType::ExceptionSpecInfo &ESI,
           bool &Changed) { return false; });
  } else {
    Result = Instantiator.TransformType(TLB, TL);
  }
  // When there are errors resolving types, clang may use IntTy as a fallback,
  // breaking our assumption that function declarations have function types.
  if (Result.isNull() || !Result->isFunctionType())
    return nullptr;

  return TLB.getTypeSourceInfo(Context, Result);
}

bool Sema::SubstExceptionSpec(SourceLocation Loc,
                              FunctionProtoType::ExceptionSpecInfo &ESI,
                              SmallVectorImpl<QualType> &ExceptionStorage,
                              const MultiLevelTemplateArgumentList &Args) {
  bool Changed = false;
  TemplateInstantiator Instantiator(*this, Args, Loc, DeclarationName());
  return Instantiator.TransformExceptionSpec(Loc, ESI, ExceptionStorage,
                                             Changed);
}

void Sema::SubstExceptionSpec(FunctionDecl *New, const FunctionProtoType *Proto,
                              const MultiLevelTemplateArgumentList &Args) {
  FunctionProtoType::ExceptionSpecInfo ESI =
      Proto->getExtProtoInfo().ExceptionSpec;

  SmallVector<QualType, 4> ExceptionStorage;
  if (SubstExceptionSpec(New->getTypeSourceInfo()->getTypeLoc().getEndLoc(),
                         ESI, ExceptionStorage, Args))
    // On error, recover by dropping the exception specification.
    ESI.Type = EST_None;

  UpdateExceptionSpec(New, ESI);
}

namespace {

  struct GetContainedInventedTypeParmVisitor :
    public TypeVisitor<GetContainedInventedTypeParmVisitor,
                       TemplateTypeParmDecl *> {
    using TypeVisitor<GetContainedInventedTypeParmVisitor,
                      TemplateTypeParmDecl *>::Visit;

    TemplateTypeParmDecl *Visit(QualType T) {
      if (T.isNull())
        return nullptr;
      return Visit(T.getTypePtr());
    }
    // The deduced type itself.
    TemplateTypeParmDecl *VisitTemplateTypeParmType(
        const TemplateTypeParmType *T) {
      if (!T->getDecl() || !T->getDecl()->isImplicit())
        return nullptr;
      return T->getDecl();
    }

    // Only these types can contain 'auto' types, and subsequently be replaced
    // by references to invented parameters.

    TemplateTypeParmDecl *VisitPointerType(const PointerType *T) {
      return Visit(T->getPointeeType());
    }

    TemplateTypeParmDecl *VisitBlockPointerType(const BlockPointerType *T) {
      return Visit(T->getPointeeType());
    }

    TemplateTypeParmDecl *VisitReferenceType(const ReferenceType *T) {
      return Visit(T->getPointeeTypeAsWritten());
    }

    TemplateTypeParmDecl *VisitMemberPointerType(const MemberPointerType *T) {
      return Visit(T->getPointeeType());
    }

    TemplateTypeParmDecl *VisitArrayType(const ArrayType *T) {
      return Visit(T->getElementType());
    }

    TemplateTypeParmDecl *VisitDependentSizedExtVectorType(
      const DependentSizedExtVectorType *T) {
      return Visit(T->getElementType());
    }

    TemplateTypeParmDecl *VisitVectorType(const VectorType *T) {
      return Visit(T->getElementType());
    }

    TemplateTypeParmDecl *VisitFunctionProtoType(const FunctionProtoType *T) {
      return VisitFunctionType(T);
    }

    TemplateTypeParmDecl *VisitFunctionType(const FunctionType *T) {
      return Visit(T->getReturnType());
    }

    TemplateTypeParmDecl *VisitParenType(const ParenType *T) {
      return Visit(T->getInnerType());
    }

    TemplateTypeParmDecl *VisitAttributedType(const AttributedType *T) {
      return Visit(T->getModifiedType());
    }

    TemplateTypeParmDecl *VisitMacroQualifiedType(const MacroQualifiedType *T) {
      return Visit(T->getUnderlyingType());
    }

    TemplateTypeParmDecl *VisitAdjustedType(const AdjustedType *T) {
      return Visit(T->getOriginalType());
    }

    TemplateTypeParmDecl *VisitPackExpansionType(const PackExpansionType *T) {
      return Visit(T->getPattern());
    }
  };

} // namespace

bool Sema::SubstTypeConstraint(
    TemplateTypeParmDecl *Inst, const TypeConstraint *TC,
    const MultiLevelTemplateArgumentList &TemplateArgs,
    bool EvaluateConstraints) {
  const ASTTemplateArgumentListInfo *TemplArgInfo =
      TC->getTemplateArgsAsWritten();

  if (!EvaluateConstraints && !inParameterMappingSubstitution()) {
    UnsignedOrNone Index = TC->getArgPackSubstIndex();
    bool ContainsUnexpandedPack =
        TemplArgInfo &&
        llvm::any_of(
            TemplArgInfo->arguments(), [](const TemplateArgumentLoc &TA) {
              return TA.getArgument().containsUnexpandedParameterPack();
            });
    if (!Index && ContainsUnexpandedPack)
      Index = SemaRef.ArgPackSubstIndex;
    Inst->setTypeConstraint(TC->getConceptReference(),
                            TC->getImmediatelyDeclaredConstraint(), Index);
    return false;
  }

  TemplateArgumentListInfo InstArgs;

  if (TemplArgInfo) {
    InstArgs.setLAngleLoc(TemplArgInfo->LAngleLoc);
    InstArgs.setRAngleLoc(TemplArgInfo->RAngleLoc);
    if (SubstTemplateArguments(TemplArgInfo->arguments(), TemplateArgs,
                               InstArgs))
      return true;
  }
  TemplateName ConceptName = TC->getNamedConcept();
  NamedDecl *FoundDecl = TC->getConceptReference()->getFoundDecl();
  if (ConceptName.getAsPackIndexingTemplate()) {
    // P3670R4: select the concept from the pack now that it is known.
    NestedNameSpecifierLoc QualifierLoc = TC->getNestedNameSpecifierLoc();
    ConceptName = SubstTemplateName(
        /*TemplateKWLoc=*/SourceLocation(), QualifierLoc, ConceptName,
        TC->getConceptNameInfo().getLoc(), TemplateArgs);
    if (ConceptName.isNull())
      return true;
    FoundDecl = ConceptName.getAsTemplateDecl();
  }
  return AttachTypeConstraint(
      TC->getNestedNameSpecifierLoc(), TC->getConceptNameInfo(), ConceptName,
      FoundDecl, &InstArgs, Inst,
      Inst->isParameterPack()
          ? cast<CXXFoldExpr>(TC->getImmediatelyDeclaredConstraint())
                ->getEllipsisLoc()
          : SourceLocation());
}

ParmVarDecl *
Sema::SubstParmVarDecl(ParmVarDecl *OldParm,
                       const MultiLevelTemplateArgumentList &TemplateArgs,
                       int indexAdjustment, UnsignedOrNone NumExpansions,
                       bool ExpectParameterPack, bool EvaluateConstraint) {
  TypeSourceInfo *OldTSI = OldParm->getTypeSourceInfo();
  TypeSourceInfo *NewTSI = nullptr;

  TypeLoc OldTL = OldTSI->getTypeLoc();
  if (PackExpansionTypeLoc ExpansionTL = OldTL.getAs<PackExpansionTypeLoc>()) {

    // We have a function parameter pack. Substitute into the pattern of the
    // expansion.
    NewTSI = SubstType(ExpansionTL.getPatternLoc(), TemplateArgs,
                       OldParm->getLocation(), OldParm->getDeclName());
    if (!NewTSI)
      return nullptr;

    if (NewTSI->getType()->containsUnexpandedParameterPack()) {
      // We still have unexpanded parameter packs, which means that
      // our function parameter is still a function parameter pack.
      // Therefore, make its type a pack expansion type.
      NewTSI = CheckPackExpansion(NewTSI, ExpansionTL.getEllipsisLoc(),
                                  NumExpansions);
    } else if (ExpectParameterPack) {
      // We expected to get a parameter pack but didn't (because the type
      // itself is not a pack expansion type), so complain. This can occur when
      // the substitution goes through an alias template that "loses" the
      // pack expansion.
      Diag(OldParm->getLocation(),
           diag::err_function_parameter_pack_without_parameter_packs)
          << NewTSI->getType();
      return nullptr;
    }
  } else {
    NewTSI = SubstType(OldTSI, TemplateArgs, OldParm->getLocation(),
                       OldParm->getDeclName());
  }

  if (!NewTSI)
    return nullptr;

  if (NewTSI->getType()->isVoidType()) {
    Diag(OldParm->getLocation(), diag::err_param_with_void_type);
    return nullptr;
  }

  // In abbreviated templates, TemplateTypeParmDecls with possible
  // TypeConstraints are created when the parameter list is originally parsed.
  // The TypeConstraints can therefore reference other functions parameters in
  // the abbreviated function template, which is why we must instantiate them
  // here, when the instantiated versions of those referenced parameters are in
  // scope.
  if (TemplateTypeParmDecl *TTP =
          GetContainedInventedTypeParmVisitor().Visit(OldTSI->getType())) {
    if (const TypeConstraint *TC = TTP->getTypeConstraint()) {
      auto *Inst = cast_or_null<TemplateTypeParmDecl>(
          FindInstantiatedDecl(TTP->getLocation(), TTP, TemplateArgs));
      // We will first get here when instantiating the abbreviated function
      // template's described function, but we might also get here later.
      // Make sure we do not instantiate the TypeConstraint more than once.
      if (Inst && !Inst->getTypeConstraint()) {
        if (SubstTypeConstraint(Inst, TC, TemplateArgs, EvaluateConstraint))
          return nullptr;
      }
    }
  }

  ParmVarDecl *NewParm = CheckParameter(
      Context.getTranslationUnitDecl(), OldParm->getInnerLocStart(),
      OldParm->getLocation(), OldParm->getIdentifier(), NewTSI->getType(),
      NewTSI, OldParm->getStorageClass());
  if (!NewParm)
    return nullptr;

  // Mark the (new) default argument as uninstantiated (if any).
  if (OldParm->hasUninstantiatedDefaultArg()) {
    Expr *Arg = OldParm->getUninstantiatedDefaultArg();
    NewParm->setUninstantiatedDefaultArg(Arg);
  } else if (OldParm->hasUnparsedDefaultArg()) {
    NewParm->setUnparsedDefaultArg();
    UnparsedDefaultArgInstantiations[OldParm].push_back(NewParm);
  } else if (Expr *Arg = OldParm->getDefaultArg()) {
    // Default arguments cannot be substituted until the declaration context
    // for the associated function or lambda capture class is available.
    // This is necessary for cases like the following where construction of
    // the lambda capture class for the outer lambda is dependent on the
    // parameter types but where the default argument is dependent on the
    // outer lambda's declaration context.
    //   template <typename T>
    //   auto f() {
    //     return [](T = []{ return T{}; }()) { return 0; };
    //   }
    NewParm->setUninstantiatedDefaultArg(Arg);
  }

  NewParm->setExplicitObjectParameterLoc(
      OldParm->getExplicitObjectParamThisLoc());
  NewParm->setHasInheritedDefaultArg(OldParm->hasInheritedDefaultArg());
  // A macro's raw pack that is still a pack (its own template not yet
  // instantiated); the elements of an expanded one are raw by their type.
  if (OldParm->isMacroRawPack() && NewParm->isParameterPack())
    NewParm->setMacroRawPack();

  if (OldParm->isParameterPack() && !NewParm->isParameterPack()) {
    // Add the new parameter to the instantiated parameter pack.
    CurrentInstantiationScope->InstantiatedLocalPackArg(OldParm, NewParm);
  } else {
    // Introduce an Old -> New mapping
    CurrentInstantiationScope->InstantiatedLocal(OldParm, NewParm);
  }

  // FIXME: OldParm may come from a FunctionProtoType, in which case CurContext
  // can be anything, is this right ?
  NewParm->setDeclContext(CurContext);

  NewParm->setScopeInfo(OldParm->getFunctionScopeDepth(),
                        OldParm->getFunctionScopeIndex() + indexAdjustment);

  InstantiateAttrs(TemplateArgs, OldParm, NewParm);

  return NewParm;
}

bool Sema::SubstParmTypes(
    SourceLocation Loc, ArrayRef<ParmVarDecl *> Params,
    const FunctionProtoType::ExtParameterInfo *ExtParamInfos,
    const MultiLevelTemplateArgumentList &TemplateArgs,
    SmallVectorImpl<QualType> &ParamTypes,
    SmallVectorImpl<ParmVarDecl *> *OutParams,
    ExtParameterInfoBuilder &ParamInfos) {
  assert(!CodeSynthesisContexts.empty() &&
         "Cannot perform an instantiation without some context on the "
         "instantiation stack");

  TemplateInstantiator Instantiator(*this, TemplateArgs, Loc,
                                    DeclarationName());
  return Instantiator.TransformFunctionTypeParams(
      Loc, Params, nullptr, ExtParamInfos, ParamTypes, OutParams, ParamInfos);
}

/// A default argument or a default member initializer is instantiated for all
/// of its uses. If the first one (in the initializer of a constexpr variable,
/// an exception specification, a consteval constructor) is in an immediate
/// function context, that is not the one of the immediate invocations in it:
/// they are evaluated by each use, as those of an initializer that is not
/// instantiated.
static void
enterInitializerOfAnyUse(Sema::ExpressionEvaluationContextRecord &Context) {
  if (!Context.InImmediateFunctionContext)
    return;
  Context.InImmediateFunctionContext = false;
  Context.IsCurrentlyCheckingDefaultArgumentOrInitializer = true;
}

bool Sema::SubstDefaultArgument(
    SourceLocation Loc,
    ParmVarDecl *Param,
    const MultiLevelTemplateArgumentList &TemplateArgs,
    bool ForCallExpr) {
  FunctionDecl *FD = cast<FunctionDecl>(Param->getDeclContext());
  Expr *PatternExpr = Param->getUninstantiatedDefaultArg();

  // What is wrong with a default argument that could not be built was told
  // where it is written. (What it names is not to be looked for once more: a
  // name of a local variable of the enclosing function, for one, would be
  // captured by a lambda that is not being built.)
  if (isa<RecoveryExpr>(PatternExpr)) {
    ExprResult Error =
        CreateRecoveryExpr(PatternExpr->getBeginLoc(), PatternExpr->getEndLoc(),
                           {}, Param->getType().getNonReferenceType());
    if (!Error.isUsable())
      return true;
    Param->setDefaultArg(Error.get());
    return false;
  }

  RecursiveInstGuard AlreadyInstantiating(
      *this, Param, RecursiveInstGuard::Kind::DefaultArgument);
  if (AlreadyInstantiating) {
    Param->setInvalidDecl();
    return Diag(Param->getBeginLoc(), diag::err_recursive_default_argument)
           << FD << PatternExpr->getSourceRange();
  }

  EnterExpressionEvaluationContext EvalContext(
      *this, ExpressionEvaluationContext::PotentiallyEvaluated, Param);
  enterInitializerOfAnyUse(ExprEvalContexts.back());
  NonSFINAEContext _(*this);
  // The lambda in the handler of a case condition that is expanded is
  // substituted with no template arguments at all.
  InstantiatingTemplate Inst(*this, Loc, Param,
                             TemplateArgs.getNumLevels()
                                 ? TemplateArgs.getInnermost()
                                 : ArrayRef<TemplateArgument>());
  if (Inst.isInvalid())
    return true;

  ExprResult Result;
  // C++ [dcl.fct.default]p5:
  //   The names in the [default argument] expression are bound, and
  //   the semantic constraints are checked, at the point where the
  //   default argument expression appears.
  ContextRAII SavedContext(*this, FD);
  {
    std::optional<LocalInstantiationScope> LIS;

    if (ForCallExpr) {
      // When instantiating a default argument due to use in a call expression,
      // an instantiation scope that includes the parameters of the callee is
      // required to satisfy references from the default argument. For example:
      //   template<typename T> void f(T a, int = decltype(a)());
      //   void g() { f(0); }
      LIS.emplace(*this);
      FunctionDecl *PatternFD = FD->getTemplateInstantiationPattern(
          /*ForDefinition*/ false);
      if (addInstantiatedParametersToScope(FD, PatternFD, *LIS, TemplateArgs))
        return true;
    }

    runWithSufficientStackSpace(Loc, [&] {
      Result = SubstInitializer(PatternExpr, TemplateArgs,
                                /*DirectInit*/ false);
    });
  }
  if (Result.isInvalid())
    return true;

  if (ForCallExpr) {
    // Check the expression as an initializer for the parameter.
    InitializedEntity Entity
      = InitializedEntity::InitializeParameter(Context, Param);
    InitializationKind Kind = InitializationKind::CreateCopy(
        Param->getLocation(),
        /*FIXME:EqualLoc*/ PatternExpr->getBeginLoc());
    Expr *ResultE = Result.getAs<Expr>();

    InitializationSequence InitSeq(*this, Entity, Kind, ResultE);
    Result = InitSeq.Perform(*this, Entity, Kind, ResultE);
    if (Result.isInvalid())
      return true;

    Result =
        ActOnFinishFullExpr(Result.getAs<Expr>(), Param->getOuterLocStart(),
                            /*DiscardedValue*/ false);
  } else {
    // FIXME: Obtain the source location for the '=' token.
    SourceLocation EqualLoc = PatternExpr->getBeginLoc();
    Result = ConvertParamDefaultArgument(Param, Result.getAs<Expr>(), EqualLoc);
  }
  if (Result.isInvalid())
      return true;

  // Remember the instantiated default argument.
  Param->setDefaultArg(Result.getAs<Expr>());

  return false;
}

// See TreeTransform::PreparePackForExpansion for the relevant comment.
// This function implements the same concept for base specifiers.
static bool
PreparePackForExpansion(Sema &S, const CXXBaseSpecifier &Base,
                        const MultiLevelTemplateArgumentList &TemplateArgs,
                        TypeSourceInfo *&Out, UnexpandedInfo &Info) {
  SourceRange BaseSourceRange = Base.getSourceRange();
  SourceLocation BaseEllipsisLoc = Base.getEllipsisLoc();
  Info.Ellipsis = Base.getEllipsisLoc();
  auto ComputeInfo = [&S, &Base, &TemplateArgs, BaseSourceRange,
                      BaseEllipsisLoc](TypeSourceInfo *BaseTypeInfo,
                                       bool IsLateExpansionAttempt,
                                       UnexpandedInfo &Info) {
    // This is a pack expansion. See whether we should expand it now, or
    // wait until later.
    SmallVector<UnexpandedParameterPack, 2> Unexpanded;
    S.collectUnexpandedParameterPacks(BaseTypeInfo->getTypeLoc(), Unexpanded);
    for (const auto *Annotation : Base.getAnnotations())
      S.collectUnexpandedParameterPacks(Annotation->getArg(), Unexpanded);
    if (IsLateExpansionAttempt) {
      // Request expansion only when there is an opportunity to expand a pack
      // that required a substituion first.
      bool SawPackTypes =
          llvm::any_of(Unexpanded, [](UnexpandedParameterPack P) {
            return P.first.dyn_cast<const SubstBuiltinTemplatePackType *>();
          });
      if (!SawPackTypes) {
        Info.Expand = false;
        return false;
      }
    }

    // Determine whether the set of unexpanded parameter packs can and should be
    // expanded.
    Info.Expand = false;
    Info.RetainExpansion = false;
    Info.NumExpansions = std::nullopt;
    return S.CheckParameterPacksForExpansion(
        BaseEllipsisLoc, BaseSourceRange, Unexpanded, TemplateArgs,
        /*FailOnPackProducingTemplates=*/false, Info.Expand,
        Info.RetainExpansion, Info.NumExpansions);
  };

  if (ComputeInfo(Base.getTypeSourceInfo(), false, Info))
    return true;

  if (Info.Expand) {
    Out = Base.getTypeSourceInfo();
    return false;
  }

  // The resulting base specifier will (still) be a pack expansion.
  {
    Sema::ArgPackSubstIndexRAII SubstIndex(S, std::nullopt);
    Out = S.SubstType(Base.getTypeSourceInfo(), TemplateArgs,
                      BaseSourceRange.getBegin(), DeclarationName());
  }
  if (!Out->getType()->containsUnexpandedParameterPack())
    return false;

  // Some packs will learn their length after substitution.
  // We may need to request their expansion.
  if (ComputeInfo(Out, /*IsLateExpansionAttempt=*/true, Info))
    return true;
  if (Info.Expand)
    Info.ExpandUnderForgetSubstitions = true;
  return false;
}

bool Sema::SubstBaseAnnotations(
    CXXBaseSpecifier &Base, const CXXBaseSpecifier &Pattern,
    const MultiLevelTemplateArgumentList &TemplateArgs) {
  EnterExpressionEvaluationContext Evaluated(
      *this, ExpressionEvaluationContext::ConstantEvaluated);
  SmallVector<const CXX26AnnotationAttr *, 4> Annotations;
  bool Invalid = false;
  for (const auto *Annotation : Pattern.getAnnotations()) {
    Expr *PatternArg = Annotation->getArg();
    SmallVector<Expr *, 4> Args;
    if (SubstExprs(ArrayRef<Expr *>(&PatternArg, 1), /*IsCall=*/false,
                   TemplateArgs, Args)) {
      Invalid = true;
      continue;
    }
    for (Expr *Arg : Args) {
      if (auto *A = BuildCXX26Annotation(
              Arg, *Annotation, Annotation->getEqLoc(), Base.isPackExpansion()))
        Annotations.push_back(A);
      else
        Invalid = true;
    }
  }
  Base.setAnnotations(Context, Annotations);
  return Invalid;
}

bool
Sema::SubstBaseSpecifiers(CXXRecordDecl *Instantiation,
                          CXXRecordDecl *Pattern,
                          const MultiLevelTemplateArgumentList &TemplateArgs) {
  bool Invalid = false;
  // Check protected access only after every substituted base has been
  // attached; a base later in the list can grant access to an earlier one.
  DelayedDiagnosticPool BaseDiagnostics(nullptr);
  ParsingDeclState BaseDiagnosticsState = PushParsingDeclaration(BaseDiagnostics);
  SmallVector<CXXBaseSpecifier*, 4> InstantiatedBases;
  for (const auto &Base : Pattern->bases()) {
    // (The base that is a local class may be the class that the copy of a
    // handler declares again, with the members that the copy gives it, and so
    // may a local type or a closure type that the base is a specialization
    // for.)
    bool NamesLocalTypeOfCopy =
        isCopyingCaseCode() && typeNamesLocalType(Base.getType());
    if (!Base.getType()->isDependentType() && !Base.isPackExpansion() &&
        !NamesLocalTypeOfCopy) {
      if (const CXXRecordDecl *RD = Base.getType()->getAsCXXRecordDecl()) {
        if (RD->isInvalidDecl())
          Instantiation->setInvalidDecl();
      }
      CXXBaseSpecifier *Specifier = new (Context) CXXBaseSpecifier(Base);
      Specifier->setDerived(Instantiation);
      Invalid |= SubstBaseAnnotations(*Specifier, Base, TemplateArgs);
      InstantiatedBases.push_back(Specifier);
      continue;
    }

    SourceLocation EllipsisLoc;
    TypeSourceInfo *BaseTypeLoc = nullptr;
    if (Base.isPackExpansion()) {
      UnexpandedInfo Info;
      if (PreparePackForExpansion(*this, Base, TemplateArgs, BaseTypeLoc,
                                  Info)) {
        Invalid = true;
        continue;
      }

      // If we should expand this pack expansion now, do so.
      MultiLevelTemplateArgumentList EmptyList;
      const MultiLevelTemplateArgumentList *ArgsForSubst = &TemplateArgs;
      if (Info.ExpandUnderForgetSubstitions)
        ArgsForSubst = &EmptyList;

      if (Info.Expand) {
        for (unsigned I = 0; I != *Info.NumExpansions; ++I) {
          Sema::ArgPackSubstIndexRAII SubstIndex(*this, I);

          TypeSourceInfo *Expanded =
              SubstType(BaseTypeLoc, *ArgsForSubst,
                        Base.getSourceRange().getBegin(), DeclarationName());
          if (!Expanded) {
            Invalid = true;
            continue;
          }

          if (CXXBaseSpecifier *InstantiatedBase = CheckBaseSpecifier(
                  Instantiation, Base.getSourceRange(), Base.isVirtual(),
                  Base.getAccessSpecifierAsWritten(), Expanded,
                  SourceLocation())) {
            Invalid |=
                SubstBaseAnnotations(*InstantiatedBase, Base, TemplateArgs);
            InstantiatedBases.push_back(InstantiatedBase);
          } else
            Invalid = true;
        }

        continue;
      }

      // The resulting base specifier will (still) be a pack expansion.
      EllipsisLoc = Base.getEllipsisLoc();
      Sema::ArgPackSubstIndexRAII SubstIndex(*this, std::nullopt);
      BaseTypeLoc =
          SubstType(BaseTypeLoc, *ArgsForSubst,
                    Base.getSourceRange().getBegin(), DeclarationName());
    } else {
      BaseTypeLoc = SubstType(Base.getTypeSourceInfo(),
                              TemplateArgs,
                              Base.getSourceRange().getBegin(),
                              DeclarationName());
    }

    if (!BaseTypeLoc) {
      Invalid = true;
      continue;
    }

    if (CXXBaseSpecifier *InstantiatedBase = CheckBaseSpecifier(
            Instantiation, Base.getSourceRange(), Base.isVirtual(),
            Base.getAccessSpecifierAsWritten(), BaseTypeLoc, EllipsisLoc,
            Base.getAnnotations())) {
      Invalid |= SubstBaseAnnotations(*InstantiatedBase, Base, TemplateArgs);
      InstantiatedBases.push_back(InstantiatedBase);
    } else
      Invalid = true;
  }

  if (!Invalid && AttachBaseSpecifiers(Instantiation, InstantiatedBases))
    Invalid = true;

  PopParsingDeclaration(BaseDiagnosticsState, Invalid ? nullptr : Instantiation,
                        Instantiation);

  return Invalid;
}

// Defined via #include from SemaTemplateInstantiateDecl.cpp
namespace clang {
  namespace sema {
    Attr *instantiateTemplateAttribute(const Attr *At, ASTContext &C, Sema &S,
                            const MultiLevelTemplateArgumentList &TemplateArgs);
    Attr *instantiateTemplateAttributeForDecl(
        const Attr *At, ASTContext &C, Sema &S,
        const MultiLevelTemplateArgumentList &TemplateArgs);
  }
}

bool Sema::InstantiateClass(SourceLocation PointOfInstantiation,
                            CXXRecordDecl *Instantiation,
                            CXXRecordDecl *Pattern,
                            const MultiLevelTemplateArgumentList &TemplateArgs,
                            TemplateSpecializationKind TSK, bool Complain) {
#ifndef NDEBUG
  RecursiveInstGuard AlreadyInstantiating(*this, Instantiation,
                                          RecursiveInstGuard::Kind::Template);
  assert(!AlreadyInstantiating && "should have been caught by caller");
#endif

  return InstantiateClassImpl(PointOfInstantiation, Instantiation, Pattern,
                              TemplateArgs, TSK, Complain);
}

bool Sema::InstantiateClassImpl(
    SourceLocation PointOfInstantiation, CXXRecordDecl *Instantiation,
    CXXRecordDecl *Pattern, const MultiLevelTemplateArgumentList &TemplateArgs,
    TemplateSpecializationKind TSK, bool Complain) {

  CXXRecordDecl *PatternDef
    = cast_or_null<CXXRecordDecl>(Pattern->getDefinition());
  if (DiagnoseUninstantiableTemplate(PointOfInstantiation, Instantiation,
                                Instantiation->getInstantiatedFromMemberClass(),
                                     Pattern, PatternDef, TSK, Complain))
    return true;

  llvm::TimeTraceScope TimeScope("InstantiateClass", [&]() {
    llvm::TimeTraceMetadata M;
    llvm::raw_string_ostream OS(M.Detail);
    Instantiation->getNameForDiagnostic(OS, getPrintingPolicy(),
                                        /*Qualified=*/true);
    if (llvm::isTimeTraceVerbose()) {
      auto Loc = SourceMgr.getExpansionLoc(Instantiation->getLocation());
      M.File = SourceMgr.getFilename(Loc);
      M.Line = SourceMgr.getExpansionLineNumber(Loc);
    }
    return M;
  });

  Pattern = PatternDef;

  // Record the point of instantiation.
  if (MemberSpecializationInfo *MSInfo
        = Instantiation->getMemberSpecializationInfo()) {
    MSInfo->setTemplateSpecializationKind(TSK);
    MSInfo->setPointOfInstantiation(PointOfInstantiation);
  } else if (ClassTemplateSpecializationDecl *Spec
        = dyn_cast<ClassTemplateSpecializationDecl>(Instantiation)) {
    Spec->setTemplateSpecializationKind(TSK);
    Spec->setPointOfInstantiation(PointOfInstantiation);
  }

  NonSFINAEContext _(*this);
  InstantiatingTemplate Inst(*this, PointOfInstantiation, Instantiation);
  if (Inst.isInvalid())
    return true;
  PrettyDeclStackTraceEntry CrashInfo(Context, Instantiation, SourceLocation(),
                                      "instantiating class definition");

  // Enter the scope of this instantiation. We don't use
  // PushDeclContext because we don't have a scope.
  ContextRAII SavedContext(*this, Instantiation);
  EnterExpressionEvaluationContext EvalContext(
      *this, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);

  // If this is an instantiation of a local class, merge this local
  // instantiation scope with the enclosing scope. Otherwise, every
  // instantiation of a class has its own local instantiation scope.
  bool MergeWithParentScope = !Instantiation->isDefinedOutsideFunctionOrMethod();
  LocalInstantiationScope Scope(*this, MergeWithParentScope);

  // Some class state isn't processed immediately but delayed till class
  // instantiation completes. We may not be ready to handle any delayed state
  // already on the stack as it might correspond to a different class, so save
  // it now and put it back later.
  SavePendingParsedClassStateRAII SavedPendingParsedClassState(*this);

  // Pull attributes from the pattern onto the instantiation.
  InstantiateAttrs(TemplateArgs, Pattern, Instantiation);

  // Start the definition of this instantiation.
  Instantiation->startDefinition();

  // The instantiation is visible here, even if it was first declared in an
  // unimported module.
  Instantiation->setVisibleDespiteOwningModule();

  // FIXME: This loses the as-written tag kind for an explicit instantiation.
  Instantiation->setTagKind(Pattern->getTagKind());

  // Do substitution on the base class specifiers.
  if (SubstBaseSpecifiers(Instantiation, Pattern, TemplateArgs))
    Instantiation->setInvalidDecl();

  TemplateDeclInstantiator Instantiator(*this, Instantiation, TemplateArgs);
  Instantiator.setEvaluateConstraints(false);
  SmallVector<Decl*, 4> Fields;
  // Delay instantiation of late parsed attributes.
  LateInstantiatedAttrVec LateAttrs;
  Instantiator.enableLateAttributeInstantiation(&LateAttrs);

  bool MightHaveConstexprVirtualFunctions = false;
  for (auto *Member : Pattern->decls()) {
    // Don't instantiate members not belonging in this semantic context.
    // e.g. for:
    // @code
    //    template <int i> class A {
    //      class B *g;
    //    };
    // @endcode
    // 'class B' has the template as lexical context but semantically it is
    // introduced in namespace scope.
    if (Member->getDeclContext() != Pattern)
      continue;

    // BlockDecls can appear in a default-member-initializer. They must be the
    // child of a BlockExpr, so we only know how to instantiate them from there.
    // Similarly, lambda closure types are recreated when instantiating the
    // corresponding LambdaExpr.
    if (isa<BlockDecl>(Member) ||
        (isa<CXXRecordDecl>(Member) && cast<CXXRecordDecl>(Member)->isLambda()))
      continue;

    if (Member->isInvalidDecl()) {
      Instantiation->setInvalidDecl();
      continue;
    }

    // The members that a local class declared for itself (the default
    // constructor, when the code that was parsed used it, or a constructor that
    // it inherits) have no declaration to substitute: the class that is made of
    // it declares what it needs. (A member that an implicit declaration of a
    // template has is one with a declaration, which is substituted.)
    if (const auto *Method = dyn_cast<CXXMethodDecl>(Member);
        Method && Pattern->isLocalClass() && Method->isImplicit()) {
      const auto *Ctor = dyn_cast<CXXConstructorDecl>(Method);
      if (!Method->getTypeSourceInfo() ||
          (Ctor && Ctor->isInheritingConstructor()))
        continue;
    }

    Decl *NewMember = Instantiator.Visit(Member);
    if (NewMember) {
      if (FieldDecl *Field = dyn_cast<FieldDecl>(NewMember)) {
        Fields.push_back(Field);
      } else if (EnumDecl *Enum = dyn_cast<EnumDecl>(NewMember)) {
        // C++11 [temp.inst]p1: The implicit instantiation of a class template
        // specialization causes the implicit instantiation of the definitions
        // of unscoped member enumerations.
        // Record a point of instantiation for this implicit instantiation.
        if (TSK == TSK_ImplicitInstantiation && !Enum->isScoped() &&
            Enum->isCompleteDefinition()) {
          MemberSpecializationInfo *MSInfo =Enum->getMemberSpecializationInfo();
          assert(MSInfo && "no spec info for member enum specialization");
          MSInfo->setTemplateSpecializationKind(TSK_ImplicitInstantiation);
          MSInfo->setPointOfInstantiation(PointOfInstantiation);
        }
      } else if (StaticAssertDecl *SA = dyn_cast<StaticAssertDecl>(NewMember)) {
        if (SA->isFailed()) {
          // A static_assert failed. Bail out; instantiating this
          // class is probably not meaningful.
          Instantiation->setInvalidDecl();
          break;
        }
      } else if (CXXMethodDecl *MD = dyn_cast<CXXMethodDecl>(NewMember)) {
        if (MD->isConstexpr() && !MD->getFriendObjectKind() &&
            (MD->isVirtualAsWritten() || Instantiation->getNumBases()))
          MightHaveConstexprVirtualFunctions = true;
      }

      if (NewMember->isInvalidDecl())
        Instantiation->setInvalidDecl();
    } else {
      // FIXME: Eventually, a NULL return will mean that one of the
      // instantiations was a semantic disaster, and we'll want to mark the
      // declaration invalid.
      // For now, we expect to skip some members that we can't yet handle.
    }
  }

  // Fire inject_members annotations for this specialization, before the
  // fields are finished. inject_members never runs on a dependent pattern
  // (the member types there are dependent, so the callback's decisions
  // would be computed from garbage): for class templates it runs here, per
  // specialization, with the concrete type.
  if (!Instantiation->isInvalidDecl() && CanProcessTokenInjections()) {
    AccessSpecifier DefaultAS =
        Instantiation->getTagKind() == TagTypeKind::Class ? AS_private
                                                          : AS_public;
    bool Injected = false;
    TokenSequenceData TSD;
    for (unsigned I = 0;
         EvaluateInjectMembersAnnotation(Instantiation, I, TSD); ++I) {
      if (TSD.empty())
        continue;
      SmallVector<Expr::EvalStatus::TokenInjection, 1> Injs;
      Injs.push_back({PointOfInstantiation, Instantiation, TSD, DefaultAS});
      ProcessTokenInjectionsFromParserBridge(Injs);
      Injected = true;
    }
    // Newly injected fields must participate in field completion; the
    // record's field list is authoritative.
    if (Injected) {
      Fields.clear();
      for (FieldDecl *FD : Instantiation->fields())
        Fields.push_back(FD);
    }
  }

  // Finish checking fields.
  ActOnFields(nullptr, Instantiation->getLocation(), Instantiation, Fields,
              SourceLocation(), SourceLocation(), ParsedAttributesView());
  CheckCompletedCXXClass(nullptr, Instantiation);

  // The class is now complete. Parse any late-parsed portions of members that
  // were injected (via queue_injection in a consteval block) while the class
  // was still being defined. Declarations were added immediately so they were
  // visible to later members/introspection; default arguments, member
  // initializers, and bodies wait until completion because they may refer to
  // the class type.
  ProcessDeferredInjectedDefsFromParserBridge(Instantiation,
                                              !Instantiation->isInvalidDecl());

  // Default arguments are parsed, if not instantiated. We can go instantiate
  // default arg exprs for default constructors if necessary now. Unless we're
  // parsing a class, in which case wait until that's finished.
  if (ParsingClassDepth == 0)
    ActOnFinishCXXNonNestedClass();

  // Instantiate late parsed attributes, and attach them to their decls.
  // See Sema::InstantiateAttrs
  for (LateInstantiatedAttrVec::iterator I = LateAttrs.begin(),
       E = LateAttrs.end(); I != E; ++I) {
    assert(CurrentInstantiationScope == Instantiator.getStartingScope());
    CurrentInstantiationScope = I->Scope;

    // Allow 'this' within late-parsed attributes.
    auto *ND = cast<NamedDecl>(I->NewDecl);
    auto *ThisContext = dyn_cast_or_null<CXXRecordDecl>(ND->getDeclContext());
    CXXThisScopeRAII ThisScope(*this, ThisContext, Qualifiers(),
                               ND->isCXXInstanceMember());

    Attr *NewAttr =
      instantiateTemplateAttribute(I->TmplAttr, Context, *this, TemplateArgs);
    if (NewAttr)
      I->NewDecl->addAttr(NewAttr);
    LocalInstantiationScope::deleteScopes(I->Scope,
                                          Instantiator.getStartingScope());
  }
  Instantiator.disableLateAttributeInstantiation();
  LateAttrs.clear();

  ActOnFinishDelayedMemberInitializers(Instantiation);

  // FIXME: We should do something similar for explicit instantiations so they
  // end up in the right module.
  if (TSK == TSK_ImplicitInstantiation) {
    Instantiation->setLocation(Pattern->getLocation());
    Instantiation->setLocStart(Pattern->getInnerLocStart());
    Instantiation->setBraceRange(Pattern->getBraceRange());
  }

  if (!Instantiation->isInvalidDecl()) {
    // Perform any dependent diagnostics from the pattern.
    if (Pattern->isDependentContext())
      PerformDependentDiagnostics(Pattern, TemplateArgs);

    // Instantiate any out-of-line class template partial
    // specializations now.
    for (TemplateDeclInstantiator::delayed_partial_spec_iterator
              P = Instantiator.delayed_partial_spec_begin(),
           PEnd = Instantiator.delayed_partial_spec_end();
         P != PEnd; ++P) {
      if (!Instantiator.InstantiateClassTemplatePartialSpecialization(
              P->first, P->second)) {
        Instantiation->setInvalidDecl();
        break;
      }
    }

    // Instantiate any out-of-line variable template partial
    // specializations now.
    for (TemplateDeclInstantiator::delayed_var_partial_spec_iterator
              P = Instantiator.delayed_var_partial_spec_begin(),
           PEnd = Instantiator.delayed_var_partial_spec_end();
         P != PEnd; ++P) {
      if (!Instantiator.InstantiateVarTemplatePartialSpecialization(
              P->first, P->second)) {
        Instantiation->setInvalidDecl();
        break;
      }
    }
  }

  // Exit the scope of this instantiation.
  SavedContext.pop();

  // Handle annotation on_complete callbacks for the instantiated class.
  if (!Instantiation->isInvalidDecl()) {
    HandleAnnotationOnComplete(Instantiation);
    ProcessPendingTokenInjections();
  }

  if (!Instantiation->isInvalidDecl()) {
    // Always emit the vtable for an explicit instantiation definition
    // of a polymorphic class template specialization. Otherwise, eagerly
    // instantiate only constexpr virtual functions in preparation for their use
    // in constant evaluation.
    if (TSK == TSK_ExplicitInstantiationDefinition)
      MarkVTableUsed(PointOfInstantiation, Instantiation, true);
    else if (MightHaveConstexprVirtualFunctions)
      MarkVirtualMembersReferenced(PointOfInstantiation, Instantiation,
                                   /*ConstexprOnly*/ true);
  }

  Consumer.HandleTagDeclDefinition(Instantiation);

  return Instantiation->isInvalidDecl();
}

bool Sema::InstantiateEnum(SourceLocation PointOfInstantiation,
                           EnumDecl *Instantiation, EnumDecl *Pattern,
                           const MultiLevelTemplateArgumentList &TemplateArgs,
                           TemplateSpecializationKind TSK) {
#ifndef NDEBUG
  RecursiveInstGuard AlreadyInstantiating(*this, Instantiation,
                                          RecursiveInstGuard::Kind::Template);
  assert(!AlreadyInstantiating && "should have been caught by caller");
#endif

  EnumDecl *PatternDef = Pattern->getDefinition();
  if (DiagnoseUninstantiableTemplate(PointOfInstantiation, Instantiation,
                                 Instantiation->getInstantiatedFromMemberEnum(),
                                     Pattern, PatternDef, TSK,/*Complain*/true))
    return true;
  Pattern = PatternDef;

  // Record the point of instantiation.
  if (MemberSpecializationInfo *MSInfo
        = Instantiation->getMemberSpecializationInfo()) {
    MSInfo->setTemplateSpecializationKind(TSK);
    MSInfo->setPointOfInstantiation(PointOfInstantiation);
  }

  NonSFINAEContext _(*this);
  InstantiatingTemplate Inst(*this, PointOfInstantiation, Instantiation);
  if (Inst.isInvalid())
    return true;
  PrettyDeclStackTraceEntry CrashInfo(Context, Instantiation, SourceLocation(),
                                      "instantiating enum definition");

  // The instantiation is visible here, even if it was first declared in an
  // unimported module.
  Instantiation->setVisibleDespiteOwningModule();

  // Enter the scope of this instantiation. We don't use
  // PushDeclContext because we don't have a scope.
  ContextRAII SavedContext(*this, Instantiation);
  EnterExpressionEvaluationContext EvalContext(
      *this, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);

  LocalInstantiationScope Scope(*this, /*MergeWithParentScope*/true);

  // Pull attributes from the pattern onto the instantiation.
  InstantiateAttrs(TemplateArgs, Pattern, Instantiation);

  TemplateDeclInstantiator Instantiator(*this, Instantiation, TemplateArgs);
  Instantiator.InstantiateEnumDefinition(Instantiation, Pattern);

  // Exit the scope of this instantiation.
  SavedContext.pop();

  return Instantiation->isInvalidDecl();
}

bool Sema::InstantiateInClassInitializer(
    SourceLocation PointOfInstantiation, FieldDecl *Instantiation,
    FieldDecl *Pattern, const MultiLevelTemplateArgumentList &TemplateArgs) {
  // If there is no initializer, we don't need to do anything.
  if (!Pattern->hasInClassInitializer())
    return false;

  assert(Instantiation->getInClassInitStyle() ==
             Pattern->getInClassInitStyle() &&
         "pattern and instantiation disagree about init style");

  RecursiveInstGuard AlreadyInstantiating(*this, Instantiation,
                                          RecursiveInstGuard::Kind::Template);
  if (AlreadyInstantiating)
    // Error out if we hit an instantiation cycle for this initializer.
    return Diag(PointOfInstantiation,
                diag::err_default_member_initializer_cycle)
           << Instantiation;

  // Error out if we haven't parsed the initializer of the pattern yet because
  // we are waiting for the closing brace of the outer class.
  Expr *OldInit = Pattern->getInClassInitializer();
  if (!OldInit) {
    RecordDecl *PatternRD = Pattern->getParent();
    RecordDecl *OutermostClass = PatternRD->getOuterLexicalRecordContext();
    Diag(PointOfInstantiation,
         diag::err_default_member_initializer_not_yet_parsed)
        << OutermostClass << Pattern;
    Diag(Pattern->getEndLoc(),
         diag::note_default_member_initializer_not_yet_parsed);
    Instantiation->setInvalidDecl();
    return true;
  }

  NonSFINAEContext _(*this);
  InstantiatingTemplate Inst(*this, PointOfInstantiation, Instantiation);
  if (Inst.isInvalid())
    return true;
  PrettyDeclStackTraceEntry CrashInfo(Context, Instantiation, SourceLocation(),
                                      "instantiating default member init");

  // Enter the scope of this instantiation. We don't use PushDeclContext because
  // we don't have a scope.
  ContextRAII SavedContext(*this, Instantiation->getParent());
  EnterExpressionEvaluationContext EvalContext(
      *this, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);
  ExprEvalContexts.back().DelayedDefaultInitializationContext = {
      PointOfInstantiation, Instantiation, CurContext};
  enterInitializerOfAnyUse(ExprEvalContexts.back());

  LocalInstantiationScope Scope(*this, true);

  // Instantiate the initializer.
  ActOnStartCXXInClassMemberInitializer();
  CXXThisScopeRAII ThisScope(*this, Instantiation->getParent(), Qualifiers());

  ExprResult NewInit = SubstInitializer(OldInit, TemplateArgs,
                                        /*CXXDirectInit=*/false);
  Expr *Init = NewInit.get();
  assert((!Init || !isa<ParenListExpr>(Init)) && "call-style init in class");
  ActOnFinishCXXInClassMemberInitializer(
      Instantiation, Init ? Init->getBeginLoc() : SourceLocation(), Init);

  if (auto *L = getASTMutationListener())
    L->DefaultMemberInitializerInstantiated(Instantiation);

  // Return true if the in-class initializer is still missing.
  return !Instantiation->getInClassInitializer();
}

namespace {
  /// A partial specialization whose template arguments have matched
  /// a given template-id.
  struct PartialSpecMatchResult {
    ClassTemplatePartialSpecializationDecl *Partial;
    TemplateArgumentList *Args;
  };
}

bool Sema::usesPartialOrExplicitSpecialization(
    SourceLocation Loc, ClassTemplateSpecializationDecl *ClassTemplateSpec) {
  if (ClassTemplateSpec->getTemplateSpecializationKind() ==
      TSK_ExplicitSpecialization)
    return true;

  SmallVector<ClassTemplatePartialSpecializationDecl *, 4> PartialSpecs;
  ClassTemplateDecl *CTD = ClassTemplateSpec->getSpecializedTemplate();
  CTD->getPartialSpecializations(PartialSpecs);
  for (ClassTemplatePartialSpecializationDecl *CTPSD : PartialSpecs) {
    // C++ [temp.spec.partial.member]p2:
    //   If the primary member template is explicitly specialized for a given
    //   (implicit) specialization of the enclosing class template, the partial
    //   specializations of the member template are ignored for this
    //   specialization of the enclosing class template. If a partial
    //   specialization of the member template is explicitly specialized for a
    //   given (implicit) specialization of the enclosing class template, the
    //   primary member template and its other partial specializations are still
    //   considered for this specialization of the enclosing class template.
    if (CTD->getMostRecentDecl()->isMemberSpecialization() &&
        !CTPSD->getMostRecentDecl()->isMemberSpecialization())
      continue;

    TemplateDeductionInfo Info(Loc);
    if (DeduceTemplateArguments(CTPSD,
                                ClassTemplateSpec->getTemplateArgs().asArray(),
                                Info) == TemplateDeductionResult::Success)
      return true;
  }

  return false;
}

/// Get the instantiation pattern to use to instantiate the definition of a
/// given ClassTemplateSpecializationDecl (either the pattern of the primary
/// template or of a partial specialization).
static ActionResult<CXXRecordDecl *> getPatternForClassTemplateSpecialization(
    Sema &S, SourceLocation PointOfInstantiation,
    ClassTemplateSpecializationDecl *ClassTemplateSpec,
    TemplateSpecializationKind TSK, bool PrimaryStrictPackMatch) {
  std::optional<Sema::NonSFINAEContext> NSC(S);
  Sema::InstantiatingTemplate Inst(S, PointOfInstantiation, ClassTemplateSpec);
  if (Inst.isInvalid())
    return {/*Invalid=*/true};

  llvm::PointerUnion<ClassTemplateDecl *,
                     ClassTemplatePartialSpecializationDecl *>
      Specialized = ClassTemplateSpec->getSpecializedTemplateOrPartial();
  if (!isa<ClassTemplatePartialSpecializationDecl *>(Specialized)) {
    // Find best matching specialization.
    ClassTemplateDecl *Template = ClassTemplateSpec->getSpecializedTemplate();

    // C++ [temp.class.spec.match]p1:
    //   When a class template is used in a context that requires an
    //   instantiation of the class, it is necessary to determine
    //   whether the instantiation is to be generated using the primary
    //   template or one of the partial specializations. This is done by
    //   matching the template arguments of the class template
    //   specialization with the template argument lists of the partial
    //   specializations.
    typedef PartialSpecMatchResult MatchResult;
    SmallVector<MatchResult, 4> Matched, ExtraMatched;
    SmallVector<ClassTemplatePartialSpecializationDecl *, 4> PartialSpecs;
    Template->getPartialSpecializations(PartialSpecs);
    TemplateSpecCandidateSet FailedCandidates(PointOfInstantiation);
    for (ClassTemplatePartialSpecializationDecl *Partial : PartialSpecs) {
      // C++ [temp.spec.partial.member]p2:
      //   If the primary member template is explicitly specialized for a given
      //   (implicit) specialization of the enclosing class template, the
      //   partial specializations of the member template are ignored for this
      //   specialization of the enclosing class template. If a partial
      //   specialization of the member template is explicitly specialized for a
      //   given (implicit) specialization of the enclosing class template, the
      //   primary member template and its other partial specializations are
      //   still considered for this specialization of the enclosing class
      //   template.
      if (Template->getMostRecentDecl()->isMemberSpecialization() &&
          !Partial->getMostRecentDecl()->isMemberSpecialization())
        continue;

      TemplateDeductionInfo Info(FailedCandidates.getLocation());
      if (TemplateDeductionResult Result = S.DeduceTemplateArguments(
              Partial, ClassTemplateSpec->getTemplateArgs().asArray(), Info);
          Result != TemplateDeductionResult::Success) {
        // Store the failed-deduction information for use in diagnostics, later.
        // TODO: Actually use the failed-deduction info?
        FailedCandidates.addCandidate().set(
            DeclAccessPair::make(Template, AS_public), Partial,
            MakeDeductionFailureInfo(S.Context, Result, Info));
        (void)Result;
      } else {
        auto &List = Info.hasStrictPackMatch() ? ExtraMatched : Matched;
        List.push_back(MatchResult{Partial, Info.takeCanonical()});
      }
    }
    if (Matched.empty() && PrimaryStrictPackMatch)
      Matched = std::move(ExtraMatched);

    // If we're dealing with a member template where the template parameters
    // have been instantiated, this provides the original template parameters
    // from which the member template's parameters were instantiated.

    if (Matched.size() >= 1) {
      SmallVectorImpl<MatchResult>::iterator Best = Matched.begin();
      if (Matched.size() == 1) {
        //   -- If exactly one matching specialization is found, the
        //      instantiation is generated from that specialization.
        // We don't need to do anything for this.
      } else {
        //   -- If more than one matching specialization is found, the
        //      partial order rules (14.5.4.2) are used to determine
        //      whether one of the specializations is more specialized
        //      than the others. If none of the specializations is more
        //      specialized than all of the other matching
        //      specializations, then the use of the class template is
        //      ambiguous and the program is ill-formed.
        for (SmallVectorImpl<MatchResult>::iterator P = Best + 1,
                                                 PEnd = Matched.end();
             P != PEnd; ++P) {
          if (S.getMoreSpecializedPartialSpecialization(
                  P->Partial, Best->Partial, PointOfInstantiation) ==
              P->Partial)
            Best = P;
        }

        // Determine if the best partial specialization is more specialized than
        // the others.
        bool Ambiguous = false;
        for (SmallVectorImpl<MatchResult>::iterator P = Matched.begin(),
                                                 PEnd = Matched.end();
             P != PEnd; ++P) {
          if (P != Best && S.getMoreSpecializedPartialSpecialization(
                               P->Partial, Best->Partial,
                               PointOfInstantiation) != Best->Partial) {
            Ambiguous = true;
            break;
          }
        }

        if (Ambiguous) {
          // Partial ordering did not produce a clear winner. Complain.
          Inst.Clear();
          NSC.reset();
          S.Diag(PointOfInstantiation,
                 diag::err_partial_spec_ordering_ambiguous)
              << ClassTemplateSpec;

          // Print the matching partial specializations.
          for (SmallVectorImpl<MatchResult>::iterator P = Matched.begin(),
                                                   PEnd = Matched.end();
               P != PEnd; ++P)
            S.Diag(P->Partial->getLocation(), diag::note_partial_spec_match)
                << S.getTemplateArgumentBindingsText(
                       P->Partial->getTemplateParameters(), *P->Args);

          return {/*Invalid=*/true};
        }
      }

      ClassTemplateSpec->setInstantiationOf(Best->Partial, Best->Args);
    } else {
      //   -- If no matches are found, the instantiation is generated
      //      from the primary template.
    }
  }

  CXXRecordDecl *Pattern = nullptr;
  Specialized = ClassTemplateSpec->getSpecializedTemplateOrPartial();
  if (auto *PartialSpec =
          Specialized.dyn_cast<ClassTemplatePartialSpecializationDecl *>()) {
    // Instantiate using the best class template partial specialization.
    while (PartialSpec->getInstantiatedFromMember()) {
      // If we've found an explicit specialization of this class template,
      // stop here and use that as the pattern.
      if (PartialSpec->isMemberSpecialization())
        break;

      PartialSpec = PartialSpec->getInstantiatedFromMember();
    }
    Pattern = PartialSpec;
  } else {
    ClassTemplateDecl *Template = ClassTemplateSpec->getSpecializedTemplate();
    while (Template->getInstantiatedFromMemberTemplate()) {
      // If we've found an explicit specialization of this class template,
      // stop here and use that as the pattern.
      if (Template->isMemberSpecialization())
        break;

      Template = Template->getInstantiatedFromMemberTemplate();
    }
    Pattern = Template->getTemplatedDecl();
  }

  return Pattern;
}

bool Sema::InstantiateClassTemplateSpecialization(
    SourceLocation PointOfInstantiation,
    ClassTemplateSpecializationDecl *ClassTemplateSpec,
    TemplateSpecializationKind TSK, bool Complain,
    bool PrimaryStrictPackMatch) {
  // Perform the actual instantiation on the canonical declaration.
  ClassTemplateSpec = cast<ClassTemplateSpecializationDecl>(
      ClassTemplateSpec->getCanonicalDecl());
  if (ClassTemplateSpec->isInvalidDecl())
    return true;

  Sema::RecursiveInstGuard AlreadyInstantiating(
      *this, ClassTemplateSpec, Sema::RecursiveInstGuard::Kind::Template);
  if (AlreadyInstantiating)
    return false;

  bool HadAvaibilityWarning =
      ShouldDiagnoseAvailabilityOfDecl(ClassTemplateSpec, nullptr, nullptr)
          .first != AR_Available;

  ActionResult<CXXRecordDecl *> Pattern =
      getPatternForClassTemplateSpecialization(*this, PointOfInstantiation,
                                               ClassTemplateSpec, TSK,
                                               PrimaryStrictPackMatch);

  if (!Pattern.isUsable())
    return Pattern.isInvalid();

  bool Err = InstantiateClassImpl(
      PointOfInstantiation, ClassTemplateSpec, Pattern.get(),
      getTemplateInstantiationArgs(ClassTemplateSpec), TSK, Complain);

  // If we haven't already warn on avaibility, consider the avaibility
  // attributes of the partial specialization.
  // Note that - because we need to have deduced the partial specialization -
  // We can only emit these warnings when the specialization is instantiated.
  if (!Err && !HadAvaibilityWarning) {
    assert(ClassTemplateSpec->getTemplateSpecializationKind() !=
           TSK_Undeclared);
    DiagnoseAvailabilityOfDecl(ClassTemplateSpec, PointOfInstantiation);
  }
  return Err;
}

void
Sema::InstantiateClassMembers(SourceLocation PointOfInstantiation,
                              CXXRecordDecl *Instantiation,
                        const MultiLevelTemplateArgumentList &TemplateArgs,
                              TemplateSpecializationKind TSK) {
  // FIXME: We need to notify the ASTMutationListener that we did all of these
  // things, in case we have an explicit instantiation definition in a PCM, a
  // module, or preamble, and the declaration is in an imported AST.
  assert(
      (TSK == TSK_ExplicitInstantiationDefinition ||
       TSK == TSK_ExplicitInstantiationDeclaration ||
       (TSK == TSK_ImplicitInstantiation && Instantiation->isLocalClass())) &&
      "Unexpected template specialization kind!");
  for (auto *D : Instantiation->decls()) {
    bool SuppressNew = false;
    if (auto *Function = dyn_cast<FunctionDecl>(D)) {
      if (FunctionDecl *Pattern =
              Function->getInstantiatedFromMemberFunction()) {

        if (Function->getTrailingRequiresClause()) {
          ConstraintSatisfaction Satisfaction;
          if (CheckFunctionConstraints(Function, Satisfaction) ||
              !Satisfaction.IsSatisfied) {
            continue;
          }
        }

        if (Function->hasAttr<ExcludeFromExplicitInstantiationAttr>())
          continue;

        TemplateSpecializationKind PrevTSK =
            Function->getTemplateSpecializationKind();
        if (PrevTSK == TSK_ExplicitSpecialization)
          continue;

        if (CheckSpecializationInstantiationRedecl(
                PointOfInstantiation, TSK, Function, PrevTSK,
                Function->getPointOfInstantiation(), SuppressNew) ||
            SuppressNew)
          continue;

        // C++11 [temp.explicit]p8:
        //   An explicit instantiation definition that names a class template
        //   specialization explicitly instantiates the class template
        //   specialization and is only an explicit instantiation definition
        //   of members whose definition is visible at the point of
        //   instantiation.
        if (TSK == TSK_ExplicitInstantiationDefinition && !Pattern->isDefined())
          continue;

        Function->setTemplateSpecializationKind(TSK, PointOfInstantiation);

        if (Function->isDefined()) {
          // Let the ASTConsumer know that this function has been explicitly
          // instantiated now, and its linkage might have changed.
          Consumer.HandleTopLevelDecl(DeclGroupRef(Function));
        } else if (TSK == TSK_ExplicitInstantiationDefinition) {
          InstantiateFunctionDefinition(PointOfInstantiation, Function);
        } else if (TSK == TSK_ImplicitInstantiation) {
          PendingLocalImplicitInstantiations.push_back(
              std::make_pair(Function, PointOfInstantiation));
        }
      }
    } else if (auto *Var = dyn_cast<VarDecl>(D)) {
      if (isa<VarTemplateSpecializationDecl>(Var))
        continue;

      if (Var->isStaticDataMember()) {
        if (Var->hasAttr<ExcludeFromExplicitInstantiationAttr>())
          continue;

        MemberSpecializationInfo *MSInfo = Var->getMemberSpecializationInfo();
        assert(MSInfo && "No member specialization information?");
        if (MSInfo->getTemplateSpecializationKind()
                                                 == TSK_ExplicitSpecialization)
          continue;

        if (CheckSpecializationInstantiationRedecl(PointOfInstantiation, TSK,
                                                   Var,
                                        MSInfo->getTemplateSpecializationKind(),
                                              MSInfo->getPointOfInstantiation(),
                                                   SuppressNew) ||
            SuppressNew)
          continue;

        if (TSK == TSK_ExplicitInstantiationDefinition) {
          // C++0x [temp.explicit]p8:
          //   An explicit instantiation definition that names a class template
          //   specialization explicitly instantiates the class template
          //   specialization and is only an explicit instantiation definition
          //   of members whose definition is visible at the point of
          //   instantiation.
          if (!Var->getInstantiatedFromStaticDataMember()->getDefinition())
            continue;

          Var->setTemplateSpecializationKind(TSK, PointOfInstantiation);
          InstantiateVariableDefinition(PointOfInstantiation, Var);
        } else {
          Var->setTemplateSpecializationKind(TSK, PointOfInstantiation);
        }
      }
    } else if (auto *Record = dyn_cast<CXXRecordDecl>(D)) {
      if (Record->hasAttr<ExcludeFromExplicitInstantiationAttr>())
        continue;

      // Always skip the injected-class-name, along with any
      // redeclarations of nested classes, since both would cause us
      // to try to instantiate the members of a class twice.
      // Skip closure types; they'll get instantiated when we instantiate
      // the corresponding lambda-expression.
      if (Record->isInjectedClassName() || Record->getPreviousDecl() ||
          Record->isLambda())
        continue;

      MemberSpecializationInfo *MSInfo = Record->getMemberSpecializationInfo();
      assert(MSInfo && "No member specialization information?");

      if (MSInfo->getTemplateSpecializationKind()
                                                == TSK_ExplicitSpecialization)
        continue;

      if (Context.getTargetInfo().getTriple().isOSWindows() &&
          TSK == TSK_ExplicitInstantiationDeclaration) {
        // On Windows, explicit instantiation decl of the outer class doesn't
        // affect the inner class. Typically extern template declarations are
        // used in combination with dll import/export annotations, but those
        // are not propagated from the outer class templates to inner classes.
        // Therefore, do not instantiate inner classes on this platform, so
        // that users don't end up with undefined symbols during linking.
        continue;
      }

      if (CheckSpecializationInstantiationRedecl(PointOfInstantiation, TSK,
                                                 Record,
                                        MSInfo->getTemplateSpecializationKind(),
                                              MSInfo->getPointOfInstantiation(),
                                                 SuppressNew) ||
          SuppressNew)
        continue;

      CXXRecordDecl *Pattern = Record->getInstantiatedFromMemberClass();
      assert(Pattern && "Missing instantiated-from-template information");

      if (!Record->getDefinition()) {
        if (!Pattern->getDefinition()) {
          // C++0x [temp.explicit]p8:
          //   An explicit instantiation definition that names a class template
          //   specialization explicitly instantiates the class template
          //   specialization and is only an explicit instantiation definition
          //   of members whose definition is visible at the point of
          //   instantiation.
          if (TSK == TSK_ExplicitInstantiationDeclaration) {
            MSInfo->setTemplateSpecializationKind(TSK);
            MSInfo->setPointOfInstantiation(PointOfInstantiation);
          }

          continue;
        }

        InstantiateClass(PointOfInstantiation, Record, Pattern,
                         TemplateArgs,
                         TSK);
      } else {
        if (TSK == TSK_ExplicitInstantiationDefinition &&
            Record->getTemplateSpecializationKind() ==
                TSK_ExplicitInstantiationDeclaration) {
          Record->setTemplateSpecializationKind(TSK);
          MarkVTableUsed(PointOfInstantiation, Record, true);
        }
      }

      Pattern = cast_or_null<CXXRecordDecl>(Record->getDefinition());
      if (Pattern)
        InstantiateClassMembers(PointOfInstantiation, Pattern, TemplateArgs,
                                TSK);
    } else if (auto *Enum = dyn_cast<EnumDecl>(D)) {
      MemberSpecializationInfo *MSInfo = Enum->getMemberSpecializationInfo();
      assert(MSInfo && "No member specialization information?");

      if (MSInfo->getTemplateSpecializationKind()
            == TSK_ExplicitSpecialization)
        continue;

      if (CheckSpecializationInstantiationRedecl(
            PointOfInstantiation, TSK, Enum,
            MSInfo->getTemplateSpecializationKind(),
            MSInfo->getPointOfInstantiation(), SuppressNew) ||
          SuppressNew)
        continue;

      if (Enum->getDefinition())
        continue;

      EnumDecl *Pattern = Enum->getTemplateInstantiationPattern();
      assert(Pattern && "Missing instantiated-from-template information");

      if (TSK == TSK_ExplicitInstantiationDefinition) {
        if (!Pattern->getDefinition())
          continue;

        InstantiateEnum(PointOfInstantiation, Enum, Pattern, TemplateArgs, TSK);
      } else {
        MSInfo->setTemplateSpecializationKind(TSK);
        MSInfo->setPointOfInstantiation(PointOfInstantiation);
      }
    } else if (auto *Field = dyn_cast<FieldDecl>(D)) {
      // No need to instantiate in-class initializers during explicit
      // instantiation.
      if (Field->hasInClassInitializer() && TSK == TSK_ImplicitInstantiation) {
        // Handle local classes which could have substituted template params.
        CXXRecordDecl *ClassPattern =
            Instantiation->isLocalClass()
                ? Instantiation->getInstantiatedFromMemberClass()
                : Instantiation->getTemplateInstantiationPattern();

        DeclContext::lookup_result Lookup =
            ClassPattern->lookup(Field->getDeclName());
        FieldDecl *Pattern = Lookup.find_first<FieldDecl>();
        assert(Pattern);
        InstantiateInClassInitializer(PointOfInstantiation, Field, Pattern,
                                      TemplateArgs);
      }
    }
  }
}

void
Sema::InstantiateClassTemplateSpecializationMembers(
                                           SourceLocation PointOfInstantiation,
                            ClassTemplateSpecializationDecl *ClassTemplateSpec,
                                               TemplateSpecializationKind TSK) {
  // C++0x [temp.explicit]p7:
  //   An explicit instantiation that names a class template
  //   specialization is an explicit instantion of the same kind
  //   (declaration or definition) of each of its members (not
  //   including members inherited from base classes) that has not
  //   been previously explicitly specialized in the translation unit
  //   containing the explicit instantiation, except as described
  //   below.
  InstantiateClassMembers(PointOfInstantiation, ClassTemplateSpec,
                          getTemplateInstantiationArgs(ClassTemplateSpec),
                          TSK);
}

StmtResult
Sema::SubstStmt(Stmt *S, const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!S)
    return S;

  TemplateInstantiator Instantiator(*this, TemplateArgs,
                                    SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformStmt(S);
}

ExprResult Sema::ExpandMatchOfInitializer(MatchSelectExpr *E,
                                          bool Instantiated) {
  CodeSynthesisContext Ctx;
  Ctx.Kind = CodeSynthesisContext::PatternMatchingExpansion;
  Ctx.Arms = Instantiated ? CodeSynthesisContext::ArmsToExpand::Instantiated
                          : CodeSynthesisContext::ArmsToExpand::Written;
  Ctx.PointOfInstantiation = E->getMatchLoc();
  Ctx.Entity = cast<Decl>(CurContext);
  ScopedCodeSynthesisContext SynthesisContext(*this, Ctx);
  LocalInstantiationScope Scope(*this);
  MultiLevelTemplateArgumentList TemplateArgs;
  TemplateInstantiator Instantiator(*this, TemplateArgs, E->getMatchLoc(),
                                    DeclarationName());
  return Instantiator.TransformExpr(E);
}

ExprResult Sema::ExpandDeferredMatchSelectExpr(MatchSelectExpr *E) {
  CodeSynthesisContext Ctx;
  Ctx.Kind = CodeSynthesisContext::PatternMatchingExpansion;
  Ctx.PointOfInstantiation = E->getMatchLoc();
  Ctx.Entity = cast<Decl>(CurContext);
  ScopedCodeSynthesisContext SynthesisContext(*this, Ctx);
  LocalInstantiationScope Scope(*this);
  // The current context is the one that the match was entered with, and the
  // match enters one of its own again: its handlers belong to the expression
  // around both.
  std::optional<InHandlerOfMatch> HandlersAreOutside;
  if (!currentEvaluationContext().isUnevaluated())
    HandlersAreOutside.emplace(*this);
  MultiLevelTemplateArgumentList TemplateArgs;
  TemplateInstantiator Instantiator(*this, TemplateArgs, E->getMatchLoc(),
                                    DeclarationName());
  return Instantiator.TransformExpr(E);
}

ExprResult Sema::ExpandDeferredMatchTestExpr(MatchTestExpr *E) {
  CodeSynthesisContext Ctx;
  Ctx.Kind = CodeSynthesisContext::PatternMatchingExpansion;
  Ctx.PointOfInstantiation = E->getMatchLoc();
  Ctx.Entity = cast<Decl>(CurContext);
  ScopedCodeSynthesisContext SynthesisContext(*this, Ctx);
  LocalInstantiationScope Scope(*this);
  MultiLevelTemplateArgumentList TemplateArgs;
  TemplateInstantiator Instantiator(*this, TemplateArgs, E->getMatchLoc(),
                                    DeclarationName());
  return Instantiator.TransformExpr(E);
}

bool Sema::isCopyingCaseCode() const {
  if (!CaseCodeDiags.Copying)
    return false;
  // What a copy pushes is the substitution into a lambda-expression; any other
  // context is the instantiation of a template (a class, a function whose
  // return type is deduced) that the copy made necessary.
  for (size_t I = CaseCodeDiags.CopyContexts; I < CodeSynthesisContexts.size();
       ++I)
    switch (CodeSynthesisContexts[I].Kind) {
    case CodeSynthesisContext::LambdaExpressionSubstitution:
    case CodeSynthesisContext::PatternMatchingExpansion:
      continue;
    case CodeSynthesisContext::TemplateInstantiation: {
      // The local class that the copy declares again, and the definitions of
      // its members, are part of the copy: a local class is not the
      // instantiation of a template of its own, but of the function that it is
      // in.
      const Decl *Entity = CodeSynthesisContexts[I].Entity;
      const auto *Class = dyn_cast_or_null<CXXRecordDecl>(Entity);
      if (!Class)
        if (const auto *Method = dyn_cast_or_null<CXXMethodDecl>(Entity))
          Class = Method->getParent();
      if (Class && Class->isLocalClass() && !Class->isLambda())
        continue;
      return false;
    }
    default:
      return false;
    }
  return true;
}

QualType Sema::getTypeInCopyOfCaseCode(QualType T) {
  if (T.isNull() || !CurrentInstantiationScope || !isCopyingCaseCode())
    return T;
  auto *Closure = T->getAsCXXRecordDecl();
  if (!Closure || !Closure->isLambda())
    return T;
  if (auto Found =
          CurrentInstantiationScope->getInstantiationOfIfExists(Closure))
    if (auto *Copy = dyn_cast_or_null<CXXRecordDecl>(Found->dyn_cast<Decl *>());
        Copy && Copy != Closure && Copy->isLambda())
      return Context.getCanonicalTagType(Copy);
  return T;
}

bool Sema::ExpandMatchCondition(ConditionResult &Condition, SourceLocation Loc,
                                Stmt *&Handler, Expr *&Increment,
                                ConditionKind Kind) {
  assert(
      (Kind == ConditionKind::Boolean || Kind == ConditionKind::ConstexprIf) &&
      "unsupported case-condition kind");
  // (A condition that is expanded is not made again where a default argument
  // is used, see EnsureImmediateInvocationInDefaultArgs: the immediate
  // invocations in it and in the handler are evaluated here.)
  std::optional<EnterExpressionEvaluationContext> Expansion;
  if (isCheckingDefaultArgumentOrInitializer())
    Expansion.emplace(*this, ExpressionEvaluationContext::PotentiallyEvaluated,
                      ReuseLambdaContextDecl);
  CodeSynthesisContext Ctx;
  Ctx.Kind = CodeSynthesisContext::PatternMatchingExpansion;
  Ctx.PointOfInstantiation = Loc;
  Ctx.Entity = cast<Decl>(CurContext);
  ScopedCodeSynthesisContext SynthesisContext(*this, Ctx);
  LocalInstantiationScope Scope(*this);
  MultiLevelTemplateArgumentList TemplateArgs;
  TemplateInstantiator Instantiator(*this, TemplateArgs, Loc,
                                    DeclarationName());
  auto Transformed = Instantiator.TransformCaseConditionChain(
      Condition.get().second, Handler, Increment,
      Kind == ConditionKind::ConstexprIf);
  if (Transformed.Invalid)
    return true;

  Condition = ActOnCondition(nullptr, Loc, Transformed.Condition, Kind,
                             /*MissingOK=*/false);
  if (Condition.isInvalid())
    return true;

  // A null replacement means the handler is represented by candidate-specific
  // instantiations or was discarded by an if constexpr.
  Handler = Transformed.Handler;
  Increment = Transformed.Increment;
  return false;
}

bool Sema::SubstTemplateArgument(
    const TemplateArgumentLoc &Input,
    const MultiLevelTemplateArgumentList &TemplateArgs,
    TemplateArgumentLoc &Output, SourceLocation Loc,
    const DeclarationName &Entity) {
  TemplateInstantiator Instantiator(*this, TemplateArgs, Loc, Entity);
  return Instantiator.TransformTemplateArgument(Input, Output);
}

bool Sema::SubstTemplateArguments(
    ArrayRef<TemplateArgumentLoc> Args,
    const MultiLevelTemplateArgumentList &TemplateArgs,
    TemplateArgumentListInfo &Out) {
  TemplateInstantiator Instantiator(*this, TemplateArgs, SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformTemplateArguments(Args.begin(), Args.end(), Out);
}

bool Sema::SubstTemplateArgumentsInParameterMapping(
    ArrayRef<TemplateArgumentLoc> Args, SourceLocation BaseLoc,
    const MultiLevelTemplateArgumentList &TemplateArgs,
    TemplateArgumentListInfo &Out) {
  TemplateInstantiator Instantiator(
      TemplateInstantiator::ForParameterMappingSubstitution, *this, BaseLoc,
      TemplateArgs);
  return Instantiator.TransformTemplateArguments(Args.begin(), Args.end(), Out);
}

ExprResult
Sema::SubstExpr(Expr *E, const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!E)
    return E;

  TemplateInstantiator Instantiator(*this, TemplateArgs,
                                    SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformExpr(E);
}

ExprResult
Sema::SubstCXXIdExpr(Expr *E,
                     const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!E)
    return E;

  TemplateInstantiator Instantiator(*this, TemplateArgs, SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformAddressOfOperand(E);
}

ExprResult
Sema::SubstConstraintExpr(Expr *E,
                          const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!E)
    return E;

  TemplateInstantiator Instantiator(
      TemplateInstantiator::ForConstraintSubstitution, *this, TemplateArgs,
      SourceLocation(), DeclarationName());
  return Instantiator.TransformExpr(E);
}

ExprResult Sema::SubstConstraintExprWithoutSatisfaction(
    Expr *E, const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!E)
    return E;

  EnterExpressionEvaluationContext Context(
      *this, ExpressionEvaluationContext::Unevaluated);

  TemplateInstantiator Instantiator(*this, TemplateArgs, SourceLocation(),
                                    DeclarationName());
  Instantiator.setEvaluateConstraints(false);
  return Instantiator.TransformExpr(E);
}

ExprResult Sema::SubstConceptTemplateArguments(
    const ConceptSpecializationExpr *CSE, const Expr *ConstraintExpr,
    const MultiLevelTemplateArgumentList &MLTAL) {
  TemplateInstantiator Instantiator(*this, MLTAL, SourceLocation(),
                                    DeclarationName());
  const ASTTemplateArgumentListInfo *ArgsAsWritten =
      CSE->getTemplateArgsAsWritten();
  TemplateArgumentListInfo SubstArgs(ArgsAsWritten->getLAngleLoc(),
                                     ArgsAsWritten->getRAngleLoc());

  NonSFINAEContext _(*this);
  Sema::InstantiatingTemplate Inst(
      *this, ArgsAsWritten->arguments().front().getSourceRange().getBegin(),
      Sema::InstantiatingTemplate::ConstraintNormalization{},
      CSE->getConceptDecl(),
      ArgsAsWritten->arguments().front().getSourceRange());

  if (Inst.isInvalid())
    return ExprError();

  if (Instantiator.TransformConceptTemplateArguments(
          ArgsAsWritten->getTemplateArgs(),
          ArgsAsWritten->getTemplateArgs() +
              ArgsAsWritten->getNumTemplateArgs(),
          SubstArgs))
    return true;

  llvm::SmallVector<TemplateArgument, 4> NewArgList = llvm::map_to_vector(
      SubstArgs.arguments(),
      [](const TemplateArgumentLoc &Loc) { return Loc.getArgument(); });

  MultiLevelTemplateArgumentList MLTALForConstraint =
      getTemplateInstantiationArgs(
          CSE->getConceptDecl(), CSE->getConceptDecl()->getLexicalDeclContext(),
          /*Final=*/false,
          /*Innermost=*/NewArgList,
          /*RelativeToPrimary=*/true,
          /*Pattern=*/nullptr,
          /*ForConstraintInstantiation=*/true);

  // Rebuild a constraint, only substituting non-dependent concept names
  // and nothing else.
  // Given C<SomeType, SomeValue, SomeConceptName, SomeDependentConceptName>.
  // only SomeConceptName is substituted, in the constraint expression of C.
  struct ConstraintExprTransformer : TreeTransform<ConstraintExprTransformer> {
    using Base = TreeTransform<ConstraintExprTransformer>;
    MultiLevelTemplateArgumentList &MLTAL;

    ConstraintExprTransformer(Sema &SemaRef,
                              MultiLevelTemplateArgumentList &MLTAL)
        : TreeTransform(SemaRef), MLTAL(MLTAL) {}

    ExprResult TransformExpr(Expr *E) {
      if (!E)
        return E;
      switch (E->getStmtClass()) {
      case Stmt::BinaryOperatorClass:
      case Stmt::ConceptSpecializationExprClass:
      case Stmt::ParenExprClass:
      case Stmt::UnresolvedLookupExprClass:
      case Stmt::DependentTemplateIdExprClass:
        return Base::TransformExpr(E);
      default:
        break;
      }
      return E;
    }

    // Rebuild both branches of a conjunction / disjunction
    // even if there is a substitution failure in one of
    // the branch.
    ExprResult TransformBinaryOperator(BinaryOperator *E) {
      if (!(E->getOpcode() == BinaryOperatorKind::BO_LAnd ||
            E->getOpcode() == BinaryOperatorKind::BO_LOr))
        return E;

      ExprResult LHS = TransformExpr(E->getLHS());
      ExprResult RHS = TransformExpr(E->getRHS());

      if (LHS.get() == E->getLHS() && RHS.get() == E->getRHS())
        return E;

      return BinaryOperator::Create(SemaRef.Context, LHS.get(), RHS.get(),
                                    E->getOpcode(), SemaRef.Context.BoolTy,
                                    VK_PRValue, OK_Ordinary,
                                    E->getOperatorLoc(), FPOptionsOverride{});
    }

    bool TransformTemplateArgument(const TemplateArgumentLoc &Input,
                                   TemplateArgumentLoc &Output,
                                   bool Uneval = false) {
      if (Input.getArgument().isConceptOrConceptTemplateParameter())
        return Base::TransformTemplateArgument(Input, Output, Uneval);

      Output = Input;
      return false;
    }

    ExprResult RebuildConceptSpecialization(ConceptDecl *ResolvedConcept,
                                            SourceLocation NameLoc,
                                            SourceLocation LAngleLoc,
                                            SourceLocation RAngleLoc,
                                            const TemplateArgumentLoc *Args,
                                            unsigned NumArgs) {
      TemplateArgumentListInfo TransArgs(LAngleLoc, RAngleLoc);
      if (TransformTemplateArguments(Args, NumArgs, TransArgs))
        return ExprError();

      CXXScopeSpec SS;
      DeclarationNameInfo NameInfo(ResolvedConcept->getDeclName(), NameLoc);
      return SemaRef.CheckConceptTemplateId(SS, SourceLocation(), NameInfo,
                                            ResolvedConcept, ResolvedConcept,
                                            &TransArgs, false);
    }

    ExprResult TransformDependentTemplateIdExpr(DependentTemplateIdExpr *E) {
      if (!E->isConceptReference())
        return E;

      TemplateTemplateParmDecl *TTP = E->getParameter();
      unsigned Depth = TTP->getDepth();
      unsigned Pos = TTP->getPosition();
      if (!MLTAL.hasTemplateArgument(Depth, Pos))
        return E;

      TemplateArgument Arg = MLTAL(Depth, Pos);
      if (PackIndexingTemplateStorage *PI =
              E->getTemplateName().getAsPackIndexingTemplate()) {
        UnsignedOrNone Index = PI->getSelectedIndex();
        if (Arg.getKind() != TemplateArgument::Pack || !Index ||
            *Index >= Arg.pack_size())
          return E;
        Arg = Arg.getPackAsArray()[*Index];
      }
      if (Arg.getKind() != TemplateArgument::Template)
        return E;
      ConceptDecl *ResolvedConcept = dyn_cast_if_present<ConceptDecl>(
          Arg.getAsTemplate().getAsTemplateDecl());
      if (!ResolvedConcept)
        return E;

      return RebuildConceptSpecialization(ResolvedConcept, E->getNameLoc(),
                                          E->getLAngleLoc(), E->getRAngleLoc(),
                                          E->template_arguments().data(),
                                          E->getNumTemplateArgs());
    }
  };

  ConstraintExprTransformer Transformer(*this, MLTALForConstraint);
  ExprResult Res =
      Transformer.TransformExpr(const_cast<Expr *>(ConstraintExpr));
  return Res;
}

ExprResult Sema::SubstInitializer(Expr *Init,
                          const MultiLevelTemplateArgumentList &TemplateArgs,
                          bool CXXDirectInit) {
  TemplateInstantiator Instantiator(*this, TemplateArgs, SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformInitializer(Init, CXXDirectInit);
}

bool Sema::SubstExprs(ArrayRef<Expr *> Exprs, bool IsCall,
                      const MultiLevelTemplateArgumentList &TemplateArgs,
                      SmallVectorImpl<Expr *> &Outputs) {
  if (Exprs.empty())
    return false;

  TemplateInstantiator Instantiator(*this, TemplateArgs,
                                    SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformExprs(Exprs.data(), Exprs.size(),
                                     IsCall, Outputs);
}

SpliceResult
Sema::SubstSpliceSpecifier(SpliceSpecifier *SS,
                           const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!SS)
    return SS;

  TemplateInstantiator Instantiator(*this, TemplateArgs, SourceLocation(),
                                    DeclarationName());
  return Instantiator.TransformSpliceSpecifier(SS);
}

NestedNameSpecifierLoc
Sema::SubstNestedNameSpecifierLoc(NestedNameSpecifierLoc NNS,
                        const MultiLevelTemplateArgumentList &TemplateArgs) {
  if (!NNS)
    return NestedNameSpecifierLoc();

  TemplateInstantiator Instantiator(*this, TemplateArgs, NNS.getBeginLoc(),
                                    DeclarationName());
  return Instantiator.TransformNestedNameSpecifierLoc(NNS);
}

DeclarationNameInfo
Sema::SubstDeclarationNameInfo(const DeclarationNameInfo &NameInfo,
                         const MultiLevelTemplateArgumentList &TemplateArgs) {
  TemplateInstantiator Instantiator(*this, TemplateArgs, NameInfo.getLoc(),
                                    NameInfo.getName());
  return Instantiator.TransformDeclarationNameInfo(NameInfo);
}

TemplateName
Sema::SubstTemplateName(SourceLocation TemplateKWLoc,
                        NestedNameSpecifierLoc &QualifierLoc, TemplateName Name,
                        SourceLocation NameLoc,
                        const MultiLevelTemplateArgumentList &TemplateArgs) {
  TemplateInstantiator Instantiator(*this, TemplateArgs, NameLoc,
                                    DeclarationName());
  return Instantiator.TransformTemplateName(QualifierLoc, TemplateKWLoc, Name,
                                            NameLoc);
}

static const Decl *getCanonicalParmVarDecl(const Decl *D) {
  // When storing ParmVarDecls in the local instantiation scope, we always
  // want to use the ParmVarDecl from the canonical function declaration,
  // since the map is then valid for any redeclaration or definition of that
  // function.
  if (const ParmVarDecl *PV = dyn_cast<ParmVarDecl>(D)) {
    // (The call operator of a lambda that is being transformed has no type yet,
    // and is not the declaration of another one.)
    if (const FunctionDecl *FD = dyn_cast<FunctionDecl>(PV->getDeclContext());
        FD && !FD->getType().isNull()) {
      unsigned i = PV->getFunctionScopeIndex();
      // This parameter might be from a freestanding function type within the
      // function and isn't necessarily referring to one of FD's parameters.
      if (i < FD->getNumParams() && FD->getParamDecl(i) == PV)
        return FD->getCanonicalDecl()->getParamDecl(i);
    }
  }

  return D;
}

llvm::PointerUnion<Decl *, LocalInstantiationScope::DeclArgumentPack *> *
LocalInstantiationScope::getInstantiationOfIfExists(const Decl *D) {
  D = getCanonicalParmVarDecl(D);
  for (LocalInstantiationScope *Current = this; Current;
       Current = Current->Outer) {

    // Check if we found something within this scope.
    const Decl *CheckD = D;
    do {
      LocalDeclsMap::iterator Found = Current->LocalDecls.find(CheckD);
      if (Found != Current->LocalDecls.end())
        return &Found->second;

      // If this is a tag declaration, it's possible that we need to look for
      // a previous declaration.
      if (const TagDecl *Tag = dyn_cast<TagDecl>(CheckD))
        CheckD = Tag->getPreviousDecl();
      else
        CheckD = nullptr;
    } while (CheckD);

    // If we aren't combined with our outer scope, we're done.
    if (!Current->CombineWithOuterScope)
      break;
  }
  return nullptr;
}

llvm::PointerUnion<Decl *, LocalInstantiationScope::DeclArgumentPack *> *
LocalInstantiationScope::findInstantiationOf(const Decl *D) {
  auto *Result = getInstantiationOfIfExists(D);
  if (Result)
    return Result;
  // If we're performing a partial substitution during template argument
  // deduction, we may not have values for template parameters yet.
  if (isa<NonTypeTemplateParmDecl>(D) || isa<TemplateTypeParmDecl>(D) ||
      isa<TemplateTemplateParmDecl>(D))
    return nullptr;

  // Local types referenced prior to definition may require instantiation.
  if (const CXXRecordDecl *RD = dyn_cast<CXXRecordDecl>(D))
    if (RD->isLocalClass())
      return nullptr;

  // Enumeration types referenced prior to definition may appear as a result of
  // error recovery.
  if (isa<EnumDecl>(D))
    return nullptr;

  // Materialized typedefs/type alias for implicit deduction guides may require
  // instantiation.
  if (isa<TypedefNameDecl>(D) &&
      isa<CXXDeductionGuideDecl>(D->getDeclContext()))
    return nullptr;

  // If we didn't find the decl, then we either have a sema bug, or we have a
  // forward reference to a label declaration.  Return null to indicate that
  // we have an uninstantiated label.
  assert(isa<LabelDecl>(D) && "declaration not instantiated in this scope");
  return nullptr;
}

void LocalInstantiationScope::InstantiatedLocal(const Decl *D, Decl *Inst) {
  D = getCanonicalParmVarDecl(D);
  llvm::PointerUnion<Decl *, DeclArgumentPack *> &Stored = LocalDecls[D];
  if (Stored.isNull()) {
#ifndef NDEBUG
    // It should not be present in any surrounding scope either.
    LocalInstantiationScope *Current = this;
    while (Current->CombineWithOuterScope && Current->Outer) {
      Current = Current->Outer;
      assert(!Current->LocalDecls.contains(D) &&
             "Instantiated local in inner and outer scopes");
    }
#endif
    Stored = Inst;
  } else if (DeclArgumentPack *Pack = dyn_cast<DeclArgumentPack *>(Stored)) {
    Pack->push_back(cast<ValueDecl>(Inst));
  } else {
    assert(cast<Decl *>(Stored) == Inst && "Already instantiated this local");
  }
}

void LocalInstantiationScope::InstantiatedLabel(const LabelDecl *D,
                                                LabelDecl *Inst) {
  LocalInstantiationScope *Scope = this;
  while (Scope->CombineWithOuterScope && Scope->Outer &&
         !Scope->InstantiatingLambdaOrBlock)
    Scope = Scope->Outer;
  Scope->InstantiatedLocal(D, Inst);
}

void LocalInstantiationScope::ReInstantiatedLocal(const Decl *D, Decl *Inst) {
  D = getCanonicalParmVarDecl(D);
  for (LocalInstantiationScope *Current = this; Current;
       Current = Current->CombineWithOuterScope ? Current->Outer : nullptr) {
    auto Found = Current->LocalDecls.find(D);
    if (Found == Current->LocalDecls.end())
      continue;
    assert(isa<Decl *>(Found->second) &&
           "cannot replace a local declaration pack");
    Found->second = Inst;
    return;
  }
  LocalDecls[D] = Inst;
}

void LocalInstantiationScope::ShadowLocal(const Decl *D, Decl *Inst) {
  LocalDecls[getCanonicalParmVarDecl(D)] = Inst;
}

void LocalInstantiationScope::ReInstantiatedLocalPack(
    const Decl *D, ArrayRef<ValueDecl *> Instantiations) {
  D = getCanonicalParmVarDecl(D);
  auto Replace = [&](LocalInstantiationScope *Scope) {
    DeclArgumentPack *Pack = new DeclArgumentPack(Instantiations);
    Scope->ArgumentPacks.push_back(Pack);
    Scope->LocalDecls[D] = Pack;
  };
  for (LocalInstantiationScope *Current = this; Current;
       Current = Current->CombineWithOuterScope ? Current->Outer : nullptr) {
    if (Current->LocalDecls.contains(D)) {
      Replace(Current);
      return;
    }
  }
  Replace(this);
}

void LocalInstantiationScope::InstantiatedLocalPackArg(const Decl *D,
                                                       VarDecl *Inst) {
  D = getCanonicalParmVarDecl(D);
  DeclArgumentPack *Pack = cast<DeclArgumentPack *>(LocalDecls[D]);
  Pack->push_back(Inst);
}

void LocalInstantiationScope::MakeInstantiatedLocalArgPack(const Decl *D) {
#ifndef NDEBUG
  // This should be the first time we've been told about this decl.
  for (LocalInstantiationScope *Current = this;
       Current && Current->CombineWithOuterScope; Current = Current->Outer)
    assert(!Current->LocalDecls.contains(D) &&
           "Creating local pack after instantiation of local");
#endif

  D = getCanonicalParmVarDecl(D);
  llvm::PointerUnion<Decl *, DeclArgumentPack *> &Stored = LocalDecls[D];
  DeclArgumentPack *Pack = new DeclArgumentPack;
  Stored = Pack;
  ArgumentPacks.push_back(Pack);
}

bool LocalInstantiationScope::isLocalPackExpansion(const Decl *D) {
  for (DeclArgumentPack *Pack : ArgumentPacks)
    if (llvm::is_contained(*Pack, D))
      return true;
  return false;
}

void LocalInstantiationScope::SetPartiallySubstitutedPack(NamedDecl *Pack,
                                          const TemplateArgument *ExplicitArgs,
                                                    unsigned NumExplicitArgs) {
  assert((!PartiallySubstitutedPack || PartiallySubstitutedPack == Pack) &&
         "Already have a partially-substituted pack");
  assert((!PartiallySubstitutedPack
          || NumArgsInPartiallySubstitutedPack == NumExplicitArgs) &&
         "Wrong number of arguments in partially-substituted pack");
  PartiallySubstitutedPack = Pack;
  ArgsInPartiallySubstitutedPack = ExplicitArgs;
  NumArgsInPartiallySubstitutedPack = NumExplicitArgs;
}

NamedDecl *LocalInstantiationScope::getPartiallySubstitutedPack(
                                         const TemplateArgument **ExplicitArgs,
                                              unsigned *NumExplicitArgs) const {
  if (ExplicitArgs)
    *ExplicitArgs = nullptr;
  if (NumExplicitArgs)
    *NumExplicitArgs = 0;

  for (const LocalInstantiationScope *Current = this; Current;
       Current = Current->Outer) {
    if (Current->PartiallySubstitutedPack) {
      if (ExplicitArgs)
        *ExplicitArgs = Current->ArgsInPartiallySubstitutedPack;
      if (NumExplicitArgs)
        *NumExplicitArgs = Current->NumArgsInPartiallySubstitutedPack;

      return Current->PartiallySubstitutedPack;
    }

    if (!Current->CombineWithOuterScope)
      break;
  }

  return nullptr;
}
