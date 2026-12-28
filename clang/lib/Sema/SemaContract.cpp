//===--- SemaContract.cpp - Semantic Analysis for Contracts ---------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file implements semantic analysis for contracts.
//
//===----------------------------------------------------------------------===//

#include "TreeTransform.h"
#include "TypeLocBuilder.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTDiagnostic.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/ASTStructuralEquivalence.h"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/CharUnits.h"
#include "clang/AST/ContractPredicateEquivalence.h"
#include "clang/AST/DeclObjC.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/EvaluatedExprVisitor.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprObjC.h"
#include "clang/AST/IgnoreExpr.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/StmtCXX.h"
#include "clang/AST/StmtObjC.h"
#include "clang/AST/TypeLoc.h"
#include "clang/AST/TypeOrdering.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Ownership.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/ScopeInfo.h"
#include "clang/Sema/SemaCUDA.h"
#include "clang/Sema/SemaInternal.h"
#include "clang/Sema/SemaObjC.h"
#include "clang/Sema/SemaOpenMP.h"
#include "clang/Sema/Template.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/DenseSet.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/STLForwardCompat.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringExtras.h"

using namespace clang;
using namespace sema;
using llvm::DenseMap;
using llvm::DenseSet;

class clang::SemaContractHelper {
public:
  static SmallVector<const Attr *>
  buildAttributesWithDummyNode(Sema &S, ParsedAttributes &Attrs,
                               SourceLocation Loc) {
    // We shouldn't end up actually emitting any diagnostics pointing an the
    // dummy node, but we need to have a valid source location for any
    // diagnostics. (Pray they don't call getEndLoc()), which will attempt to
    // read past the end of the buffer.

    ContractStmt Dummy(Stmt::EmptyShell(), ContractKind::Pre, false, 0);
    Dummy.KeywordLoc = Loc;
    SmallVector<const Attr *> Result;
    S.ProcessStmtAttributes(&Dummy, Attrs, Result);
    return Result;
  }
};

namespace {
template <class T> struct ValueRAII {
  ValueRAII(T &XDest, T const &Value, bool Enter = true) : Dest(&XDest) {
    if (Enter)
      push(Value);
  }

  ~ValueRAII() { pop(); }

  ValueRAII(ValueRAII const &) = delete;
  ValueRAII &operator=(ValueRAII const &) = delete;

  void push(T const &Value) {
    assert(!Entered);
    OldValue = *Dest;
    *Dest = Value;
    Entered = true;
  }

  void pop() {
    if (Entered)
      *Dest = OldValue;
    Entered = false;
  }

private:
  bool Entered = false;
  T *Dest;
  T OldValue;
};

template <class T> ValueRAII(T &, T const &) -> ValueRAII<T>;

} // namespace

namespace {

/// Substitute the 'auto' specifier or deduced template specialization type
/// specifier within a type for a given replacement type.
class RebuildAutoResultName : public TreeTransform<RebuildAutoResultName> {
  QualType Replacement;
  using inherited = TreeTransform<RebuildAutoResultName>;

public:
  RebuildAutoResultName(Sema &SemaRef, QualType Replacement)
      : TreeTransform<RebuildAutoResultName>(SemaRef),
        Replacement(Replacement) {}

  QualType TransformAutoType(TypeLocBuilder &TLB, AutoTypeLoc TL) {
    // If we're building the type pattern to deduce against, don't wrap the
    // substituted type in an AutoType. Certain template deduction rules
    // apply only when a template type parameter appears directly (and not if
    // the parameter is found through desugaring). For instance:
    //   auto &&lref = lvalue;
    // must transform into "rvalue reference to T" not "rvalue reference to
    // auto type deduced as T" in order for [temp.deduct.call]p3 to apply.
    //
    // FIXME: Is this still necessary?

    QualType Result = SemaRef.Context.getAutoType(
        Replacement, TL.getTypePtr()->getKeyword(), Replacement.isNull(), false,
        TL.getTypePtr()->getTypeConstraintConcept(),
        TL.getTypePtr()->getTypeConstraintArguments());
    auto NewTL = TLB.push<AutoTypeLoc>(Result);
    NewTL.copy(TL);
    return Result;
  }
};

} // namespace

ExprResult Sema::ActOnContractAssertCondition(Expr *Cond)  {
  assert(currentEvaluationContext().isContractAssertionContext() &&
         "Wrong context for statement");

  // A pack that the predicate names is expanded in the predicate, or by what
  // the predicate is in (a lambda, a do-expression that is itself expanded).
  // Where it is not, the declaration is ill-formed here, and not where it is
  // instantiated.
  if (Cond->containsUnexpandedParameterPack() &&
      DiagnoseUnexpandedParameterPack(Cond))
    return ExprError();

  // The predicate is a full-expression, whether or not it is dependent: a
  // temporary in it (the member access on a prvalue of the class being
  // defined, 'TS<T>{x}.a') is left needing cleanups otherwise, and the
  // contract was then wrapped, by ActOnFinishFullStmt, in a StmtExpr that was
  // taken for the ContractStmt.
  if (Cond->isTypeDependent())
    return MaybeCreateExprWithCleanups(Cond);

  ConditionResult Res = ActOnCondition(getCurScope(), Cond->getExprLoc(), Cond, Sema::ConditionKind::Boolean, /*MissingOK=*/false);
  if (Res.isInvalid())
    return ExprError();
  Cond = Res.get().second;
  assert(Cond);
  return Cond;
}

StmtResult Sema::BuildContractStmt(ContractKind CK, SourceLocation KeywordLoc,
                                   Expr *Cond, DeclStmt *RND,
                                   bool IsTerminating, Expr *Control,
                                   ArrayRef<const Attr *> Attrs,
                                   SourceLocation RParenLoc) {
  ContractStmt *CS = ContractStmt::Create(Context, CK, KeywordLoc, Cond, RND,
                                          IsTerminating, Control, Attrs);
  CS->setRParenLoc(RParenLoc);
  return CS;
}

StmtResult Sema::ActOnContractAssert(ContractKind CK, SourceLocation KeywordLoc,
                                     Expr *Cond, ResultNameDecl *RND,
                                     Expr *Control,
                                     ParsedAttributes &ContractAttrs,
                                     SourceLocation RParenLoc) {

  bool IsTerminating = false;
  if (Control) {
    if (Control->isTypeDependent() || Control->isValueDependent()) {
      Diag(Control->getExprLoc(), diag::err_contract_control_dependent);
      return StmtError();
    }

    const auto *DRE = dyn_cast<DeclRefExpr>(Control->IgnoreParenImpCasts());
    const auto *VD = DRE ? dyn_cast<VarDecl>(DRE->getDecl()) : nullptr;
    const auto *RT = VD ? VD->getType()->getAs<RecordType>() : nullptr;
    const RecordDecl *ControlType = RT ? RT->getDecl() : nullptr;
    auto IsNamedNamespace = [](const DeclContext *DC, StringRef Name) {
      const auto *ND = dyn_cast_or_null<NamespaceDecl>(DC);
      return ND && ND->getName() == Name;
    };
    bool IsLibraryEnforced =
        VD && VD->getName() == "enforced" && ControlType &&
        ControlType->getName() == "__enforced_t" &&
        IsNamedNamespace(VD->getDeclContext(), "__p4451") &&
        IsNamedNamespace(VD->getDeclContext()->getParent(), "controls") &&
        IsNamedNamespace(VD->getDeclContext()->getParent()->getParent(),
                         "contracts") &&
        IsNamedNamespace(
            VD->getDeclContext()->getParent()->getParent()->getParent(),
            "std") &&
        IsNamedNamespace(ControlType->getDeclContext(), "__p4451") &&
        IsNamedNamespace(ControlType->getDeclContext()->getParent(),
                         "controls") &&
        IsNamedNamespace(ControlType->getDeclContext()->getParent()->getParent(),
                         "contracts") &&
        IsNamedNamespace(ControlType->getDeclContext()->getParent()->getParent()->getParent(),
                         "std");
    if (!IsLibraryEnforced) {
      Diag(Control->getExprLoc(), diag::err_contract_control_invalid);
      return StmtError();
    }
    IsTerminating = true;
  }

  // The parser diagnoses malformed result bindings before finishing the
  // predicate. Do not construct a precondition with a postcondition-only node.
  if (RND && CK != ContractKind::Post)
    return StmtError();

  DeclStmt *RNDStmt = nullptr;
  if (RND) {
    StmtResult NewDeclStmt = ActOnDeclStmt(
        ConvertDeclToDeclGroup(RND), RND->getLocation(), RND->getLocation());

    // Declaring the result name cannot fail for a valid declaration; this only
    // guards against an already invalid one.
    if (NewDeclStmt.isInvalid())
      return StmtError();
    RNDStmt = NewDeclStmt.getAs<DeclStmt>();
  }

  StmtResult Res =
      BuildContractStmt(CK, KeywordLoc, Cond, RNDStmt,
                        IsTerminating, Control,
                        SemaContractHelper::buildAttributesWithDummyNode(
                            *this, ContractAttrs, KeywordLoc),
                        RParenLoc);

  if (Res.isInvalid())
    return StmtError();

  if (RND && RND->getType()->isUndeducedAutoType()) {
    return Res;
  }

  // The contract of a function-contract-specifier is a ContractStmt of the
  // sequence, not a statement: it cannot be wrapped (in a StmtExpr that holds
  // the cleanups of a full statement).
  if (CK != ContractKind::Assert)
    return Res;

  return ActOnFinishFullStmt(Res.get());
}

/// The type that stands for the type of a result name until the return type is
/// deduced: the placeholder \p T is (a deduced return type 'auto' or
/// 'decltype(auto)', with qualifiers, or a reference or a pointer to it:
/// 'auto &', 'const auto &', 'auto &&', 'auto *') made dependent, so that what
/// uses the result name is not analyzed for a type that it does not have yet.
/// Null when \p T holds no placeholder.
static QualType inventResultNamePlaceholder(ASTContext &Context, QualType T) {
  if (T->isUndeducedAutoType())
    return Context.getQualifiedType(
        Context.getAutoType(QualType(), AutoTypeKeyword::Auto, true, false,
                            TemplateName(), {}),
        T.getQualifiers());
  if (T->isLValueReferenceType() || T->isRValueReferenceType() ||
      T->isPointerType()) {
    QualType Inner = inventResultNamePlaceholder(Context, T->getPointeeType());
    if (Inner.isNull())
      return QualType();
    QualType Rebuilt = T->isLValueReferenceType()
                           ? Context.getLValueReferenceType(Inner)
                       : T->isRValueReferenceType()
                           ? Context.getRValueReferenceType(Inner)
                           : Context.getPointerType(Inner);
    return Context.getQualifiedType(Rebuilt, T.getQualifiers());
  }
  return QualType();
}

/// ActOnResultNameDeclarator - Called from Parser::ParseFunctionDeclarator()
/// to introduce parameters into function prototype scope.
ResultNameDecl *Sema::ActOnResultNameDeclarator(ContractKind CK, Scope *S,
                                                QualType RetType,
                                                SourceLocation IDLoc,
                                                IdentifierInfo *II,
                                                unsigned FunctionScopeDepth) {
  // assert(S && S->isContractAssertScope() && "Invalid scope for result name");
  assert(II && "ResultName requires an identifier");

  bool IsInvalid = false;

  if (RetType->isVoidType()) {
    // Adjust the type of the result name to be int so we can actually produce a
    // node.
    RetType = Context.IntTy;
    Diag(IDLoc, diag::err_void_result_name) << II;
    IsInvalid = true;
  }

  // If needed, invent a fake placeholder type to represent the result name.
  // This is needed when we encounter a deduced return type on a non-template
  // function. We'll replace this once we've completed the function definition
  // (which must be attached to this declaration).
  QualType InventedType;
  if (!RetType->isDependentType())
    InventedType = inventResultNamePlaceholder(Context, RetType);
  bool HasInventedPlaceholderTypes = !InventedType.isNull();
  if (HasInventedPlaceholderTypes)
    RetType = InventedType;
  auto *New = ResultNameDecl::Create(Context, CurContext, IDLoc, II, RetType,
                                     nullptr, HasInventedPlaceholderTypes, FunctionScopeDepth);

  // The result name of a void function was given another type to have a node
  // (above): it is invalid (it is diagnosed), so that what uses it is not
  // diagnosed again for a type that it does not have.
  if (IsInvalid)
    New->setInvalidDecl();

  // [basic.scope.contract]: only F's parameter scope and, for a lambda
  // declarator, its nearest lambda scope participate in this conflict.
  NamedDecl *Conflict = nullptr;
  if (S) {
    if (auto *FD = dyn_cast<FunctionDecl>(CurContext))
      for (auto *Param : FD->parameters())
        if (Param->getIdentifier() == II)
          Conflict = Param;
    for (Scope *P = S->getParent(); P; P = P->getParent()) {
      for (Decl *D : P->decls()) {
        auto *ND = dyn_cast<NamedDecl>(D);
        if (ND && ND->getIdentifier() == II && isa<ParmVarDecl>(ND))
          Conflict = ND;
      }
      if (P->getFlags() & Scope::LambdaScope) {
        if (auto *LSI = getCurLambda())
          for (const auto &Capture : LSI->Captures)
            if (Capture.isVariableCapture() &&
                Capture.getVariable()->getIdentifier() == II)
              Conflict = Capture.getVariable();
        break;
      }
      if (!P->isFunctionPrototypeScope() && !P->isTemplateParamScope())
        break;
    }
  }
  if (auto *LSI = getCurLambda(); S && LSI && LSI->CallOperator == CurContext)
    for (const auto &Capture : LSI->Captures)
      if (Capture.isVariableCapture() &&
          Capture.getVariable()->getIdentifier() == II)
        Conflict = Capture.getVariable();
  if (Conflict) {
    Diag(IDLoc, isa<ParmVarDecl>(Conflict)
                    ? diag::err_result_name_shadows_param
                    : diag::err_result_name_conflicts_capture) << II;
    Diag(Conflict->getLocation(), diag::note_previous_declaration);
    New->setInvalidDecl();
  }

  if (CK != ContractKind::Post) {
    assert(II && "ResultName requires an identifier");

    Diag(IDLoc, diag::err_result_name_not_allowed) << II;
    New->setInvalidDecl(true);
  }

  assert(!S || S->isContractAssertScope());

  // Add the parameter declaration into this scope. A result name that is made
  // for a contract that is rebuilt has no scope: it is not found by name (the
  // rebuilt code refers to it), and nothing would take it out of the chain of
  // the declarations that the name finds, where it would hide the declaration
  // of the same name that the function is in for the rest of the function.
  if (S) {
    S->AddDecl(New);
    IdResolver.AddDecl(New);
  }

  return New;
}

using ContractScopeRecord = Sema::ContractScopeRecord;

/// Whether the specifier of \p FD is one that was written on a declaration of
/// \p FD. The member of a class template is instantiated with the specifier of
/// the member of the template, shared with it until the specifier is
/// substituted at the first use; when that member is explicitly specialized,
/// the implicit instantiation is still the first declaration of the chain, and
/// is marked as an explicit specialization, with the specifier of the template
/// that has no effect on the specialization ([temp.expl.spec]p12). The
/// declaration context of that specifier cannot tell them apart: the
/// instantiation takes the specifier over (setContracts), so it is the one of
/// the instantiation that was made last.
static bool hasWrittenContracts(const FunctionDecl *FD) {
  ContractSpecifierDecl *CSD = FD->getContracts();
  if (!CSD)
    return false;
  if (const FunctionDecl *Pattern = FD->getInstantiatedFromMemberFunction())
    for (const FunctionDecl *Redecl : Pattern->redecls())
      if (Redecl->getContracts() == CSD)
        return false;
  return true;
}

bool Sema::CheckEquivalentContractSequence(FunctionDecl *OldDecl,
                                           FunctionDecl *NewDecl) {
  // If the new declaration doesn't contain any contracts, that's fine, they can
  // be omitted.
  if (!NewDecl->hasContracts())
    return false;

  // For explicit specializations, we need to find the first declaration of the
  // explicit specialization itself that has spelled contracts, not the implicit
  // instantiation that may be in the redeclaration chain. The implicit
  // instantiation won't have contracts per [temp.expl.spec]p12.
  FunctionDecl *OrigDecl = nullptr;
  if (NewDecl->getTemplateSpecializationKind() == TSK_ExplicitSpecialization) {
    // If OldDecl is not an explicit specialization, then NewDecl is the first
    // explicit specialization declaration - no previous contracts to compare.
    if (OldDecl->getTemplateSpecializationKind() != TSK_ExplicitSpecialization)
      return false;

    // Find the first explicit specialization declaration that has spelled
    // contracts. Skip the implicit instantiation, which has the contracts of
    // the template. The first declaration of an explicit specialization is the
    // first one that is written: the declaration that the specialization
    // replaces (the implicit instantiation, found by deduction or made with the
    // class that the member is of) is first in the chain, and has none. A
    // declaration that omits the specifier makes the specialization a function
    // without one ([dcl.contract.func]p3: the first declaration of a function
    // has the specifier that a later one has, or none).
    FunctionDecl *FirstWritten = nullptr;
    for (FunctionDecl *P = OldDecl->getMostRecentDecl(); P;
         P = P->getPreviousDecl()) {
      if (P == NewDecl)
        continue;
      if (P->getTemplateSpecializationKind() == TSK_ExplicitSpecialization &&
          hasWrittenContracts(P))
        OrigDecl = P;
      if (!P->isFirstDecl())
        FirstWritten = P;
    }
    if (!OrigDecl)
      OrigDecl = FirstWritten;
    // If there is no explicit specialization declaration before, NewDecl is the
    // first one - nothing to compare.
    if (!OrigDecl)
      return false;
  } else {
    OrigDecl = OldDecl->getCanonicalDecl();
  }

  // The contracts of the new declaration were malformed (diagnosed when they
  // were parsed): there is nothing to compare them with.
  if (NewDecl->getContracts()->isInvalidDecl()) {
    NewDecl->setInvalidDecl(true);
    return true;
  }
  if (OrigDecl->hasContracts() && OrigDecl->getContracts()->isInvalidDecl()) {
    NewDecl->getContracts()->setInvalidDecl(true);
    NewDecl->setInvalidDecl(true);
    return true;
  }
  ContractSpecifierDecl *OrigContractSpec = OrigDecl->getContracts();
  ContractSpecifierDecl *NewContractSpec = NewDecl->getContracts();
  ArrayRef<const ContractStmt *> OrigContracts, NewContracts;
  if (OrigContractSpec)
    OrigContracts = OrigContractSpec->contracts();

  NewContracts = NewContractSpec->contracts();

  if (OrigContractSpec && OrigContractSpec->isInvalidDecl()) {
    NewContractSpec->setInvalidDecl(true);
    NewDecl->setInvalidDecl(true);
    return true;
  }

  enum DifferenceKind {
    DK_None = -1,
    DK_OrigMissing,
    DK_NumContracts,
    DK_Kind,
    DK_ResultName,
    DK_Cond,
    DK_Control
  };
  unsigned ContractIndex = 0;

  // p2900 [basic.contract.func]
  // A declaration E of a function f that is not a first declaration shall have
  // either no function contract-specifier-seq or the same
  // function-contract-specifier-seq as any first declaration D reachable from
  // E.
  const DifferenceKind DK = [&] {
    // Contracts may be omitted from following declarations.
    if (NewContracts.empty())
      return DK_None;

    // ... But if they exist, they must be present on the original declaration.
    if (OrigContracts.empty())
      return DK_OrigMissing;

    if (OrigContracts.size() != NewContracts.size())
      return DK_NumContracts;

    // ... And if they exist on the original declaration, they must be the same.
    for (; ContractIndex < OrigContracts.size(); ++ContractIndex) {
      auto *OC = OrigContracts[ContractIndex];
      auto *NC = NewContracts[ContractIndex];

      if (OC->getContractKind() != NC->getContractKind())
        return DK_Kind;
      if (OC->isTerminating() != NC->isTerminating())
        return DK_Control;
      if (OC->hasResultName() != NC->hasResultName())
        return DK_ResultName;
      if (!hasSameContractPredicate(Context, OC->getCond(), NC->getCond()))
        return DK_Cond;
    }
    return DK_None;
  }();

  // Nothing to diagnose.
  if (DK == DK_None)
    return false;

  NewContractSpec->setInvalidDecl(true);

  assert(!NewContracts.empty() && "Cannot diagnose empty contract sequence");
  SourceRange NewContractRange = SourceRange(
      NewContracts.front()->getBeginLoc(), NewContracts.back()->getEndLoc());
  SourceRange OrigContractRange =
      OrigContracts.empty()
          ? SourceRange(OrigDecl->getEndLoc(), OrigDecl->getEndLoc())
          : SourceRange(OrigContracts.front()->getBeginLoc(),
                        OrigContracts.back()->getEndLoc());

  // Otherwise, we're producing a diagnostic.
  Diag(NewDecl->getLocation(), diag::err_function_different_contract_seq)
      << isa<CXXMethodDecl>(NewDecl) << NewContractRange;

  if (DK == DK_NumContracts || DK == DK_OrigMissing) {
    int PluralSelect =
        OrigContracts.empty() + (OrigContracts.size() < NewContracts.size());
    Diag(OrigDecl->getLocation(), diag::note_contract_spec_seq_arity_mismatch)
        << PluralSelect << OrigContracts.size() << NewContracts.size()
        << OrigContractRange;
    return true;
  }

  auto *OC = OrigContracts[ContractIndex];
  auto *NC = NewContracts[ContractIndex];

  auto GetRangeForNote = [&](const ContractStmt *CS) {
    switch (DK) {
    case DK_Kind:
      return SourceRange(CS->getBeginLoc(), CS->getBeginLoc());
    case DK_Control:
      return SourceRange(CS->getBeginLoc(), CS->getBeginLoc());
    case DK_ResultName:
      return CS->hasResultName() ? CS->getResultName()->getSourceRange()
                                 : CS->getCond()->getSourceRange();
    case DK_Cond:
      return CS->getCond()->getSourceRange();
    case DK_OrigMissing:
    case DK_NumContracts:
    case DK_None:
      llvm_unreachable("unhandled enum value");
    }
    llvm_unreachable("unhandled enum value");
  };

  Diag(NC->getBeginLoc(), diag::note_mismatched_contract)
      << GetRangeForNote(NC);
  Diag(OC->getBeginLoc(), diag::note_previous_contracts)
      << DK << (int)OC->getContractKind() << OC->hasResultName()
      << GetRangeForNote(OC);

  return true;
}

namespace {
/// A checker which white-lists certain expressions whose conversion
/// to or from retainable type would otherwise be forbidden in ARC.
struct ParamReferenceChecker : RecursiveASTVisitor<ParamReferenceChecker> {
  typedef RecursiveASTVisitor<ParamReferenceChecker> super;

private:
  Sema &Actions;
  const FunctionDecl *FD;

public:
  ContractStmt *CurrentContract = nullptr;
  ContractSpecifierDecl *CSD = nullptr;

public:
  ParamReferenceChecker(Sema &S, const FunctionDecl *FD)
      : Actions(S), FD(FD), CSD(FD->getContracts()) {
    assert(CSD);
  }

  bool TraverseContractStmt(ContractStmt *CS) {
    ValueRAII<ContractStmt *> SetCurrent(CurrentContract, CS,
                                         CurrentContract == nullptr);
    if (CS->getCond())
      TraverseStmt(CS->getCond());
    return true;
  }

  enum DiagSelector {
    DS_None = -1,
    DS_Array = 0,
    DS_Function = 1,
    DS_NotConst = 2,
    DS_Coroutine = 3
  };

  DiagSelector classifyDiagnosableParmVar(const ParmVarDecl *PVD,
                                          const DeclRefExpr *Usage) const {
    // We only care about parameter's for the function with the contracts we're
    // evaluating. Ensure this parameter belongs to that function.
    if (![&] {
          if (PVD->getFunctionScopeIndex() < FD->getNumParams())
            return FD->getParamDecl(PVD->getFunctionScopeIndex()) == PVD;
          return false;
        }())
      return DS_None;

    // We'll diagnose this when it's non-dependent
    if (PVD->getType()->isDependentType())
      return DS_None;

    // Skip diagnosing this parameter if we've already done it.
    if (DiagnosedDecls.count(PVD))
      return DS_None;

    // [dcl.contract.func] p2900r8 --
    //   If a  postcondition  odr-uses ([basic.def.odr]) a non-reference
    //   parameter...
    if (PVD->getType()->isReferenceType() || Usage->isNonOdrUse())
      return DS_None;

    // [dcl.fct.def.coroutine] removes top-level cv-qualifiers from the
    // parameter declarations of the definition. Thus even a written const
    // parameter cannot satisfy [dcl.contract.func] after an odr-use in a post.
    if (Actions.getCurFunction() && Actions.getCurFunction()->isCoroutine() &&
        Actions.CurContext == FD)
      return DS_Coroutine;

    QualType PVDType = PVD->getOriginalType();

    // that parameter shall not have an array type...
    if (PVDType->isArrayType() || PVDType->isArrayParameterType())
      return DS_Array;
    assert(!PVD->getOriginalType()->isArrayType());

    // or function type...
    if (PVDType->isFunctionType())
      return DS_Function;

    // ...and that parameter shall be declared const
    if (!PVD->getType().isConstQualified())
      return DS_NotConst;

    return DS_None;
  }

  bool VisitDeclRefExpr(DeclRefExpr *E) {
    assert(CurrentContract && "No current contract to use in diagnostics?");

    // [dcl.contract.func] p2900r8 --
    //   If a  postcondition  odr-uses ([basic.def.odr]) a non-reference
    //   parameter, ... that parameter shall be declared const and shall not
    //   have array or function type. [ Note: This requirement applies even to
    //   declarations that do not specify the postcondition-specifier.]
    auto *PVD = dyn_cast_or_null<ParmVarDecl>(E->getDecl());
    if (!PVD || PVD->getType()->isDependentType() || DiagnosedDecls.count(PVD))
      return true;

    if (DiagSelector DiagSelect = classifyDiagnosableParmVar(PVD, E);
        DiagSelect != DS_None) {
      DiagnosedDecls.insert(PVD);
      CSD->setInvalidDecl(true);

      Actions.Diag(E->getLocation(),
                   diag::err_contract_postcondition_parameter_type_invalid)
          << PVD->getIdentifier() << DiagSelect
          << CurrentContract->getSourceRange();
      Actions.Diag(PVD->getTypeSpecStartLoc(), diag::note_parameter_type)
          << (DiagSelect == DS_NotConst ? PVD->getType()
                                        : PVD->getOriginalType())
          << PVD->getSourceRange();
    }

    return true;
  }

private:
  DenseSet<ParmVarDecl *> DiagnosedDecls;
};

} // namespace

static void diagnoseParamTypes(Sema &S, FunctionDecl *FD,
                               ContractSpecifierDecl *CSD) {

  // Check for post-conditions that reference non-const parameters.
  ParamReferenceChecker Checker(S, FD);
  for (auto *CS : CSD->postconditions()) {
    Checker.TraverseContractStmt(CS);
  }
}

void Sema::CheckFunctionContracts(FunctionDecl *FD, bool IsDefinition, bool IsInstantiation) {
  assert(FD && FD->hasContracts());

  // [dcl.contract.func]: a virtual function, a deleted function or a function
  // defaulted on its first declaration shall not have a
  // function-contract-specifier-seq (the prohibition of virtual functions is
  // removed by P3097R3 in C++29: a virtual call evaluates the assertions of
  // the statically chosen function and of the final overrider, [expr.call]).
  const auto *Method = dyn_cast<CXXMethodDecl>(FD);
  bool IsVirtual =
      Method && Method->isVirtual() && !getLangOpts().CPlusPlus29;
  if (!FD->isInvalidDecl() &&
      (FD->isDeletedAsWritten() ||
       (FD->isExplicitlyDefaulted() && !FD->getPreviousDecl()) || IsVirtual)) {
    Diag(FD->getContracts()->getLocation(),
         diag::err_contract_on_deleted_or_defaulted_function)
        << (FD->isDeletedAsWritten() ? 0u : IsVirtual ? 2u : 1u);
    FD->setInvalidDecl();
    return;
  }
  diagnoseParamTypes(*this, FD, FD->getContracts());
}

void Sema::InstantiateContractSpecifier(
    SourceLocation PointOfInstantiation, FunctionDecl *Instantiation,
    const FunctionDecl *Pattern,
    const MultiLevelTemplateArgumentList &TemplateArgs) {

  ContractSpecifierDecl *PatternCSD = Pattern->getContracts();
  if (!PatternCSD)
    return;
  // A pattern that is invalid (a contract that did not parse, or, for the call
  // operator of a generic lambda, one that did not instantiate with the
  // function that holds the lambda) may have no contract left: the
  // instantiation is as invalid as it is.
  bool IsInvalid = PatternCSD->isInvalidDecl();

  auto *Method = const_cast<CXXMethodDecl *>(
      dyn_cast_if_present<CXXMethodDecl>(Instantiation));

  Sema::ContextRAII SavedContext(*this, Instantiation);
  Sema::CXXThisScopeRAII ThisxScope(
      SemaRef, Method ? Method->getParent() : nullptr,
      Method ? Method->getMethodQualifiers().withConst() : Qualifiers{},
      Method != nullptr);

  LocalInstantiationScope Scope(*this, true);

  SmallVector<ContractStmt *> NewContracts;
  {
    // As when the contract specifier is parsed (ParseLexedFunctionContracts),
    // substitute it in a function scope of its own. PushContractScope records
    // the contract on the innermost function scope: without one of our own,
    // a callee whose contract is instantiated from this contract (through a
    // MarkFunctionReferenced) would find that scope already in a contract,
    // and a lambda in the contract would be the outermost function scope, which
    // the capture machinery does not expect (it pairs every function and lambda
    // declaration context with a function scope).
    //
    // The call operator of a lambda is the exception: its contract can name
    // the captures of the lambda, and what captures is a lambda scope that
    // knows them, not a plain function scope. The specialization of a generic
    // lambda is instantiated in the lambda scope of its definition, which is
    // still the innermost one (it was pushed by ActOnStartOfFunctionDef); one
    // that is instantiated on its own, from the point of use of its
    // declaration, needs a lambda scope pushed for it.
    std::optional<Sema::LambdaScopeForCallOperatorInstantiationRAII>
        LambdaScope;
    std::optional<Sema::FunctionScopeRAII> PopFunctionScope;
    if (isLambdaCallOperator(Instantiation)) {
      auto *CurLSI =
          dyn_cast_if_present<sema::LambdaScopeInfo>(getCurFunction());
      if (!CurLSI || CurLSI->CallOperator != Instantiation)
        LambdaScope.emplace(*this, Instantiation, TemplateArgs, Scope,
                            /*ShouldAddDeclsFromParentScope=*/false);
    } else {
      PopFunctionScope.emplace(*this);
      PushFunctionScope();
    }

    for (auto *CS : PatternCSD->contracts()) {
      StmtResult NewStmt = SubstStmt(CS, TemplateArgs);
      if (NewStmt.isInvalid())
        IsInvalid = true;
      else
        NewContracts.push_back(NewStmt.getAs<ContractStmt>());
    }
  }

  ContractSpecifierDecl *NewCSD = BuildContractSpecifierDecl(
      NewContracts, Instantiation, PatternCSD->getLocation(), IsInvalid);
  assert(NewCSD);

  Instantiation->setContracts(NewCSD);
  if (!Instantiation->isDependentContext())
    CheckFunctionContracts(Instantiation, /*IsDefinition=*/false, /*IsInstantiation=*/true);
}

ContractSpecifierDecl *
Sema::BuildContractSpecifierDecl(ArrayRef<ContractStmt *> Contracts,
                                 DeclContext *DC, SourceLocation Loc,
                                 bool IsInvalid) {
  ContractSpecifierDecl *CSD =
      ContractSpecifierDecl::Create(Context, DC, Loc, Contracts, IsInvalid);
  return CSD;
}

/// ActOnFinishContractSpecifierSequence - This is called after a
/// contract-specifier-seq has been parsed.
///
/// It's primary job is to set the canonical result name decl for each result
/// name.
ContractSpecifierDecl *
Sema::ActOnFinishContractSpecifierSequence(ArrayRef<ContractStmt *> Contracts,
                                           SourceLocation Loc, bool IsInvalid) {
  assert((!Contracts.empty() || IsInvalid) && "Expected at least one contract");

  return BuildContractSpecifierDecl(Contracts, CurContext, Loc, IsInvalid);
}

void Sema::ActOnContractsOnFinishFunctionDecl(FunctionDecl *D,
                                              bool IsDefinition) {

  FunctionDecl *FD;
  if (FunctionTemplateDecl *FunTmpl = dyn_cast<FunctionTemplateDecl>(D))
    FD = FunTmpl->getTemplatedDecl();
  else
    FD = D;

  // [temp.expl.spec]p12
  // ... and function-contract-specifier appearing in the declaration of a
  // template have no effect on an explicit specialization of
  // that template.
  const bool IsTemplateSpecialization = FD->getTemplateSpecializationKind() == TSK_ExplicitSpecialization;

  // The declaration whose specifier a redeclaration that omits it has
  // ([dcl.contract.func]p3-4): the first declaration. The first declaration of
  // an explicit specialization is not the declaration of the template, nor the
  // implicit instantiation that the explicit specialization replaces and is
  // chained to as its first declaration (the specifier of the template has no
  // effect on the explicit specialization, [temp.expl.spec]p12, and that
  // declaration has none): it is the first explicit specialization declaration
  // that has a specifier.
  FunctionDecl *ContractSource = FD->getFirstDecl();
  if (IsTemplateSpecialization) {
    ContractSource = nullptr;
    for (FunctionDecl *P = FD->getPreviousDecl(); P; P = P->getPreviousDecl())
      if (P->getTemplateSpecializationKind() == TSK_ExplicitSpecialization &&
          hasWrittenContracts(P))
        ContractSource = P;
  }

  // If the new declaration/definition doesn't have contracts, and there is no
  // declaration whose contracts it has, then there's nothing to do.

  if (!FD->hasContracts() && !(ContractSource && ContractSource->hasContracts())) {
    return;
  }



  // If a redeclaration omits the contracts, rebind them to its parameters.
  // This also checks the postcondition const-parameter rule on declarations
  // without a definition.
  //
  // For function templates, we'll create a copy when we instantiate the definition.
  if (ContractSource && ContractSource->hasContracts() && !FD->hasContracts() &&
      !FD->isTemplateInstantiation()) {
    // Note: This case is mutually exclusive with the NonDependentPlaceholders
    // case, since we can't have a placeholder return type on a declaration that
    // isn't a definition.

    // A redeclaration without contract specifiers takes the ones of the first
    // declaration, rebuilt for this declaration (its parameters are other
    // declarations).

    ContractSpecifierDecl *NewCSD = RebuildContractSpecifierForDecl(ContractSource, FD);
    NewCSD->setOwningFunction(FD);
    FD->setContracts(NewCSD);
  }

  if (!FD->hasContracts())
    return;

  assert(FD->hasContracts());

  ContractSpecifierDecl *CSD = FD->getContracts();

  if (!D->isTemplateInstantiation()) {
    // Note: IsInstantiation here means whether we're calling during the instantiation of the contract specifier,
    // rather than whether the FD declares a function instantiation.
    CheckFunctionContracts(FD, IsDefinition, /*IsInstantiation=*/false);
  }

  // When the declared return type of a non-templated function contains a
  // placeholder type, a postcondition-specifier with a result-name-introducer
  // shall be present only on a definition.
  if (CSD->hasInventedPlaceholdersTypes() && !FD->isTemplateInstantiation() &&
      !FD->isTemplated()) {
    if (!IsDefinition && !FD->isThisDeclarationADefinition()) {
      Diag(CSD->getCanonicalResultName()->getLocation(),
           diag::err_auto_result_name_on_non_def_decl)
          << CSD->getCanonicalResultName();
      Diag(FD->getReturnTypeSourceRange().getBegin(),
           diag::note_function_return_type)
          << FD->getReturnTypeSourceRange();
      for (auto *RND : CSD->result_names())
        RND->setInvalidDecl(true);
    }
  }
}

namespace {

// There's got to be a better way to do this.
struct RebuildFunctionContracts
    : public TreeTransform<RebuildFunctionContracts> {

  using Inherited = TreeTransform<RebuildFunctionContracts>;
  bool IsAlwaysRebuild = false;
  bool AlwaysRebuild() const { return IsAlwaysRebuild; }

  /// The predicate is a copy of the one that was parsed, for what is
  /// substituted in it as well (the initializer of a variable that a lambda
  /// declares).
  Sema::CaseCodeDiagnosticsScope Copy;

  RebuildFunctionContracts(Sema &S, bool Rebuild = false)
      : TreeTransform<RebuildFunctionContracts>(S), IsAlwaysRebuild(Rebuild),
        Copy(S, Sema::CaseCodeDiagnosticsScope::Copy) {}

  /// The variables that the predicate declares (the variable of a
  /// do-expression, a pattern variable of a match, a local of a lambda) are
  /// declared again for the contract that is rebuilt: the base transformation
  /// keeps the declaration it is given, and the rebuilt predicate would name a
  /// variable that is declared in the context of the first declaration (or of
  /// the lambda that was rebuilt), with the type that it was parsed with (a
  /// pattern variable whose type is a placeholder was parsed with the result
  /// that was not known). The caller holds the local instantiation scope that
  /// names the entities that the declarations of the predicate refer to.
  ///
  /// A static_assert of a lambda that was not checked when it was parsed (the
  /// lambda copies a result that had no type yet, so it was not complete) is
  /// checked now, and not kept as it is.
  Decl *TransformDefinition(SourceLocation Loc, Decl *D) {
    auto *Var = dyn_cast<VarDecl>(D);
    bool IsStaticAssert = isa<StaticAssertDecl>(D);
    // A class, an enumeration or an alias that a lambda that is a template (a
    // generic one) declares in its body belongs to the call operator that it
    // is declared in: the rebuilt lambda has a call operator of its own, and a
    // member of the class that is named in it (a member access on an object of
    // the class) is looked up in a class that is a dependent context that the
    // rebuilt call operator is not the current instantiation of. And one that
    // is declared while the type of the result is not known can be made of it
    // ('struct L { decltype(r) v; };'), in any function.
    //
    // (A type that depends on nothing is kept: the function that it is in is
    // not a template, and what names a member of it names the one that was
    // parsed.)
    bool IsLocalType = isa<TagDecl, TypedefNameDecl>(D) &&
                       D->getDeclContext()->isFunctionOrMethod() &&
                       (D->getDeclContext()->isDependentContext() ||
                        isTypeToBeMade(D) || namesTypeMadeAgain(D));
    if (!IsStaticAssert && !IsLocalType &&
        (!Var || isa<ParmVarDecl, ImplicitParamDecl>(Var) ||
         !Var->isLocalVarDecl()))
      return Inherited::TransformDefinition(Loc, D);
    if (!getSema().CurrentInstantiationScope)
      return Inherited::TransformDefinition(Loc, D);
    if (Decl *Known = getDerived().TransformDecl(Loc, D); Known != D)
      return Known;

    MultiLevelTemplateArgumentList NoArgs;
    Sema::CodeSynthesisContext Synthesis;
    Synthesis.Kind = Sema::CodeSynthesisContext::PatternMatchingExpansion;
    Synthesis.PointOfInstantiation = Loc;
    Synthesis.Entity = cast<Decl>(getSema().CurContext);
    Sema::ScopedCodeSynthesisContext SynthesisContext(getSema(), Synthesis);
    Decl *New = getSema().SubstDecl(D, getSema().CurContext, NoArgs);
    if (!New)
      return nullptr;
    getDerived().transformedLocalDecl(D, {New});
    if (IsLocalType)
      transformedMembers(D, New);
    // The names that a structured binding declares are the ones that the
    // predicate refers to, in a lambda body that is rebuilt as well: they are
    // declared again with the structure.
    if (auto *OldDecomposition = dyn_cast<DecompositionDecl>(D))
      if (auto *NewDecomposition = dyn_cast<DecompositionDecl>(New))
        transformedBindings(OldDecomposition, NewDecomposition);
    return New;
  }

  /// Whether the class, the enumeration or the alias \p D names a type of the
  /// predicate that was made again for the contract: the closure type of a
  /// lambda ('auto l = [] { ... }; using L = decltype(l);'), or a class
  /// template with such an argument.
  bool namesTypeMadeAgain(Decl *D) {
    struct Finder : DynamicRecursiveASTVisitor {
      RebuildFunctionContracts &Rebuild;
      bool Found = false;
      explicit Finder(RebuildFunctionContracts &Rebuild) : Rebuild(Rebuild) {}
      void check(QualType T) {
        if (!T.isNull() && !Found)
          TraverseType(T.getCanonicalType());
      }
      bool VisitTagType(TagType *T) override {
        // (The type of a variable that the predicate declares is made by the
        // substitution of the variable, which the scope has.)
        TagDecl *Tag = T->getDecl();
        auto *Known =
            Rebuild.getSema()
                .CurrentInstantiationScope->getInstantiationOfIfExists(Tag);
        Found |= (Known && Known->dyn_cast<Decl *>() != Tag) ||
                 Rebuild.TransformDecl(Tag->getLocation(), Tag) != Tag;
        return !Found;
      }
      bool VisitTypeLoc(TypeLoc TL) override {
        check(TL.getType());
        return !Found;
      }
      bool VisitExpr(Expr *E) override {
        check(E->getType());
        return !Found;
      }
    } Names(*this);
    Names.TraverseDecl(D);
    return Names.Found;
  }

  /// Whether the type that \p D declares is made of the result whose type was
  /// not known when the predicate was parsed.
  bool isTypeToBeMade(const Decl *D) {
    if (const auto *Tag = dyn_cast<TagDecl>(D))
      return Tag->dependsOnPattern();
    QualType T = cast<TypedefNameDecl>(D)->getUnderlyingType();
    return T->isInstantiationDependentType() || T->isUndeducedType() ||
           T->getContainedDeducedType();
  }

  /// The variable of a handler is declared again with the handler.
  VarDecl *RebuildExceptionDecl(VarDecl *ExceptionDecl,
                                TypeSourceInfo *Declarator,
                                SourceLocation StartLoc, SourceLocation IdLoc,
                                IdentifierInfo *Id) {
    VarDecl *New = Inherited::RebuildExceptionDecl(ExceptionDecl, Declarator,
                                                   StartLoc, IdLoc, Id);
    if (New)
      getDerived().transformedLocalDecl(ExceptionDecl, {New});
    return New;
  }

  /// The members of a class, and the enumerators of an enumeration, that is
  /// declared again: a use of one names the one of the new declaration (a class
  /// that is instantiated has them in the order it is written, and the ones
  /// that are declared by the compiler apart).
  void transformedMembers(Decl *Old, Decl *New) {
    auto *OldContext = dyn_cast<DeclContext>(Old);
    auto *NewContext = dyn_cast<DeclContext>(New);
    if (!OldContext || !NewContext || !isa<TagDecl>(Old))
      return;
    // (The object of an anonymous union, the names that the class has from it,
    // and the names that a using-declaration introduces are not written, and
    // are declared where the union and the using-declaration are.)
    auto Written = [](Decl *Member) {
      return (!Member->isImplicit() ||
              isa<FieldDecl, IndirectFieldDecl, UsingShadowDecl>(Member)) &&
             !isa<AccessSpecDecl>(Member) && !isa<FriendDecl>(Member);
    };
    auto OldMember = OldContext->decls_begin(), OldEnd = OldContext->decls_end();
    auto NewMember = NewContext->decls_begin(), NewEnd = NewContext->decls_end();
    while (true) {
      while (OldMember != OldEnd && !Written(*OldMember))
        ++OldMember;
      while (NewMember != NewEnd && !Written(*NewMember))
        ++NewMember;
      if (OldMember == OldEnd || NewMember == NewEnd)
        return;
      if ((*OldMember)->getKind() != (*NewMember)->getKind())
        return;
      getDerived().transformedLocalDecl(*OldMember, {*NewMember});
      transformedMembers(*OldMember, *NewMember);
      ++OldMember;
      ++NewMember;
    }
  }

  /// The bindings of a structured binding declaration that is declared again,
  /// the ones that a binding that is a nested declaration and a pack ('auto
  /// [...xs]': one for each of the elements of the pack) declare as well.
  void transformedBindings(DecompositionDecl *Old, DecompositionDecl *New) {
    for (auto [OldBinding, NewBinding] :
         llvm::zip(Old->bindings(), New->bindings())) {
      getDerived().transformedLocalDecl(OldBinding, {NewBinding});
      if (OldBinding->isParameterPack() && OldBinding->getBinding() &&
          NewBinding->getBinding()) {
        ArrayRef<BindingDecl *> OldElements = OldBinding->getBindingPackDecls();
        ArrayRef<BindingDecl *> NewElements = NewBinding->getBindingPackDecls();
        if (OldElements.size() == NewElements.size())
          for (auto [OldElement, NewElement] :
               llvm::zip(OldElements, NewElements))
            getDerived().transformedLocalDecl(OldElement, {NewElement});
      }
      if (DecompositionDecl *OldNested = OldBinding->getNestedDecomposition())
        if (DecompositionDecl *NewNested = NewBinding->getNestedDecomposition())
          transformedBindings(OldNested, NewNested);
    }
  }

  /// A parameter of the call operator of a lambda-expression of the predicate
  /// is one of the context that the new call operator is made in, for the rest
  /// of the declarator of the lambda ('[&](int y) -> decltype(y) { ... }'). The
  /// base transformation keeps the parameter that it does not change, and
  /// declares the one that it changes in the context of the parameter that it
  /// is made from: a use of it in the trailing return type named a parameter
  /// of the lambda that was parsed, which none of the contexts of the use
  /// encloses, and the walk of the capture of it looked for that context in the
  /// scopes of the lambdas, past the outermost one.
  ParmVarDecl *TransformFunctionTypeParam(ParmVarDecl *OldParm,
                                          int IndexAdjustment,
                                          UnsignedOrNone NumExpansions,
                                          bool ExpectParameterPack) {
    ParmVarDecl *New = Inherited::TransformFunctionTypeParam(
        OldParm, IndexAdjustment, NumExpansions, ExpectParameterPack);
    if (!New || !isLambdaCallOperator(getSema().CurContext))
      return New;
    if (New != OldParm) {
      New->setOwningFunction(getSema().CurContext);
      return New;
    }
    ParmVarDecl *Copy = ParmVarDecl::Create(
        getSema().Context, getSema().CurContext, OldParm->getInnerLocStart(),
        OldParm->getLocation(), OldParm->getIdentifier(), OldParm->getType(),
        OldParm->getTypeSourceInfo(), OldParm->getStorageClass(),
        /*DefArg=*/nullptr);
    Copy->setScopeInfo(OldParm->getFunctionScopeDepth(),
                       OldParm->getFunctionScopeIndex());
    if (OldParm->hasUninstantiatedDefaultArg())
      Copy->setUninstantiatedDefaultArg(OldParm->getUninstantiatedDefaultArg());
    else if (OldParm->hasDefaultArg())
      Copy->setDefaultArg(OldParm->getDefaultArg());
    if (OldParm->hasAttrs())
      Copy->setAttrs(OldParm->getAttrs());
    getDerived().transformedLocalDecl(OldParm, {Copy});
    return Copy;
  }

  /// The call operator that a lambda-expression is made again with has the
  /// constexpr specifier of the old one, which is also what was inferred for a
  /// lambda that is complete (a closure type that is not dependent): the
  /// lambda that is made in a function that is a template (the declaration of
  /// a function that repeats the specifier of the first declaration of it, in
  /// the body of a template or as a friend) is told from the written one by
  /// the keyword only, as the one that is parsed there is (the inference is
  /// for a closure type that is not dependent). The keyword of a lambda that
  /// does not capture is what the function that it converts to has (see
  /// ODRHash::AddFunctionSpecifiers).
  ExprResult TransformLambdaExpr(LambdaExpr *E) {
    ExprResult Result = Inherited::TransformLambdaExpr(E);
    auto *New = dyn_cast_if_present<LambdaExpr>(Result.get());
    if (!New || !New->getLambdaClass()->isDependentContext() ||
        E->getLambdaClass()->isDependentContext())
      return Result;
    CXXMethodDecl *NewCall = New->getCallOperator();
    if (NewCall &&
        NewCall->getConstexprKind() == ConstexprSpecKind::Constexpr) {
      const CXXMethodDecl *Invoker =
          E->getLambdaClass()->getLambdaStaticInvoker();
      if (!Invoker || !Invoker->isConstexpr())
        NewCall->setConstexprKind(ConstexprSpecKind::Unspecified);
    }
    return Result;
  }

  /// What is transformed is also what the declarations of the predicate that
  /// are declared by substitution (above) refer to.
  void transformedLocalDecl(Decl *Old, ArrayRef<Decl *> New) {
    Inherited::transformedLocalDecl(Old, New);
    if (getSema().CurrentInstantiationScope && New.size() == 1)
      getSema().CurrentInstantiationScope->InstantiatedLocal(Old, New.front());
  }

  /// A fold expression or an expansion in the predicate that names a pack of
  /// structured bindings that the predicate declares ('[&] { auto [...xs] = r;
  /// return (xs + ... + 0) > 0; }()' in a postcondition whose result type is
  /// deduced) is left as it was written when the declaration is made again
  /// with the type of the result: the size of the pack is known now, and the
  /// elements are the ones that the new declaration has, as they are for the
  /// substitution of a template.
  bool TryExpandParameterPacks(SourceLocation EllipsisLoc,
                               SourceRange PatternRange,
                               ArrayRef<UnexpandedParameterPack> Unexpanded,
                               bool FailOnPackProducingTemplates,
                               bool &ShouldExpand, bool &RetainExpansion,
                               UnsignedOrNone &NumExpansions) {
    ShouldExpand = false;
    RetainExpansion = false;
    std::optional<unsigned> Size;
    for (const UnexpandedParameterPack &Pack : Unexpanded) {
      auto *Old = dyn_cast_if_present<BindingDecl>(
          Pack.first.dyn_cast<NamedDecl *>());
      auto *New = Old ? dyn_cast_or_null<BindingDecl>(
                            getDerived().TransformDecl(EllipsisLoc, Old))
                      : nullptr;
      auto *Elements =
          New ? dyn_cast_if_present<FunctionParmPackExpr>(New->getBinding())
              : nullptr;
      if (!Elements || (Size && *Size != Elements->getNumExpansions()))
        return false;
      Size = Elements->getNumExpansions();
    }
    if (!Size)
      return false;
    ShouldExpand = true;
    NumExpansions = *Size;
    return false;
  }

  bool transformsArgumentsBeforeCallee(const CallExpr *E) {
    return callsSpecializationForLocalType(E);
  }

  /// A use of a pack of structured bindings in an expansion that is expanded
  /// names the element at the position.
  ///
  /// The predicate can name a specialization for the closure type of a lambda
  /// that it has ('pre(std::ranges::all_of(v, [](int x) { return x > 0; }))'):
  /// the lambda that is made again has a closure type of its own, and the
  /// specialization that it is passed to is the one for that type.
  Decl *TransformDecl(SourceLocation Loc, Decl *D) {
    Decl *New = Inherited::TransformDecl(Loc, D);
    if (New && New == D)
      New = getDeclInCopyOfCode(getSema(), Loc, D);
    if (auto *BD = dyn_cast_or_null<BindingDecl>(New);
        BD && BD->isParameterPack() && getSema().ArgPackSubstIndex &&
        isa_and_nonnull<FunctionParmPackExpr>(BD->getBinding())) {
      ArrayRef<BindingDecl *> Elements = BD->getBindingPackDecls();
      if (*getSema().ArgPackSubstIndex < Elements.size())
        return Elements[*getSema().ArgPackSubstIndex];
    }
    return New;
  }
};

} // namespace

/// Rebuild the contract specifier written on one declaration in the context of
/// the definition. This rebinds parameters and result names as needed.
ContractSpecifierDecl *
Sema::RebuildContractSpecifierForDecl(FunctionDecl *First, FunctionDecl *Def) {

  assert(Def->getContracts() == First->getContracts() || !Def->hasContracts());
  Def->setContracts(nullptr);
  Sema::ContextRAII SavedContext(*this, Def);
  // A declaration of the function that a block makes ('int f(int);' in the
  // body of another function) is a declaration of it as well, and the scope of
  // that function is the one that is current: the contract is rebuilt in a
  // function scope of its own, on top of it, as it is made in one wherever it
  // is (see InstantiateContractSpecifier).
  FunctionScopeRAII SavedFunctionContext(*this);
  PushFunctionScope();

  std::optional<Sema::CXXThisScopeRAII> ThisScope;
  if (auto *CXXMethod = dyn_cast<CXXMethodDecl>(Def)) {
    Qualifiers MethodQuals = CXXMethod->getMethodQualifiers();
    MethodQuals.addConst();
    ThisScope.emplace(*this, CXXMethod->getParent(),
                      MethodQuals,
                      /*IsLambda*/ false);
  }
  // The declarations of the predicate refer to the parameters of the first
  // declaration and to its result names: they are the ones of this one.
  LocalInstantiationScope InstantiationScope(*this,
                                             /*CombineWithOuterScope=*/true);
  RebuildFunctionContracts Rebuilder(*this, true);
  for (unsigned I = 0; I < First->getNumParams(); ++I) {
    Rebuilder.transformedLocalDecl(First->getParamDecl(I),
                                   Def->getParamDecl(I));
    InstantiationScope.InstantiatedLocal(First->getParamDecl(I),
                                         Def->getParamDecl(I));
  }
  for (auto *RND : First->getContracts()->result_names()) {
    QualType Replacement = Def->getReturnType();
    auto *NewRND =
        ActOnResultNameDeclarator(ContractKind::Post, nullptr, Replacement,
                                  RND->getLocation(), RND->getIdentifier(),
                                  RND->getFunctionScopeDepth());
    Rebuilder.transformedLocalDecl(RND, NewRND);
    InstantiationScope.InstantiatedLocal(RND, NewRND);
  }
  SmallVector<ContractStmt *> NewContracts;
  // A specifier that did not parse may have no contract left.
  bool IsInvalid = First->getContracts()->isInvalidDecl();
  for (auto *CS : First->contracts()) {
    StmtResult NewStmt = Rebuilder.TransformContractStmt(CS);
    if (NewStmt.isInvalid())
      IsInvalid = true;
    else
      NewContracts.push_back(NewStmt.getAs<ContractStmt>());
  }

  auto *CSD = BuildContractSpecifierDecl(
      NewContracts, Def, First->getContracts()->getLocation(), IsInvalid);
  Def->setContracts(CSD);

  // (A specifier that does not rebuild is diagnosed where the specifier is
  // written: the definition is not invalid for it, as it is not for a
  // specifier that is written on it with errors.)
  return CSD;
}

DeclResult Sema::RebuildContractsWithPlaceholderReturnType(FunctionDecl *FD) {

  ContractSpecifierDecl *CSD = FD->getContracts();
  assert(CSD && CSD->hasInventedPlaceholdersTypes() &&
         "Cannot rebuild contracts without placeholders");
  if (FD->isInvalidDecl()) {
    CSD->setInvalidDecl(true);
    return DeclResult(/*IsInvalid*/ true);
  }

  LocalInstantiationScope InstantiationScope(*this,
                                             /*CombineWithOuterScope=*/true);
  RebuildFunctionContracts Rebuilder(*this, true);
  for (ParmVarDecl *Param : FD->parameters())
    InstantiationScope.InstantiatedLocal(Param, Param);

  QualType Replacement;
  auto CheckFunctionReturnType = [&](SourceLocation Loc) -> bool {
    if (!Replacement.isNull())
      return false;

    if (FD->getReturnType()->isUndeducedType()) {
      assert(!FD->isInvalidDecl());
      assert(!CSD->isInvalidDecl());
      // DeduceReturnType has diagnosed the failure.
      if (DeduceReturnType(FD, Loc, true))
        return true;
    }
    assert(!FD->getReturnType()->isUndeducedType());
    Replacement = FD->getReturnType();
    return false;
  };

  SmallVector<std::pair<ResultNameDecl *, ResultNameDecl *>> Transformed;

  for (auto *RND : FD->getContracts()->result_names()) {
    if (Replacement.isNull()) {
      if (CheckFunctionReturnType(RND->getLocation())) {
        FD->setInvalidDecl(true);
        return DeclResult(/*IsInvalid*/ true);
      }
    }
    assert(!Replacement.isNull());
    auto *NewRND =
        ActOnResultNameDeclarator(ContractKind::Post, nullptr, Replacement,
                                  RND->getLocation(), RND->getIdentifier(), RND->getFunctionScopeDepth());
    Transformed.emplace_back(RND, NewRND);
  }

  for (auto [K, V] : Transformed) {
    Rebuilder.transformedLocalDecl(K, {V});
    InstantiationScope.InstantiatedLocal(K, V);
  }

  SmallVector<ContractStmt *> NewContracts;
  bool IsInvalid = false;
  for (auto *CS : FD->contracts()) {
    StmtResult NewStmt = Rebuilder.TransformContractStmt(CS);
    if (NewStmt.isInvalid())
      IsInvalid = true;
    else
      NewContracts.push_back(NewStmt.getAs<ContractStmt>());
  }

  auto *NewCSD = BuildContractSpecifierDecl(
      NewContracts, FD, FD->getContracts()->getLocation(), IsInvalid);

  FD->setContracts(NewCSD);
  // Whether the function is invalid when the contracts that are built again
  // are is up to the caller (ActOnContractsOnFinishFunctionBody): it knows
  // whether they had the errors that are diagnosed already.
  return NewCSD;
}

// ActOnContractsOnFinishFunctionBody
//
// This function ensures there is a usable version of the
// function contracts attached to the definition declaration.
//
// This is already the case if the definition declaration was spelled with
// contracts.
//
// Otherwise, we might have contracts on the first declaration.
// If we do,
//
// (1) attach them to the defining declaration.
// (2) rebind any references to parameters contained within the contracts.
//
// This is important because the defining definitions parameters will
// be the ones evaluated by ExprConstant/CodeGen.
//
// This is probably BAD BAD NOT GOOD.
// But it works nicely.
void Sema::ActOnContractsOnFinishFunctionBody(FunctionDecl *Def) {
  assert(Def);
  // If we had a deduced return type on a non-template function, we can now
  // attempt to deduce the return type and rebuild the contracts with the
  // deduced return type.
  if (Def->hasContracts() &&
      Def->getContracts()->hasInventedPlaceholdersTypes()) {
    assert((Def->isThisDeclarationADefinition() ||
            Def->isTemplateInstantiation()) &&
           "Wrong declaration passed?");

    // A specifier or a predicate that has errors was diagnosed where it was
    // written; what is instantiated from it (a lambda in the decltype of a
    // signature, a specialization) is not invalid a second time, as it is not
    // for a body that has errors: the substitution that names it would fail
    // silently, a deduction failure on top of the error. (A specifier that did
    // not parse may have no contract left.)
    bool WrittenWithErrors =
        (Def->isTemplateInstantiation() || isLambdaCallOperator(Def)) &&
        (Def->getContracts()->isInvalidDecl() ||
         llvm::any_of(Def->contracts(), [](const ContractStmt *CS) {
           return CS->getCond()->containsErrors();
         }));
    DeclResult Res = RebuildContractsWithPlaceholderReturnType(Def);
    if (Res.isInvalid()) {
      if (!WrittenWithErrors)
        Def->setInvalidDecl(true);
      return;
    }
    auto *NewCSD = Res.getAs<ContractSpecifierDecl>();
    assert(NewCSD);
    NewCSD->setOwningFunction(Def);
    Def->setContracts(NewCSD);
    if (NewCSD->isInvalidDecl() && !WrittenWithErrors)
      Def->setInvalidDecl(true);
  }

  if (Def->hasContracts() && getCurFunction()->isCoroutine() &&
      !Def->getContracts()->isInvalidDecl())
    diagnoseParamTypes(*this, Def, Def->getContracts());
}

/// Whether the variable \p VD is declared in the predicate of the contract
/// assertion that starts at \p CSR's keyword ([expr.prim.id.unqual]: "declared
/// outside of C"). It is when the predicate is where the declaration is. The
/// result name is declared by the specifier and is const wherever it is named,
/// a static data member and a template parameter belong to what the assertion
/// is in: the declaration of one may follow the assertion in the source (a
/// complete-class context), and none of them is a local object.
static bool isDeclaredInsideContractAssertion(Sema &S, const ValueDecl *VD,
                                              const ContractScopeRecord &CSR) {
  if (isa<ResultNameDecl>(VD))
    return false;
  const auto *Var = dyn_cast<VarDecl>(VD);
  if (!Var)
    if (const auto *Binding = dyn_cast<BindingDecl>(VD))
      Var = dyn_cast_or_null<VarDecl>(Binding->getDecomposedDecl());
  if (!Var || !Var->isLocalVarDeclOrParm())
    return false;
  SourceLocation Loc = VD->getLocation();
  if (Loc.isInvalid() || CSR.KeywordLoc.isInvalid())
    return false;
  return S.getSourceManager().isBeforeInTranslationUnit(CSR.KeywordLoc, Loc);
}

bool Sema::isUsageAcrossContract(const ValueDecl *VD) {
  // There's no contract scope anywhere above us.
  if (!getCurrentContractEntry())
    return false;

  // Fast Path: We're in an immediate contract assertion expression evaluation context.
  if (isContractAssertionContext())
    return true;

  if (const auto *Binding = dyn_cast<BindingDecl>(VD))
    VD = Binding->getDecomposedDecl();

  // Non-local variables and reference template parameters are also covered by
  // [expr.prim.id.unqual]; neither requires a lambda capture. A template
  // parameter of a lambda written inside C is declared inside C, though.
  if (const auto *NTTP = dyn_cast<NonTypeTemplateParmDecl>(VD)) {
    const auto *CSR = getCurrentContractEntry();
    unsigned FirstScope = CSR->HadNoFunctionScope ? 0 : CSR->FunctionIndex + 1;
    for (unsigned I = FirstScope; I < FunctionScopes.size(); ++I)
      if (const auto *LSI = dyn_cast<LambdaScopeInfo>(FunctionScopes[I]))
        if (llvm::is_contained(LSI->TemplateParams, NTTP))
          return false;
    return true;
  }
  // A variable that is not an automatic object (a global, a static local) is
  // not captured: it is the same entity wherever it is named, and the one that
  // is not declared in C is const (what is declared in C is not asked here, see
  // getContractConstification).
  if (isa<VarDecl>(VD) && !cast<VarDecl>(VD)->hasLocalStorage())
    return true;

  // Parameters in a function declarator are not yet parented to its
  // FunctionDecl. The declaration-context walk cannot find their contract
  // boundary, but the contract's function-scope index can. A copy capture
  // within C replaces the original entity; reference captures do not. The
  // result name is declared by the specifier and is const in the predicate,
  // wherever it is named, a lambda in the predicate included, unless that
  // lambda copies it.
  if ((isa<ParmVarDecl>(VD) && !VD->getDeclContext()->isFunctionOrMethod()) ||
      isa<ResultNameDecl>(VD)) {
    const auto *CSR = getCurrentContractEntry();
    // FunctionIndex is 0 both for "outermost function scope" and "no function
    // scope yet"; HadNoFunctionScope tells them apart.
    unsigned FirstScope = CSR->HadNoFunctionScope ? 0 : CSR->FunctionIndex + 1;
    for (unsigned I = FirstScope; I < FunctionScopes.size(); ++I) {
      auto *CSI = dyn_cast<CapturingScopeInfo>(FunctionScopes[I]);
      if (!CSI)
        continue;
      if (CSI->isCaptured(const_cast<ValueDecl *>(VD))) {
        if (CSI->getCapture(const_cast<ValueDecl *>(VD)).isCopyCapture())
          return false;
      } else if (const auto *LSI = dyn_cast<LambdaScopeInfo>(CSI);
                 LSI && LSI->ImpCaptureStyle == LambdaScopeInfo::ImpCap_LambdaByval) {
        // The first reference can precede recording its implicit capture.
        return false;
      }
    }
    return true;
  }

  // Any other variable that is named in a lambda in C is an automatic object
  // that the lambda captures: the capture is const where it is a capture of the
  // variable declared outside C (captureInLambda), and what is named in the
  // lambda is the capture, not the variable.
  return false;
}

/// [basic.contract.general]
/// Within the predicate of a contract assertion, id-expressions referring to
/// variables declared outside the assertion are const ([expr.prim.id.unqual]).
ContractConstification Sema::getContractConstification(const ValueDecl *VD) {
  auto &S = *this;

  assert(VD);
  const ContractScopeRecord *CSR = S.getCurrentContractEntry();

  // NB: this used to also bail out early with CC_None whenever
  // CSR->ContextAtPush->Encloses(VD->getDeclContext()) held. That condition
  // is unreliable during parsing: an in-class contract-specifier-sequence is
  // parsed with CurContext already pushed to the FunctionDecl itself, so a
  // parameter's DeclContext trivially self-encloses and the check always
  // fired -- while for an out-of-line definition, the parameter is still
  // parented to the enclosing (lexical) TranslationUnit at this point, so it
  // never fired. That asymmetry silently skipped constification for in-class
  // declarations only, producing a different (unconstified) AST shape for
  // the identical out-of-line definition and tripping
  // CheckEquivalentContractSequence's hasSameExpr() comparison. The real
  // "did we cross a contract boundary" determination is isUsageAcrossContract
  // below, which doesn't depend on this fragile DeclContext bookkeeping.
  if (!CSR)
    return CC_None;


  // If there is no contract scope that encloses the current context, then we don't need to constify the variable.
  if (getLastEnclosingContractScopeForContext(CurContext) == nullptr)
    return CC_None;

  CSR = getLastEnclosingContractScopeForContext(CurContext);
  if (CSR == nullptr)
    return CC_None;

  // [expr.prim.id.unqual]: only a variable declared outside of C is const. A
  // variable of the predicate (the variable of a do-expression, a pattern
  // variable of a match, a local or a parameter of a lambda) is declared inside
  // C, wherever the predicate is parsed or instantiated: the context it is
  // declared in is the one of C where C is in a function body, the hidden one of
  // a match or do-expression in a function declarator, a lambda's call
  // operator, or the function a template instantiates, so the context cannot
  // tell, and the position in the source can: C starts at its keyword.
  if (isDeclaredInsideContractAssertion(S, VD, *CSR))
    return CC_None;

  // NB: this used to additionally assert
  // !VD->getDeclContext()->Equals(CSR->ContextAtPush) whenever
  // VD->getDeclContext()->Encloses(CSR->ContextAtPush) held. That assertion
  // is unconditionally false in the ordinary case -- DeclContext::Encloses
  // (DeclBase.cpp) is reflexive (its walk starts at DC itself), so the
  // single most common shape, a parameter referenced in its own function's
  // postcondition, has VD's DeclContext equal to CSR->ContextAtPush and
  // therefore trips both Encloses and the assert simultaneously. Dead debug
  // scaffolding from the mechanical port; only visible with assertions
  // enabled (see docs/CONTRACTS_HARDENING.md M2).

  // Make sure that there's a contract scope interviening between the current
  // context and the declaration of the variable. If there isn't, we don't need
  // to constify the variable.
  if (!isUsageAcrossContract(VD))
    return CC_None;

  // if the unqualified-id appears in the predicate of a contract assertion
  //  ([basic.contract]) and the entity is
  // ...

  // — the result object of (possibly deduced, see [dcl.spec.auto]) type T of a
  // function
  //  call and the unqualified-id is the result name ([dcl.contract.res]) in a
  //  postcondition assertion,
  if (isa<ResultNameDecl>(VD))
    return CC_ApplyConst;

  // [expr.prim.id.unqual]: "a structured binding of type T whose
  // corresponding variable is declared outside of C".
  if (isa<BindingDecl>(VD))
    return CC_ApplyConst;

  // Storage duration is immaterial. Reference template parameters are covered
  // along with reference variables; applying cv-qualification to a function
  // type has no effect.
  if (isa<VarDecl>(VD) && VD->getType()->isObjectType())
    return CC_ApplyConst;
  if (isa<VarDecl, NonTypeTemplateParmDecl>(VD) &&
      VD->getType()->isReferenceType())
    return CC_ApplyConst;

  return CC_None;
}

static const DeclContext* walkUpDeclContextToFunction(const DeclContext *DC, bool AllowLambda = false) {
  while (true) {
    assert(DC);
    if (isa<BlockDecl>(DC) || isa<EnumDecl>(DC) || isa<CapturedDecl>(DC) ||
        isa<RequiresExprBodyDecl>(DC) || isa<LinkageSpecDecl>(DC) ||
        (isa<CXXRecordDecl>(DC) && cast<CXXRecordDecl>(DC)->isLambda())) {
      DC = DC->getParent();
    } else if (!AllowLambda && isa<CXXMethodDecl>(DC) &&
               cast<CXXMethodDecl>(DC)->getOverloadedOperator() == OO_Call &&
               cast<CXXRecordDecl>(DC->getParent())->isLambda()) {
      DC = DC->getParent()->getParent();
    } else
      break;
  }
  // A context that is not a function has no function: a class that is local
  // to one has the function that it is in as its parent (the initializer of a
  // member of it, in the predicate of a lambda, is parsed in it).
  if (DC && !DC->isFunctionOrMethod())
    return nullptr;
  return DC;
}

QualType Sema::adjustCXXThisTypeForContracts(QualType QT) {
  if (!getCurrentContractEntry())
    return QT;

  // 'this' is constified any time the `this` object that is captured by a lambda which exists fully
  // within a contract.
  //
  // We need to ensure that we haven't entered a nested member function context, because in that case we
  // don't want to constify the `this` object.
  // For example:
  // ```
  // struct A {
  //   void f() {
  //     [&]() {
  //        contract_assert([&] {
  //           struct B { int x; void f() { ++x; } };
  //            return true;
  //          }());
  //      }();
  //   }};
  // ```
  // A copy of *this captured inside C is a new object declared inside C.
  // Preserve its ordinary lambda cv-qualification, including mutable copies.
  const auto *CSR = getCurrentContractEntry();
  unsigned FirstScope = CSR->HadNoFunctionScope ? 0 : CSR->FunctionIndex + 1;
  for (unsigned I = FunctionScopes.size(); I > FirstScope; --I) {
    auto *LSI = dyn_cast<LambdaScopeInfo>(FunctionScopes[I - 1]);
    if (LSI && LSI->isCXXThisCaptured() &&
        LSI->getCXXThisCapture().isCopyCapture())
      return QT;
  }

  const DeclContext *ContractContext =
      walkUpDeclContextToFunction(getCurrentContractEntry()->ContextAtPush);
  if (!ContractContext)
    return QT;
  const DeclContext *QTContext = walkUpDeclContextToFunction(CurContext );
  if (!QTContext)
    return QT;
  if (!ContractContext->Equals(QTContext))
    return QT;

  return Context.getPointerType(QT->getPointeeType().withConst());
}

namespace {

struct CaptureUsage {
  clang::LambdaCapture Capture;
  const ContractStmt *UsedInContract = nullptr;
  const Expr *UsageExpr = nullptr;
  SourceLocation UsageLoc = SourceLocation();

  CaptureUsage(clang::LambdaCapture Capture) : Capture(Capture) {}
};

/// TODO(EricWF): Remove this and do it inline instead. We currently
/// do this as a RecursiveASTVisitor because the changes to do it during
/// the initial parsing pass are too invasive.
struct LambdaCaptureChecker : RecursiveASTVisitor<LambdaCaptureChecker> {
  typedef RecursiveASTVisitor<LambdaCaptureChecker> super;

  Sema &Actions;
  const LambdaExpr *const CurLambda = nullptr;
  const ContractStmt *CurContract = nullptr;


  // Note: The value `nullptr` is used to denote a capture of CXXThis.
  DenseMap<const ValueDecl *, CaptureUsage> Captures;


  void observeUsage(const ValueDecl *VD, const Expr *E, SourceLocation Loc) {
    if (auto Pos = Captures.find(VD); Pos != Captures.end()) {
      if (!CurContract)
        Captures.erase(VD);
      else {
        auto& Usage = Pos->second;
        if (Usage.UsageExpr == nullptr || (isa<LambdaExpr>(Usage.UsageExpr) && !isa<LambdaExpr>(E))) {
          Usage.UsedInContract = CurContract;
          Usage.UsageExpr = E;
          Usage.UsageLoc = Loc;
        }
      }
    }
  }

private:
  LambdaCaptureChecker(Sema &S, LambdaExpr *LE) : Actions(S), CurLambda(LE) { Init(); }


  void Run() {
    // Traverse the lambdas function-level contracts and body to find the bad captures.
    FunctionDecl *FD = CurLambda->getCallOperator();
    assert(FD->getBody());
    if (FD->hasContracts())
      TraverseDecl(FD->getContracts());
    TraverseStmt(CurLambda->getBody());

    // Finally, diagnose any captures that still remain, since they do not have any non-contrac
    // usages.
    for (auto& [Var, Bad] : Captures) {
      // We likely didn't see the usage because there was a intervening lambda that captured by copy.
      if (Bad.UsedInContract == nullptr)
        continue;
      Actions.Diag(CurLambda->getCaptureDefaultLoc(),
                   diag::err_lambda_implicit_capture_in_contracts_only)
          << (int)Bad.Capture.capturesThis() << cast_or_null<NamedDecl>(Var);
      SourceLocation UsageLoc = Bad.UsageLoc;
      Actions.Diag(UsageLoc, diag::note_lambda_implicit_capture_in_contract_usage)
            << (int)Bad.Capture.capturesThis() << cast_or_null<NamedDecl>(Var);
      if (Bad.UsedInContract)
        Actions.Diag(Bad.UsedInContract->getBeginLoc(),
                    diag::note_contract_context);

    }
  }

  void Init() {
    // Collect all of the implicit captures of the lambda.
    // If the lambda capture hasn't been removed after traversing the tree then
    // that lambda capture is bad, and must be diagnosed as only being used inside
    // of a contract.
    for (auto C : CurLambda->captures()) {
      if (C.capturesThis() && C.isImplicit())
        Captures.insert({nullptr, {C}});
      if (!C.capturesVariable())
        continue;
      if (C.isExplicit())
        continue;
      Captures.insert({C.getCapturedVar(), {C}});
    }
  }

public:
  bool shouldVisitLambdaBody() const { return false; }

  bool TraverseContractStmt(ContractStmt *CS) {
    assert(CS->getCond());
    const ContractStmt *Prev = CurContract;
    CurContract = CS;
    TraverseStmt(CS->getCond());
    CurContract = Prev;
    return true;
  }

  bool TraverseLambdaCapture(LambdaExpr *LE, const LambdaCapture *C,
                             Expr *Init) {
    return true;
  }

  bool TraverseLambdaExpr(LambdaExpr *LE) {
    assert(LE != CurLambda && "Revisiting the root lambda?");
    // Iterate over the captures of the nested lambda, and mark any of our captures as having been seen
    // outside of a contract. This assumes that the inner lambda has a valid usage of the capture.
    // If it doesn't, we'll diagnose that separately.
    for (auto C : LE->captures()) {
      // A capture of a VLA type names no variable, so there is no use to observe.
      if (C.capturesVLAType())
        continue;

      assert(C.capturesThis() || C.capturesVariable());
      observeUsage(C.capturesThis() ? nullptr : C.getCapturedVar(), LE, C.getLocation());
    }
    return true;
  }

  bool VisitDeclRefExpr(DeclRefExpr *E) {
    if (auto *VD = dyn_cast<ValueDecl>(E->getDecl()); VD && E->isNonOdrUse() != NOUR_Unevaluated)
      observeUsage(VD, E, E->getExprLoc());
    return true;
  }

  bool VisitMemberExpr(MemberExpr *E) {
    if (E->isNonOdrUse() != NOUR_Unevaluated)
      observeUsage(nullptr, E, E->getExprLoc());
    return true;
  }

  bool VisitCXXThisExpr(CXXThisExpr *E) {
    observeUsage(nullptr, E, E->getExprLoc());
    return true;
  }

public:
  static void Check(Sema &Actions, LambdaExpr *LE) {
    LambdaCaptureChecker Checker(Actions, LE);
    Checker.Run();
  }
};

} // namespace

void Sema::CheckLambdaCapturesForContracts(LambdaExpr *LE) {
  // Check the contracts on the function declaration.
  LambdaCaptureChecker::Check(*this, LE);
}

std::optional<unsigned>
Sema::getFunctionScopeIndexForDeclaration(const ValueDecl *VD) {
  const DeclContext *Ctx = CurContext;
  assert(CurContext->isFunctionOrMethod());
  if (FunctionScopes.size() == 0)
    return std::nullopt;
  if (auto *PVD = dyn_cast<ParmVarDecl>(VD)) {
    assert(PVD->getDeclContext()->isFunctionOrMethod());
  }

  const DeclContext *const VarCtx = VD->getDeclContext();
  if (!VarCtx->Encloses(Ctx)) {
    assert(!VarCtx->Equals(Ctx));
    return std::nullopt;
  }
  unsigned StartScope = FunctionScopes.size() - 1;
  while (Ctx && !Ctx->Equals(VarCtx)) {
    assert(StartScope > 0);
    Ctx = walkUpDeclContextToFunction(Ctx, /*AllowLambda=*/true);
    --StartScope;
  }
  if (!Ctx)
    return std::nullopt;

  auto TestDC = getDeclContextForFunctionScopeIndex(StartScope);
  assert(TestDC && TestDC->Equals(Ctx));
  return StartScope;
}

const DeclContext *
Sema::getDeclContextForFunctionScopeIndex(unsigned ScopeIndex) {
  const DeclContext *Ctx = CurContext;
  assert(ScopeIndex < FunctionScopes.size());
  unsigned ScopesToGo = FunctionScopes.size() - ScopeIndex - 1;
  assert(Ctx->isFunctionOrMethod());
  if (!Ctx->isFunctionOrMethod())
    Ctx = walkUpDeclContextToFunction(Ctx, /*AllowLambda=*/true);
  assert(Ctx);
  while (ScopesToGo > 0) {
    --ScopesToGo;
    Ctx = walkUpDeclContextToFunction(Ctx, /*AllowLambda=*/true);
    assert(Ctx && Ctx->isFunctionOrMethod());
  }

  return Ctx;
}

bool Sema::isContractAssertionContext() const {
  auto *CR = getCurrentContractEntry();
  if (!CR)
    return false;

  return CR->ContextAtPush->Equals(CurContext);

#if 0
  return getCurrentContractEntry() && (getCurrentContractEntry()->FunctionScopeAtPush == getCurFunction() ||
      (getCurrentContractEntry()));
  if (FunctionScopes.empty()) {
    auto *CR = getCurrentContractEntry();
    return CR != nullptr;
    return ExprEvalContexts.back().isContractAssertionContext() ||
           (getCurrentContractEntry() &&
            getCurrentContractEntry()->HadNoFunctionScope);

  }
  return FunctionScopes.back()->InContract;
#endif
}

ArrayRef<Sema::ContractScopeRecord> Sema::getAllContractScopes() const {
  return llvm::ArrayRef(ContractScopeStack.begin(), ContractScopeStack.end());
}
ArrayRef<Sema::ContractScopeRecord> Sema::getContractScopes() const {
  return getAllContractScopes();
#if 0
  unsigned Offset = 0;
  for (auto Pos = ContractScopeStack.begin(); Pos != ContractScopeStack.end();
       ++Pos) {
    if (Pos->FunctionScopeStartAtPush == FunctionScopesStart)
      break;
    ++Offset;
  }
  return llvm::ArrayRef(ContractScopeStack.begin() + Offset,
                        ContractScopeStack.end());
#endif
}

ArrayRef<Sema::ContractScopeRecord>
Sema::getInterveningContractScopes(const ValueDecl *ValueD) const {
  assert(ValueD);

  auto *VD = dyn_cast<VarDecl>(ValueD);
  if (!VD)
    return {};

  if (!VD->isLocalVarDeclOrParm())
    return {};

  auto CScopes = [](auto CL) -> SmallVector<const ContractScopeRecord *> {
    SmallVector<const ContractScopeRecord*> Out;
    for (auto & CS : CL) {
      Out.push_back(&CS);
    }
    return Out;
  }(getContractScopes());
  if (CScopes.empty())
    return {};


  VD = VD->getCanonicalDecl();
  assert(VD && VD->getDeclContext());
  const DeclContext *VarCtx = VD->getDeclContext();
  assert(VarCtx);
  auto Pos = CScopes.end();
  auto LastPos = CScopes.end();


  auto ReturnRef = [&](auto Start) -> ArrayRef<ContractScopeRecord> {
    if (Start == CScopes.end())
      return {};
    unsigned StartIdx = (*Start)->Index;
    return llvm::ArrayRef(ContractScopeStack.begin() + StartIdx, ContractScopeStack.end());

  };

  while (Pos != CScopes.begin()) {
    --Pos;
    const ContractScopeRecord *CS = *Pos;
    assert(CS->ContextAtPush);
    if (!CS->ContextAtPush->isFunctionOrMethod()) {
      return ReturnRef(Pos);
    }

    auto CCtx = (*Pos)->ContextAtPush;
    if (VarCtx->Encloses(CCtx) || VarCtx->Equals(CCtx))
      LastPos = Pos;
    else
      break;
  }
  return ReturnRef(LastPos);
}

SmallVector<sema::FunctionScopeInfo *>
Sema::getInterveningFunctionScopesForContracts(const ValueDecl *ValueD) const {
  return {};
}

const DeclContext *
Sema::ContractScopeRecord::getFunctionContext(bool AllowLambda) const {
  if (!ContextAtPush->isFunctionOrMethod() ||
      (isLambdaCallOperator(ContextAtPush) && !AllowLambda))
    return walkUpDeclContextToFunction(ContextAtPush, AllowLambda);
  return ContextAtPush;
}

const Sema::ContractScopeRecord *Sema::getCurrentContractEntry() const {
  auto EntryList = getContractScopes();
  if (EntryList.empty())
    return nullptr;
  return &EntryList.back();
}

Sema::ContractScopeRAII::ContractScopeRAII(Sema &S, ContractKind CK, ContractScopeOffset ScopeOffset, SourceLocation Loc)
    : S(S) {
  S.PushContractScope(CK, ScopeOffset, Loc);
}

Sema::ContractScopeRAII::~ContractScopeRAII() {
  S.PopContractScope();
}


void Sema::PushContractScope(ContractKind Kind, ContractScopeOffset ScopeOffset, SourceLocation Loc) {
//  assert(!FunctionScopes.empty());

  // Positional initialization, in the order of the members: designated initializers are C++20, and the MSVC build of
  // these C++17 sources does not accept them.
  ContractScopeRecord Record{
      /*Index=*/static_cast<unsigned>(ContractScopeStack.size()),
      /*Kind=*/Kind,
      /*ScopeOffset=*/ScopeOffset,
      /*KeywordLoc=*/Loc,
      /*ContextAtPush=*/CurContext,
      /*PreviousCXXThisType=*/CXXThisTypeOverride,
      /*FunctionIndex=*/static_cast<unsigned>(FunctionScopes.empty() ? 0ul : FunctionScopes.size() - 1),
      /*StartFunctionIndex=*/FunctionScopesStart,
      /*FunctionScopeAtPush=*/getCurFunction(),
      /*AddedConstToCXXThis=*/false,
      /*WasInContractContext=*/ExprEvalContexts.back().InContractAssertion,
      /*HadNoFunctionScope=*/FunctionScopes.empty(),
      /*FunctionScopeStartAtPush=*/FunctionScopesStart};

    // Setup the constification context when building declref expressions.
    ExprEvalContexts.back().InContractAssertion = true;
  assert(CurContext);

  // A contract assertion in the predicate of another one (a contract_assert
  // statement in a do-expression, say) is pushed in the context of the
  // outer one: it hides it until it is popped.
  ContractScopeIndexMap[CurContext] = Record.Index;
    // P2900R8 [expr.prim.this]p2
    //   If the expression 'this' appears ... in a contract assertion
    //     (including as the result of the implicit transformation in the body of
    //     a non-static member function and including in the bodies of nested
    //     lambda-expressions),
    // ...
    //  const is combined with the cv-qualifier-seq used to generate the resulting
    //  type (see below
    if (!CXXThisTypeOverride.isNull()) {
      assert(CXXThisTypeOverride->isPointerType());
      QualType ClassType = CXXThisTypeOverride->getPointeeType();
      if (!ClassType.isConstQualified()) {
        // If the 'this' object is const-qualified, we need to remove the
        // const-qualification for the contract check.
        ClassType.addConst();
        Record.AddedConstToCXXThis = true;
        CXXThisTypeOverride = Context.getPointerType(ClassType);
      }
    }

    //assert(!S.FunctionScopes.empty());


  if (Record.FunctionScopeAtPush) {
    auto *LastScope = Record.FunctionScopeAtPush;
    assert(LastScope);

    LastScope->ContractScopeIndex = Record.Index;
  }

    ContractScopeStack.push_back(Record);
}

ContractScopeRecord Sema::PopContractScope() {
  assert(!ContractScopeStack.empty());

  auto Record = ContractScopeStack.back();
  ContractScopeStack.pop_back();

  assert(ContractScopeIndexMap.contains(Record.ContextAtPush) && ContractScopeIndexMap[Record.ContextAtPush]  == Record.Index);
  // The contract assertion that this one is nested in, in the same context
  // and in the same function scope, if there is one, is the current one again.
  auto OuterInSameContext = llvm::find_if(
      llvm::reverse(ContractScopeStack), [&](const ContractScopeRecord &R) {
        return R.ContextAtPush == Record.ContextAtPush;
      });
  if (OuterInSameContext != ContractScopeStack.rend())
    ContractScopeIndexMap[Record.ContextAtPush] = OuterInSameContext->Index;
  else
    ContractScopeIndexMap.erase(Record.ContextAtPush);


  assert(ExprEvalContexts.back().InContractAssertion == true);
  ExprEvalContexts.back().InContractAssertion = Record.WasInContractContext;
  CXXThisTypeOverride = Record.PreviousCXXThisType;


  if (Record.FunctionScopeAtPush) {

    if (FunctionScopes.back() == Record.FunctionScopeAtPush) {
      assert(FunctionScopes.back()->ContractScopeIndex != unsigned(-1));
      auto OuterInSameScope = llvm::find_if(
          llvm::reverse(ContractScopeStack), [&](const ContractScopeRecord &R) {
            return R.FunctionScopeAtPush == Record.FunctionScopeAtPush;
          });
      FunctionScopes.back()->ContractScopeIndex =
          OuterInSameScope != ContractScopeStack.rend() ? OuterInSameScope->Index
                                                        : unsigned(-1);
    } else {
      assert(getFunctionScopes().empty() || FunctionScopes.size() < Record.FunctionIndex);
    }
  }

  return Record;
}

const ContractScopeRecord *Sema::getContractScopeForContext(const DeclContext *DC) const {
  auto Pos = ContractScopeIndexMap.find(DC);
  if (Pos == ContractScopeIndexMap.end()) {
    // The contract of a function that is declared in an export declaration or a
    // linkage specification is pushed in that context, and what is declared in
    // the predicate (a lambda) is in the context around it: they are
    // transparent, what is declared in one is declared in the context around.
    for (const ContractScopeRecord &Record : llvm::reverse(ContractScopeStack))
      if (Record.ContextAtPush->isTransparentContext() &&
          Record.ContextAtPush->getNonTransparentContext()->Equals(DC))
        return &Record;
    return nullptr;
  }
  unsigned Idx = Pos->second;
  assert(Idx < ContractScopeStack.size());
  return &ContractScopeStack[Idx];
}

/// Whether \p DC is \p Outer, or is declared in it. DeclContext::Encloses does
/// not find a context that is a linkage specification or an export
/// declaration (they are transparent: what is declared in one is declared in
/// the context around it), and the contract of a function that is declared in
/// one is pushed there.
static bool contractContextEncloses(const DeclContext *Outer,
                                    const DeclContext *DC) {
  for (; DC; DC = DC->getParent())
    if (Outer->Equals(DC))
      return true;
  return false;
}

const ContractScopeRecord *Sema::getFirstEnclosingContractScopeForContext(const DeclContext *DC) const {
  for (unsigned I=0; I < ContractScopeStack.size(); ++I) {
    if (contractContextEncloses(ContractScopeStack[I].ContextAtPush, DC)) {
      return &ContractScopeStack[I];
    }
  }
  return nullptr;

}


const ContractScopeRecord *Sema::getLastEnclosingContractScopeForContext(const DeclContext *DC) const {
  unsigned LastEnclosingIdx = unsigned(-1);
  for (unsigned I=0; I < ContractScopeStack.size(); ++I) {
    if (contractContextEncloses(ContractScopeStack[I].ContextAtPush, DC)) {
      LastEnclosingIdx = I;
    }
  }
  if (LastEnclosingIdx == unsigned(-1))
    return nullptr;
  assert(ContractScopeStack.size() > LastEnclosingIdx);
  return &ContractScopeStack[LastEnclosingIdx];

}


const ContractScopeRecord *Sema::getFirstEnclosedContractScopeForContext(const DeclContext *DC) const {
  for (unsigned I=0; I < ContractScopeStack.size(); ++I) {
    if (DC->Encloses(ContractScopeStack[I].ContextAtPush) || DC->Equals(ContractScopeStack[I].ContextAtPush))
      return &ContractScopeStack[I];
  }
  return nullptr;
}


const ContractScopeRecord *Sema::getLastEnclosedContractScopeForContext(const DeclContext *DC) const {
  unsigned LastIdx = unsigned(-1);
  for (unsigned I=0; I < ContractScopeStack.size(); ++I) {
    if (DC->Encloses(ContractScopeStack[I].ContextAtPush) || DC->Equals(ContractScopeStack[I].ContextAtPush)) {
      if (I > LastIdx || LastIdx == unsigned(-1))
        LastIdx = I;
    }
  }
  if (LastIdx == unsigned(-1))
    return nullptr;
  assert(LastIdx < ContractScopeStack.size());
  return &ContractScopeStack[LastIdx];

}

SourceLocation Sema::getContractLocForFunctionScope(const sema::FunctionScopeInfo *FSI) const {
  assert(FSI->isInContract());
  assert(FSI->ContractScopeIndex < ContractScopeStack.size());
  return ContractScopeStack[FSI->ContractScopeIndex].KeywordLoc;
}
