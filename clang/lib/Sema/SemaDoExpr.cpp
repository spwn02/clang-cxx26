//===--- SemaDoExpr.cpp - Semantic Analysis for do-expressions ----------*-===//
//
// Copyright 2026 Jump Trading, LLC
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  Implements semantic analysis for do-expressions:
//  `do [init-capture-seq[opt]] -> Type { ... }`, with `do_return` yielding
//  the value. Each `[name = init]` capture introduces a `decltype((init))`
//  local (the value category of the initializer is preserved).
//
//===----------------------------------------------------------------------===//

#include "clang/AST/Attr.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/GlobalDecl.h"
#include "clang/AST/Mangle.h"
#include "clang/AST/MangleNumberingContext.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Analysis/Analyses/ReachableCode.h"
#include "clang/Analysis/CFG.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Sema/Initialization.h"
#include "clang/Sema/ScopeInfo.h"
#include "clang/Sema/Sema.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/Support/Path.h"

using namespace clang;

static bool doExprHasDeducedResultType(const Sema::DoExprStackEntry &Entry) {
  return !Entry.TypeIsExplicit || Entry.ExplicitType->getContainedAutoType();
}

/// Does \p E name a variable that belongs to the body of the do-expression
/// described by \p Entry (or to a block scope nested inside it)?
///
/// [expr.prim.id.unqual]p15.4, as added by P2806, makes that the condition for
/// a `do_return` operand to be move-eligible. A variable of the *enclosing*
/// function fails it: the do-expression ends but the variable does not, so it
/// can still be read afterwards and must be copied.
///
/// The test compares source positions rather than walking the parser's Scope
/// chain because this also runs during template instantiation, where the body
/// has no Scope but the instantiated declarations keep the pattern's
/// locations. The positions are compared as they are, not mapped to their
/// expansion locations first: isBeforeInTranslationUnit already orders a
/// location inside a macro expansion relative to one outside it (a body local
/// introduced by a macro is after the `do`), and when the `do` and the
/// variable come from the *same* expansion -- a do-expression written in a
/// macro body -- only their offsets within that expansion tell them apart;
/// their expansion locations are one and the same point.
static bool namesDoExprBodyLocal(const Expr *E,
                                 const Sema::DoExprStackEntry &Entry,
                                 const SourceManager &SM) {
  const auto *DR = dyn_cast<DeclRefExpr>(E->IgnoreParens());
  if (!DR)
    return false;
  const auto *VD = dyn_cast<VarDecl>(DR->getDecl());
  if (!VD || !VD->hasLocalStorage())
    return false;
  return SM.isBeforeInTranslationUnit(Entry.DoLoc, VD->getLocation());
}

static bool isParsingExpansionStmtPattern(Sema &S) {
  if (S.isSynthesizingExpansionStmt())
    return false;

  for (DeclContext *DC = S.CurContext; DC; DC = DC->getParent())
    if (isa<ExpansionStmtDecl>(DC))
      return true;
  return false;
}

static VarDecl *findFirstVarDecl(Stmt *S) {
  if (!S)
    return nullptr;

  if (auto *DS = dyn_cast<DeclStmt>(S)) {
    for (Decl *D : DS->decls())
      if (auto *VD = dyn_cast<VarDecl>(D))
        return VD;
    return nullptr;
  }

  for (Stmt *Sub : S->children())
    if (auto *VD = findFirstVarDecl(Sub))
      return VD;

  return nullptr;
}

enum class ConstevalIfKind {
  AlwaysConstantEvaluated,
  NeverConstantEvaluated,
  PotentiallyConstantEvaluated,
};

static ConstevalIfKind getConstevalIfKind(Sema &S) {
  if (S.isConstantEvaluatedContext() ||
      S.currentEvaluationContext().isImmediateFunctionContext())
    return ConstevalIfKind::AlwaysConstantEvaluated;

  if (const auto *FD = dyn_cast<FunctionDecl>(S.CurContext)) {
    if (FD->isConsteval())
      return ConstevalIfKind::AlwaysConstantEvaluated;
    if (FD->isConstexpr())
      return ConstevalIfKind::PotentiallyConstantEvaluated;
  }

  return ConstevalIfKind::NeverConstantEvaluated;
}

static CFG::BuildOptions::ConstevalConditionKind
toConstevalConditionKind(ConstevalIfKind Kind) {
  switch (Kind) {
  case ConstevalIfKind::AlwaysConstantEvaluated:
    return CFG::BuildOptions::CCK_AlwaysConstant;
  case ConstevalIfKind::NeverConstantEvaluated:
    return CFG::BuildOptions::CCK_NeverConstant;
  case ConstevalIfKind::PotentiallyConstantEvaluated:
    return CFG::BuildOptions::CCK_Unknown;
  }
  llvm_unreachable("unhandled ConstevalIfKind");
}

/// Return true if control may fall off the end of a do-expression body \p Body
/// (rather than always exiting via `do_return`, an outer-scope
/// `return`/`break`/`continue`/`goto`, a `throw`, or a call to a `[[noreturn]]`
/// function).
///
/// Reachability is computed from a CFG built in do-expression-body mode (so
/// escaping `break`/`continue` and `do_return` are modeled as edges to the
/// exit block, and nested do-expressions are opaque). This reuses the same
/// graph construction that powers -Wreturn-type, so `&&`/`||`, `?:`, constant
/// loop conditions, and `if constexpr`/`if consteval` pruning are all handled
/// accurately. It is deliberately *stricter* than -Wreturn-type for a `switch`
/// that covers every enumerator of its enumeration; see the note on
/// AssumeReachableDefaultInSwitchStatements below.
namespace {
/// Finds what decides only in the instantiation whether control falls off the
/// end of the body of a do-expression in a template.
class DependentControlFlowFinder
    : public RecursiveASTVisitor<DependentControlFlowFinder> {
  /// Whether an expression names a variable that is not a constant.
  class VariableFinder : public RecursiveASTVisitor<VariableFinder> {
  public:
    bool VisitDeclRefExpr(DeclRefExpr *E) {
      const auto *Var = dyn_cast<VarDecl>(E->getDecl());
      return !Var || !Var->hasLocalStorage() || Var->isConstexpr();
    }
  };

  /// Whether the condition can turn out to be a constant.
  static bool mayBeConstant(Expr *Condition) {
    return Condition && Condition->isValueDependent() &&
           VariableFinder().TraverseStmt(Condition);
  }

public:
  bool VisitIfStmt(IfStmt *S) {
    if (S->isConstexpr())
      return !S->getCond() || !S->getCond()->isInstantiationDependent();
    return !mayBeConstant(S->getCond());
  }
  bool VisitWhileStmt(WhileStmt *S) { return !mayBeConstant(S->getCond()); }
  bool VisitDoStmt(DoStmt *S) { return !mayBeConstant(S->getCond()); }
  bool VisitForStmt(ForStmt *S) { return !mayBeConstant(S->getCond()); }

  // The arms of a match cover all values or not.
  // (Nothing was checked yet if the match itself is made when the code around
  // it is instantiated, as one with an or-pattern that declares names is.)
  bool VisitMatchSelectExpr(MatchSelectExpr *E) {
    if (E->getCaseInstantiations().empty() && !E->getCases().empty())
      return false;
    return E->isFullyCovered() ||
           (!E->getSubject()->isInstantiationDependent() &&
            llvm::none_of(E->getCases(), [](const MatchCase &Case) {
              return static_cast<bool>(Case.Pattern->getDependence() &
                                       ExprDependence::Instantiation);
            }));
  }

  // The function can be one that does not return.
  bool VisitCallExpr(CallExpr *E) { return !E->isTypeDependent(); }

  // (These leave the body whatever they evaluate.)
  bool TraverseDoReturnStmt(DoReturnStmt *) { return true; }
  bool TraverseReturnStmt(ReturnStmt *) { return true; }
  bool TraverseLambdaExpr(LambdaExpr *) { return true; }
};
} // namespace

static bool doExprBodyMayFallThrough(Sema &S, CompoundStmt *Body,
                                     ConstevalIfKind ConstevalKind) {
  CFG::BuildOptions Options;
  Options.DoExpressionBody = true;
  Options.PruneTriviallyFalseEdges = true;
  Options.AddEHEdges = false;
  Options.ConstevalCondition = toConstevalConditionKind(ConstevalKind);
  // Covering every enumerator of a `switch` does not prove the `switch` cannot
  // fall through: an enumeration can hold values outside its enumerator set,
  // and always can when it has a fixed underlying type. Keep the implicit
  // default edge reachable so that
  //
  //   enum Color : int { Red, Green, Blue };
  //   const char *name = do {
  //     switch (c) { case Red: do_return "Red"; case Green: do_return "Green";
  //                  case Blue: do_return "Blue"; }
  //   };
  //
  // is diagnosed instead of yielding an indeterminate value for any other `c`.
  // For a function that is merely undefined behavior and -Wreturn-type has
  // long chosen not to warn; for a do-expression it is required to be
  // ill-formed. Users who know better say so with `std::unreachable()` or a
  // `default:`.
  Options.AssumeReachableDefaultInSwitchStatements = true;

  std::unique_ptr<CFG> Cfg =
      CFG::buildCFG(/*D=*/nullptr, Body, &S.Context, Options);
  if (!Cfg)
    // If we can't build a CFG, conservatively assume control may fall off the
    // end: a spurious diagnostic is safer than silently accepting a body that
    // never yields a value.
    return true;

  // Mark blocks reachable from entry so dead code doesn't create phantom
  // fall-through edges.
  llvm::BitVector Live(Cfg->getNumBlockIDs());
  reachable_code::ScanReachableFromBlock(&Cfg->getEntry(), Live);

  // A do-expression "falls off the end" if a live predecessor of the exit block
  // reaches it via a plain edge — i.e. not through `do_return`, an outer
  // `return`/`break`/`continue`, a `throw`, or a [[noreturn]] call. Edges from
  // pruned (unreachable) branches appear as null predecessors and are dropped
  // by IgnoreNullPredecessors.
  //
  // FilterOptions::IgnoreDefaultsWithCoveredEnums is deliberately left clear,
  // for the same reason AssumeReachableDefaultInSwitchStatements is set above:
  // it would drop the very edge we just kept.
  CFGBlock::FilterOptions FO;

  for (CFGBlock::filtered_pred_iterator I =
           Cfg->getExit().filtered_pred_start_end(FO);
       I.hasMore(); ++I) {
    const CFGBlock &B = **I;
    if (!Live[B.getBlockID()])
      continue;

    // A call that doesn't return doesn't really reach the exit.
    if (B.hasNoReturnElement())
      continue;

    // try/catch boundaries are abnormal edges, not fall-through. (A `break` or
    // `continue` that leaves the do-expression is routed to a separate sink, so
    // a `break`/`continue` terminator that reaches the exit here is an
    // inner-loop break that exits its loop and then falls off the end — a
    // genuine fall-through, handled by the generic logic below.)
    if (const Stmt *Term = B.getTerminatorStmt()) {
      if (isa<CXXTryStmt>(Term))
        continue;
    }

    // Find the last real statement in the block, skipping implicit destructors.
    CFGBlock::const_reverse_iterator RI = B.rbegin(), RE = B.rend();
    for (; RI != RE; ++RI)
      if (RI->getAs<CFGStmt>())
        break;

    if (RI == RE)
      // Empty block reaching exit (e.g. a labeled empty statement): a plain
      // fall-through edge.
      return true;

    const Stmt *Last = RI->castAs<CFGStmt>().getStmt();
    // `do_return`/`return` leave via the do-expression value or the enclosing
    // function; `throw` leaves via an exception.
    if (isa<DoReturnStmt, ReturnStmt, CoreturnStmt>(Last))
      continue;
    if (isa<CXXThrowExpr>(Last))
      continue;

    // An edge to exit that is none of the above is a real fall-through.
    if (!llvm::is_contained(B.succs(), &Cfg->getExit()))
      continue; // abnormal edge, not fall-through
    return true;
  }

  return false;
}

bool Sema::isDivergingStmt(const Stmt *S, bool InDoExpr) {
  if (!S)
    return false;
  if (const auto *CS = dyn_cast<CompoundStmt>(S)) {
    // The last statement, not counting trailing empty statements.
    for (const Stmt *Sub : llvm::reverse(CS->body()))
      if (!isa<NullStmt>(Sub))
        return isDivergingStmt(Sub, InDoExpr);
    return false;
  }
  if (const auto *AS = dyn_cast<AttributedStmt>(S))
    return isDivergingStmt(AS->getSubStmt(), InDoExpr);
  if (const auto *LS = dyn_cast<LabelStmt>(S))
    return isDivergingStmt(LS->getSubStmt(), InDoExpr);
  if (isa<BreakStmt, ContinueStmt, GotoStmt, IndirectGotoStmt>(S))
    return true;
  if (const auto *RS = dyn_cast<ReturnStmt>(S))
    return InDoExpr || (RS->getRetValue() &&
                        !RS->getRetValue()->isTypeDependent() &&
                        RS->getRetValue()->isDiverging());
  if (isa<CoreturnStmt>(S))
    return InDoExpr;
  if (const auto *DR = dyn_cast<DoReturnStmt>(S))
    return InDoExpr && DR->getOperand() &&
           !DR->getOperand()->isTypeDependent() &&
           DR->getOperand()->isDiverging();
  if (const auto *E = dyn_cast<Expr>(S))
    return !E->isTypeDependent() && E->isDiverging();
  if (const auto *DS = dyn_cast<DeclStmt>(S)) {
    for (const Decl *D : DS->decls())
      if (const auto *VD = dyn_cast<VarDecl>(D))
        if (const Expr *Init = VD->getInit();
            Init && !Init->isTypeDependent() && Init->isDiverging())
          return true;
    return false;
  }
  if (const auto *If = dyn_cast<IfStmt>(S)) {
    if (If->isConstexpr()) {
      if (std::optional<const Stmt *> Taken =
              If->getNondiscardedCase(Context))
        return isDivergingStmt(*Taken, InDoExpr);
      return false;
    }
    return If->getElse() && isDivergingStmt(If->getThen(), InDoExpr) &&
           isDivergingStmt(If->getElse(), InDoExpr);
  }
  return false;
}

namespace {
/// Finds the `return` or `do_return` statements of one body: not those of a
/// nested lambda, block, local class, or (for `do_return`) do-expression.
class DivergingReturnFinder
    : public RecursiveASTVisitor<DivergingReturnFinder> {
public:
  bool IsDoReturn;
  SmallVector<Stmt *, 4> Found;
  explicit DivergingReturnFinder(bool IsDoReturn) : IsDoReturn(IsDoReturn) {}

  bool TraverseLambdaExpr(LambdaExpr *) { return true; }
  bool TraverseBlockExpr(BlockExpr *) { return true; }
  bool TraverseDecl(Decl *D) {
    // Local classes and functions have bodies of their own; variables do not.
    if (D && isa<TagDecl, FunctionDecl>(D))
      return true;
    return RecursiveASTVisitor::TraverseDecl(D);
  }
  bool TraverseDoExpr(DoExpr *E) {
    // A nested do-expression's `do_return`s are its own; its `return`s are
    // still the enclosing function's.
    return IsDoReturn ? true : RecursiveASTVisitor::TraverseDoExpr(E);
  }
  bool VisitReturnStmt(ReturnStmt *S) {
    if (!IsDoReturn)
      Found.push_back(S);
    return true;
  }
  bool VisitDoReturnStmt(DoReturnStmt *S) {
    if (IsDoReturn)
      Found.push_back(S);
    return true;
  }
};
} // namespace

void Sema::convertDivergingReturnOperands(Stmt *Body, QualType ResultType,
                                          bool IsDoReturn) {
  DivergingReturnFinder Finder(IsDoReturn);
  Finder.TraverseStmt(Body);
  ExprValueKind VK = VK_PRValue;
  if (const auto *RT = ResultType->getAs<ReferenceType>())
    VK = isa<LValueReferenceType>(RT) ? VK_LValue : VK_XValue;
  QualType T = ResultType.getNonReferenceType();
  for (Stmt *S : Finder.Found) {
    Expr *Op = IsDoReturn ? cast<DoReturnStmt>(S)->getOperand()
                          : cast<ReturnStmt>(S)->getRetValue();
    if (!Op || Op->isTypeDependent() || !Op->getType()->isNoReturnType() ||
        Context.hasSameType(Op->getType(), T))
      continue;
    Expr *Converted = T->isVoidType()
                          ? ImpCastExprToType(Op, T, CK_ToVoid).get()
                          : BuildNoReturnConversion(Op, T, VK);
    if (IsDoReturn)
      cast<DoReturnStmt>(S)->setOperand(Converted);
    else
      cast<ReturnStmt>(S)->setRetValue(Converted);
  }
}

/// The variable or the data member whose initializer holds a body that is being
/// made, which is what tells the body from those of the other declarations of
/// the program: the body of an inline variable in one header and that of
/// another in another header have each a name, and the same one if nothing in
/// it says whose it is. (A parameter is not one: a default argument has the
/// name of the parameter only.) The names of the variables that a structured
/// binding declaration declares are its name, as the ABI mangles it.
static const NamedDecl *getHiddenBodyOwner(Sema &S) {
  const Decl *D = S.currentEvaluationContext().ManglingContextDecl;
  // (The default member initializer of a class template that an instantiation
  // makes is not parsed, and has no declaration that it is for, but for the
  // one that the instantiation says.)
  if (!D && S.inTemplateInstantiation())
    if (auto Init = S.InnermostDeclarationWithDelayedImmediateInvocations())
      if (isa<FieldDecl>(Init->Decl) && Init->Context == S.CurContext)
        D = Init->Decl;
  if (const auto *Var = dyn_cast_or_null<VarDecl>(D)) {
    if (isa<ParmVarDecl>(Var))
      return nullptr;
    if (Var->getIdentifier() || isa<DecompositionDecl>(Var))
      return Var;
    return nullptr;
  }
  if (const auto *Field = dyn_cast_or_null<FieldDecl>(D))
    return Field->getIdentifier() ? Field : nullptr;
  return nullptr;
}

/// What the name of the body of \p Owner has in it: the name of the
/// declaration, or the names of the variables of a structured binding
/// declaration with the lengths of the names (as they are mangled), so that
/// `[a, bc]` and `[ab, c]` are two.
///
/// The body of a specialization of a variable template that is made from the
/// template has the arguments in the name of its function (it is a
/// specialization of a function template, see buildHiddenBodyContext), but the
/// arguments of one that is made from a partial specialization are those of
/// the partial specialization (`T` of `vt<T *>`), and `vt<int>` and `vt<int *>`
/// have both `int`; and one that is written (`template <> int vt<char>`) is not
/// a specialization of a function template. What tells these from the others is
/// the name that the mangler gives the specialization, which has the arguments
/// that it has (not what they are printed as: two types that are local to two
/// functions can be spelled the same, and the printed name of a closure type
/// has the path of the file that the header was found by). It does not depend
/// on what else the translation unit has.
static std::string getHiddenBodyOwnerTag(ASTContext &Context,
                                         const NamedDecl *Owner) {
  if (const auto *Decomposition = dyn_cast<DecompositionDecl>(Owner)) {
    std::string Tag = "DC";
    for (const BindingDecl *Binding : Decomposition->bindings()) {
      StringRef Name = Binding->getName();
      Tag += std::to_string(Name.size());
      Tag += Name;
    }
    Tag += 'E';
    return Tag;
  }
  if (const auto *Spec = dyn_cast<VarTemplateSpecializationDecl>(Owner)) {
    if (!isa<VarTemplatePartialSpecializationDecl>(Spec)) {
      char Kind = 0;
      if (Spec->isExplicitSpecialization())
        Kind = 'X';
      else if (isa<VarTemplatePartialSpecializationDecl *>(
                   Spec->getSpecializedTemplateOrPartial()))
        Kind = 'P';
      if (Kind) {
        // The specialization is what the ABI says it is: the name that the
        // mangler gives it, which has the arguments in it as the mangler writes
        // them (a type that is local to a function and a closure type are told
        // from the others by the function and by the number, and not by the
        // way that they are spelled, or by the file that has them).
        // (The Itanium mangler whichever the target: the name is one of the
        // same program on every target. A specialization that the mangler
        // cannot mangle is diagnosed where it is emitted, not here.)
        // The mangler has an engine of its own that tells nothing: the engine
        // of the compilation is left as it is (an error that it is told of
        // meanwhile, in a template that is instantiated, is not lost).
        DiagnosticOptions MangleDiagOptions;
        DiagnosticsEngine MangleDiags(
            Context.getDiagnostics().getDiagnosticIDs(), MangleDiagOptions,
            new IgnoringDiagConsumer());
        std::unique_ptr<ItaniumMangleContext> Mangler(
            ItaniumMangleContext::create(Context, MangleDiags));
        SmallString<128> Mangled;
        llvm::raw_svector_ostream OS(Mangled);
        Mangler->mangleName(GlobalDecl(Spec), OS);
        return (Owner->getName() + Twine(Kind) + Mangled).str();
      }
    }
  }
  return Owner->getName().str();
}

/// What tells the bodies of this translation unit that no declaration names
/// from those of another one: the names of its module and of its main file,
/// where the unit is a module or has the declarations of others (a precompiled
/// header, the modules that it imports), whose bodies are counted from one as
/// well. Empty for any other unit.
static std::string getHiddenBodyUnitTag(const ASTContext &Context) {
  const SourceManager &SM = Context.getSourceManager();
  const LangOptions &LangOpts = Context.getLangOpts();
  const Module *Unit = Context.getCurrentNamedModule();
  if (!Unit && !LangOpts.isCompilingModule() && !SM.loaded_sloc_entry_size())
    return "";
  std::string Tag = Unit ? Unit->getFullModuleName() : LangOpts.CurrentModule;
  if (!Tag.empty())
    Tag += '_';
  if (OptionalFileEntryRef Main = SM.getFileEntryRefForID(SM.getMainFileID()))
    Tag += llvm::sys::path::filename(Main->getName());
  for (char &C : Tag)
    if (!isAsciiIdentifierContinue(C))
      C = '_';
  return Tag;
}

/// The context that holds what a statement in \p DC declares: an expansion
/// statement and the body of a requires-expression are a part of the context
/// that they are in (the hidden function of a body as well, which
/// Sema::getFunctionLevelDeclContext does not stop at).
static const DeclContext *getContextOfBlock(const DeclContext *DC) {
  while (isa<ExpansionStmtDecl, RequiresExprBodyDecl, EnumDecl>(DC))
    DC = DC->getParent();
  return DC;
}

/// The implicit function that holds the block-scope declarations of a body
/// that is parsed where the current context cannot: the DeclContext of a
/// do-expression, or of a match expression, at namespace scope, in a default
/// member initializer, in a default argument.
static FunctionDecl *buildHiddenBodyContext(Sema &S, SourceLocation Loc) {
  ASTContext &Context = S.Context;
  // `void ()`, with a prototype: a local class declared in the body records
  // this as its enclosing function, and the Itanium mangler casts that
  // function's type to FunctionProtoType unconditionally.
  QualType FnTy = Context.getFunctionType(Context.VoidTy, {},
                                          FunctionProtoType::ExtProtoInfo());
  auto *SyntheticFD =
      FunctionDecl::Create(Context, S.CurContext, Loc, Loc,
                           &Context.Idents.get(FunctionDecl::DoExprBodyName),
                           FnTy, /*TInfo=*/nullptr, SC_None);
  SyntheticFD->setImplicit();
  // Parented in a class (the default-member-initializer case) it needs an
  // access specifier of its own, for the same assertion it exists to avoid.
  // It is never added to the class's lookup, so the value is immaterial.
  if (S.CurContext->isRecord())
    SyntheticFD->setAccess(AS_public);

  // Every body has this name and type, and what a body declares (a local
  // class, a variable with static storage duration in a local class) is named
  // by the function that it is in: two bodies would declare entities with one
  // name. What tells them apart is the declaration whose initializer holds the
  // body (its name is an ABI tag of the function, so that it is written in the
  // name of what the body declares), and the number that the body has among
  // those of the declaration (the mangler writes it after the name; the first
  // body has none). Neither depends on what else the translation unit has: the
  // bodies of an inline variable that two translation units include are the
  // same entities in both, whatever is included before them, and are not those
  // of another variable (nor of one that a precompiled header or a module made
  // before them).
  //
  // The function is inline where the body is the same code in each translation
  // unit and is told by what the name says (below): the initializer of an
  // inline or templated variable, a default member initializer. What the body
  // declares is then one entity for all of them, as it is when the function is
  // inline: the body is, in the way that matters for the linkage, the body of
  // an inline function. Otherwise the function is not inline, and what its body
  // declares has no linkage, as in a function that is not inline.
  std::string OwnerTag;
  if (!Context.getTargetInfo().getCXXABI().isMicrosoft()) {
    const NamedDecl *Owner = getHiddenBodyOwner(S);
    // The body is the same entity in each translation unit only if what names
    // it does not depend on what the translation unit has before it: the
    // declaration that has it is in the name (the one that an instantiation
    // makes is the instantiation of the declaration, which has the arguments of
    // the class, or of the variable template, in its name), or the body is
    // numbered by the class that has it (the order of the bodies of a class is
    // the order of its definition). A body that has neither (the initializer of
    // a variable that has no name to tell it by, a default argument of a
    // function that is not a member, anything that an instantiation makes and
    // has no declaration for) is not inline, and what it declares is of the
    // translation unit that has it.
    // (Nor is the body of a variable that has internal linkage: `static inline
    // int x` of this translation unit is not the `x` of another one.)
    bool HasInternalOwner = false;
    if (const auto *Var = dyn_cast_or_null<VarDecl>(Owner))
      HasInternalOwner =
          Var->getDeclContext()->getRedeclContext()->isFileContext() &&
          Var->getStorageClass() == SC_Static;
    // (A default argument of a specialization is made where the first call that
    // needs it is, which another translation unit has for another parameter:
    // its bodies are counted by themselves, and the parameter is in the name,
    // unless it is the last one, with the number that the ABI has for it.)
    const ParmVarDecl *Param =
        Owner ? nullptr : S.getParameterOfInstantiatedDefaultArgument();
    if (!HasInternalOwner &&
        (Owner || (S.CurContext->isRecord() && !S.inTemplateInstantiation())) &&
        std::get<0>(S.getCurrentMangleNumberContext(S.CurContext)))
      SyntheticFD->setImplicitlyInline();
    // (Counted with the blocks of the context, which only has them numbered
    // differently from a context without a do-expression, as it is; the bodies
    // of a declaration are counted by themselves. An export-declaration and a
    // linkage-specification are not in the name of what they have: the bodies
    // in them are counted with the others of the namespace.)
    MangleNumberingContext &Numbering =
        Owner || Param
            ? Context.getManglingNumberContext(
                  ASTContext::NeedExtraManglingDecl,
                  Owner ? Owner : static_cast<const NamedDecl *>(Param))
            : Context.getManglingNumberContext(
                  S.CurContext->getRedeclContext()->getPrimaryContext());
    if (Owner)
      OwnerTag = getHiddenBodyOwnerTag(Context, Owner);
    else if (Param) {
      unsigned Index = Param->getFunctionScopeIndex() + 1;
      unsigned NumParams =
          cast<FunctionDecl>(Param->getDeclContext())->getNumParams();
      if (Index < NumParams)
        OwnerTag = "d" + std::to_string(NumParams - Index - 1);
    } else if (!SyntheticFD->isInlined() &&
               !S.CurContext->getRedeclContext()->isFunctionOrMethod())
      OwnerTag = getHiddenBodyUnitTag(Context);
    if (!OwnerTag.empty()) {
      StringRef Tag = OwnerTag;
      SyntheticFD->addAttr(AbiTagAttr::CreateImplicit(Context, &Tag, 1));
    }
    Context.setManglingNumber(
        SyntheticFD,
        Numbering.getManglingNumber(static_cast<const BlockDecl *>(nullptr)));
  }

  // The initializer of a variable template is a dependent context that is not
  // a DeclContext (see DeclContext::isDependentContext), and what is declared
  // in a body that is not in one would be taken for a declaration of the
  // program: a local class that names a template parameter would be the one
  // class that every specialization uses, with the expressions that depend on
  // the parameter in its members. The function is the pattern of a function
  // template that has the parameters of the variable template, which makes what
  // is declared in it dependent; it is not a member of any context, as the
  // function is not. The function of the body of a specialization is a
  // specialization of such a function template, with the arguments of the
  // specialization: the members of what the body declares are instantiated with
  // them, and are told from those of the other specializations by them.
  const auto *Var = dyn_cast_or_null<VarDecl>(
      S.currentEvaluationContext().ManglingContextDecl);
  TemplateParameterList *Params = nullptr;
  const auto *Specialization =
      dyn_cast_or_null<VarTemplateSpecializationDecl>(Var);
  if (Var && !S.inTemplateInstantiation()) {
    if (const VarTemplateDecl *VT = Var->getDescribedVarTemplate())
      Params = VT->getTemplateParameters();
    else if (const auto *Partial =
                 dyn_cast<VarTemplatePartialSpecializationDecl>(Var))
      Params = Partial->getTemplateParameters();
  } else if (Specialization && S.inTemplateInstantiation() &&
             !Specialization->isExplicitSpecialization()) {
    auto Pattern = Specialization->getSpecializedTemplateOrPartial();
    if (const auto *Partial =
            Pattern.dyn_cast<VarTemplatePartialSpecializationDecl *>())
      Params = Partial->getTemplateParameters();
    else if (const auto *VT = Pattern.dyn_cast<VarTemplateDecl *>())
      Params = VT->getTemplateParameters();
  }
  // A body that is in the default argument of a function template, which is
  // parsed before the function is made (in the namespace that it is in, a
  // context that is not a dependent one), is in a dependent context all the
  // same: what it declares depends on the template parameters, and is made
  // again for each specialization. The function is the pattern of a function
  // template that has no parameters of its own, which is all it takes to tell
  // it from a function of the program; the specializations that need the
  // arguments find them in the function that the default argument is
  // instantiated in. (Only there: a default argument is not evaluated where it
  // is written. A match in the argument of an alias template, in a
  // noexcept-specifier or in any other expression that is evaluated when the
  // template is declared, when nothing in it depends on the parameters, is
  // selected there, which it cannot be when it is left to the instantiation.)
  // The same is a contract specifier of a function template, which is parsed
  // before the function is made, and is not evaluated where it is written
  // either: a local class that it declares ('struct L { T v; }') has the
  // template parameters in its members, and the layout of it was asked for
  // (by a call of a member) where it was in a context that is not a dependent
  // one.
  if (!Params && !S.inTemplateInstantiation() && S.getCurScope() &&
      !S.CurContext->isDependentContext() &&
      S.getTemplateDepth(S.getCurScope()) != 0 &&
      (isa_and_nonnull<ParmVarDecl>(
           S.currentEvaluationContext().ManglingContextDecl) ||
       S.getCurrentContractEntry()))
    Params = TemplateParameterList::Create(Context, Loc, Loc, {}, Loc,
                                           /*RequiresClause=*/nullptr);
  if (Params) {
    // (The pattern of a specialization is made for it, and nothing else has
    // it: the function template is only what the members of the local class
    // find the arguments by.)
    FunctionDecl *Pattern = SyntheticFD;
    if (S.inTemplateInstantiation()) {
      Pattern = FunctionDecl::Create(Context, S.CurContext, Loc, Loc,
                                     SyntheticFD->getDeclName(), FnTy,
                                     /*TInfo=*/nullptr, SC_None);
      Pattern->setImplicit();
      if (S.CurContext->isRecord())
        Pattern->setAccess(AS_public);
      // The name of a specialization is that of its template, with the tags
      // and the number of the body that the template has.
      Context.setManglingNumber(Pattern,
                                Context.getManglingNumber(SyntheticFD));
      if (!OwnerTag.empty()) {
        StringRef Tag = OwnerTag;
        Pattern->addAttr(AbiTagAttr::CreateImplicit(Context, &Tag, 1));
      }
    }
    auto *Template = FunctionTemplateDecl::Create(Context, S.CurContext, Loc,
                                                  SyntheticFD->getDeclName(),
                                                  Params, Pattern);
    Template->setImplicit();
    if (S.CurContext->isRecord())
      Template->setAccess(AS_public);
    Pattern->setDescribedFunctionTemplate(Template);
    if (S.inTemplateInstantiation()) {
      // A specialization that a module makes of a template of the global module
      // is the one that any other module makes of it, and so is its body: the
      // module that the functions belong to is that of the template, and not
      // the one that this translation unit happens to be.
      if (Module *M =
              Specialization->getSpecializedTemplate()->getOwningModule())
        for (Decl *D :
             {static_cast<Decl *>(SyntheticFD), static_cast<Decl *>(Pattern),
              static_cast<Decl *>(Template)})
          if (D->hasOwningModule())
            D->setLocalOwningModule(M);
      SyntheticFD->setFunctionTemplateSpecialization(
          Template,
          TemplateArgumentList::CreateCopy(
              Context,
              Specialization->getTemplateInstantiationArgs().asArray()),
          /*InsertPos=*/nullptr, TSK_ImplicitInstantiation);
    }
  }
  return SyntheticFD;
}

/// Whether the current context is a function that a default argument is parsed
/// or instantiated in: the variables that the body of a do-expression, or a
/// match, declares in the default argument would be variables of that function,
/// and it is the caller that evaluates the default argument. A lambda in it
/// would have to capture them, and a constant evaluation looks for them in the
/// frame of the function. It is parsed in the function that a lambda is in,
/// when it is the default argument of a parameter of the lambda: the scope of
/// the lambda is the current function scope, before the parameter list and
/// before the call operator that is not the context yet. It is instantiated in
/// the function that it is the default argument of. The lambda scope of a
/// generic lambda that is instantiated has no parameter list to be before
/// either (see RebuildLambdaScopeInfo), but its body is a function body: the
/// call operator is the context. What is in the body of a do-expression of the
/// default argument is in the function that holds that body.
bool Sema::isInDefaultArgumentOfFunction() {
  Sema &S = *this;
  if (isDoExprBodyContext(getContextOfBlock(S.CurContext)))
    return false;
  auto *LSI = dyn_cast_or_null<sema::LambdaScopeInfo>(S.getCurFunction());
  if (LSI && !LSI->AfterParameterList &&
      !(LSI->CallOperator && LSI->CallOperator->Encloses(S.CurContext)))
    return true;
  return getParameterOfInstantiatedDefaultArgument() != nullptr;
}

const ParmVarDecl *Sema::getParameterOfInstantiatedDefaultArgument() const {
  // (An operand of `sizeof` or `decltype` in the argument has a context that no
  // declaration is told for.)
  for (const ExpressionEvaluationContextRecord &Record :
       llvm::reverse(ExprEvalContexts)) {
    if (!Record.ManglingContextDecl)
      continue;
    const auto *Param = dyn_cast<ParmVarDecl>(Record.ManglingContextDecl);
    return Param && Param->hasUninstantiatedDefaultArg() &&
                   CurContext == Param->getDeclContext()
               ? Param
               : nullptr;
  }
  return nullptr;
}

Sema::MatchBodyContextRAII::MatchBodyContextRAII(Sema &S,
                                                 SourceLocation MatchLoc)
    : S(S), SavedContext(S.CurContext) {
  // A function body, a lambda body, the body of a do-expression (the context
  // of its own, hidden or not) already holds the variables. So does the body
  // of a requires-expression, a block or an expansion statement that is in one.
  //
  // A default argument is another matter (see isInDefaultArgumentOfFunction).
  if (!S.isInDefaultArgumentOfFunction() &&
      getContextOfBlock(S.CurContext)->isFunctionOrMethod())
    return;
  S.CurContext = buildHiddenBodyContext(S, MatchLoc);
}

void Sema::ActOnStartDoExpr(SourceLocation DoLoc, QualType ExplicitType,
                            unsigned TemplateDepth) {
  // The body forms a protected target for branch diagnostics: jumps may leave
  // it, but may not enter it from outside.
  setFunctionHasBranchProtectedScope();

  DoExprStackEntry Entry;
  Entry.DoLoc = DoLoc;
  Entry.TypeIsExplicit = !ExplicitType.isNull();
  Entry.ExplicitType = ExplicitType;
  Entry.ExplicitTypeInfo = nullptr;
  Entry.DeducedType = QualType();
  Entry.HasDependentDoReturn = false;
  Entry.TemplateDepth =
      TemplateDepth == ~0U ? getTemplateDepth(getCurScope()) : TemplateDepth;
  Entry.OuterScope = getCurScope();

  // Parsing the body has two independent prerequisites, and a do-expression
  // can be written in a context that supplies one but not the other.
  //
  // (1) A FunctionScopeInfo. PushCompoundScope (called by
  //     ParseCompoundStatementBody) asserts that there is one. At namespace
  //     scope (e.g. a constexpr variable initializer) there is none, so push a
  //     synthetic one and remember to pop it on close. This synthetic scope
  //     only matters for the few Sema checks that consult the function-scope
  //     info during body parsing; the body's `return`/`break`/`continue`
  //     lookup is driven by the parser's Scope tree, which we deliberately do
  //     not augment.
  if (FunctionScopes.empty()) {
    PushFunctionScope();
    Entry.PushedSyntheticFunctionScope = true;
  }

  // (2) A DeclContext that block-scope declarations can live in. A lambda body
  //     gets one from its call operator; a do-expression creates no function
  //     scope by design, so it has to supply one itself. This is a separate
  //     question from (1): while parsing a default member initializer or a
  //     default argument there *is* a function scope, but CurContext is the
  //     CXXRecordDecl, and a declaration in the body would be built as a
  //     member of the class -- which is wrong, and asserts outright for a
  //     const variable or a local class (AccessDeclContextCheck).
  //     The body of an expansion statement holds such declarations, and is a
  //     part of the function that the statement is in: a function of its own
  //     would have to capture the variables of that one.
  const DeclContext *BodyContext = CurContext;
  while (isa<ExpansionStmtDecl>(BodyContext))
    BodyContext = BodyContext->getParent();
  if (!BodyContext->isFunctionOrMethod() || isInDefaultArgumentOfFunction()) {
    FunctionDecl *SyntheticFD = buildHiddenBodyContext(*this, DoLoc);
    Entry.SavedContext = CurContext;
    CurContext = SyntheticFD;
  }
  Entry.FunctionScopeDepth = FunctionScopes.size();
  DoExprStack.push_back(Entry);
}

void Sema::ActOnDoExprExplicitType(TypeSourceInfo *ExplicitType) {
  assert(!DoExprStack.empty() &&
         "ActOnDoExprExplicitType without ActOnStartDoExpr");
  DoExprStackEntry &Entry = DoExprStack.back();
  Entry.TypeIsExplicit = ExplicitType;
  Entry.ExplicitType = ExplicitType ? ExplicitType->getType() : QualType();
  Entry.ExplicitTypeInfo = ExplicitType;
}

DeclResult Sema::ActOnDoExprInitCapture(Scope *S, IdentifierInfo *Id,
                                        SourceLocation IdLoc,
                                        SourceLocation EqLoc, Expr *Init) {
  assert(Init && "do-expression init-capture without an initializer");

  // `[name = init]` has `decltype((auto))` semantics: the capture's type is
  // `decltype((init))`, i.e. the value category of the initializer is preserved
  // (lvalue -> T&, xvalue -> T&&, prvalue -> T), exactly as if the initializer
  // were a parenthesized expression. ASTContext::getReferenceQualifiedType
  // implements that rule directly for non-dependent initializers; for dependent
  // ones we form a `decltype` type over the parenthesized initializer so the
  // same rule is re-applied at instantiation.
  QualType T;
  if (Init->isTypeDependent() || Init->isValueDependent()) {
    Expr *Paren =
        new (Context) ParenExpr(Init->getBeginLoc(), Init->getEndLoc(), Init);
    T = BuildDecltypeType(Paren, /*AsUnevaluated=*/false);
  } else {
    T = Context.getReferenceQualifiedType(Init);
  }

  TypeSourceInfo *TSI = Context.getTrivialTypeSourceInfo(T, IdLoc);
  VarDecl *VD =
      VarDecl::Create(Context, CurContext, IdLoc, IdLoc, Id, T, TSI, SC_None);
  // Mark this as a do-expression init-capture. Its lifetime extends to the end
  // of the enclosing full-expression, so the lifetime analysis must not treat a
  // reference into it like a reference into an ordinary block-scoped local.
  VD->setDoExprInitCapture(true);

  // Register the variable before initializing it (and before the next capture is
  // parsed) so later captures and the body can name it.
  PushOnScopeChains(VD, S);

  AddInitializerToDecl(VD, Init, /*DirectInit=*/false);
  FinalizeDeclaration(VD);

  if (VD->isInvalidDecl())
    return DeclResult(true);
  return VD;
}

StmtResult Sema::ActOnDoExprInitStmt(SourceLocation LParenLoc,
                                     SourceLocation RParenLoc,
                                     ArrayRef<Stmt *> InitStmts,
                                     ArrayRef<MaterializeTemporaryExpr *>
                                         LifetimeExtendTemps) {
  if (InitStmts.empty())
    return StmtEmpty();

  Stmt *InitStmt = CompoundStmt::Create(Context, InitStmts, FPOptionsOverride(),
                                        LParenLoc, RParenLoc);
  ActOnDoExprInitStmt(InitStmt, LifetimeExtendTemps);
  return InitStmt;
}

void Sema::ActOnDoExprInitStmt(
    Stmt *InitStmt, ArrayRef<MaterializeTemporaryExpr *> LifetimeExtendTemps) {
  if (InitStmt)
    setFunctionHasBranchProtectedScope();

  if (!LifetimeExtendTemps.empty()) {
    if (VarDecl *ExtendingVar = findFirstVarDecl(InitStmt)) {
      InitializedEntity Entity =
          InitializedEntity::InitializeVariable(ExtendingVar);
      for (auto *MTE : LifetimeExtendTemps)
        MTE->setExtendingDecl(ExtendingVar, Entity.allocateManglingNumber());
    }
  }

  if (InitStmt || !LifetimeExtendTemps.empty())
    Cleanup.setExprNeedsCleanups(true);
}

void Sema::ActOnDoExprError() {
  if (DoExprStack.empty())
    return;
  bool PoppedSynthetic = DoExprStack.back().PushedSyntheticFunctionScope;
  DeclContext *SavedContext = DoExprStack.back().SavedContext;
  DoExprStack.pop_back();
  if (PoppedSynthetic)
    PopFunctionScopeInfo();
  if (SavedContext)
    CurContext = SavedContext;
}

ExprResult Sema::ActOnDoExpr(SourceLocation DoLoc, SourceLocation LBraceLoc,
                             Stmt *InitStmt, Stmt *Body,
                             SourceLocation RBraceLoc,
                             TypeSourceInfo *ExplicitType) {
  return CheckUnexpandedParameterPacksAfterError(
      BuildDoExpr(DoLoc, LBraceLoc, InitStmt, Body, RBraceLoc, ExplicitType,
                  getTemplateDepth(getCurScope())));
}

ExprResult Sema::BuildDoExpr(SourceLocation DoLoc, SourceLocation LBraceLoc,
                             Stmt *InitStmt, Stmt *Body,
                             SourceLocation RBraceLoc,
                             TypeSourceInfo *ExplicitType,
                             unsigned TemplateDepth) {
  assert(!DoExprStack.empty() && "BuildDoExpr without ActOnStartDoExpr");
  DoExprStackEntry Entry = DoExprStack.pop_back_val();
  // Where the body has a function context of its own (it is not in a function
  // body) no function body is finished after it: its jumps are checked here,
  // as those of the body of a block are.
  if ((Entry.PushedSyntheticFunctionScope || Entry.SavedContext) &&
      getCurFunction()->NeedsScopeChecking() && !PP.isCodeCompletionEnabled() &&
      isa_and_nonnull<CompoundStmt>(Body))
    DiagnoseInvalidJumps(Body);
  if (Entry.PushedSyntheticFunctionScope)
    PopFunctionScopeInfo();
  if (Entry.SavedContext)
    CurContext = Entry.SavedContext;

  auto *Compound = cast<CompoundStmt>(Body);

  // A do_return already produced an unrecoverable deduction error; don't
  // pile on with a misleading "no do_return statements" diagnostic.
  if (Entry.DeductionFailed)
    return ExprError();

  QualType ResultType;
  bool BodyHadErrors = false;
  if (Entry.TypeIsExplicit &&
      !Entry.ExplicitType->getContainedAutoType()) {
    ResultType = Entry.ExplicitType;
  } else if (!Entry.DeducedType.isNull()) {
    ResultType = Entry.DeducedType;
  } else if (TemplateDepth > 0 || Entry.HasDependentDoReturn) {
    // Inside a template, defer: no do_return yet seen with a non-dependent
    // operand. Use a dependent placeholder.
    ResultType = Context.DependentTy;
  } else if (getLangOpts().DivergingExpressions &&
             isDivergingStmt(Compound, /*InDoExpr=*/true)) {
    // P3549: no `do_return` yields a value (any there are diverge), and the
    // body diverges: the do-expression diverges, with type std::noreturn_t.
    // With a placeholder type as written, deduce it from a std::noreturn_t.
    ResultType = Context.NoReturnTy;
    if (Entry.TypeIsExplicit) {
      OpaqueValueExpr Diverging(DoLoc, Context.NoReturnTy, VK_PRValue);
      sema::TemplateDeductionInfo Info(DoLoc);
      if (DeduceAutoType(Entry.ExplicitTypeInfo->getTypeLoc(), &Diverging,
                         Entry.DeducedType, Info) !=
          TemplateDeductionResult::Success) {
        Diag(DoLoc, diag::err_auto_fn_deduction_failure)
            << Entry.ExplicitType << Context.NoReturnTy;
        return ExprError();
      }
      ResultType = Entry.DeducedType;
    }
  } else if (Entry.TypeIsExplicit &&
             Entry.ExplicitType->getContainedAutoType()) {
    // No do_return statements: deduce against void, as if the body ended in
    // `do_return;` (mirrors the no-operand case in BuildDoReturnStmt). As
    // with functions, the type as written must be 'auto' or
    // 'decltype(auto)', possibly cv-qualified or constrained: 'auto*' and
    // the like cannot deduce from void.
    if (!Entry.ExplicitType->getAs<AutoType>()) {
      Diag(DoLoc, diag::err_do_expr_no_return_but_not_auto)
          << Entry.ExplicitType;
      return ExprError();
    }
    CXXScalarValueInitExpr VoidVal(Context.VoidTy, nullptr, DoLoc);
    sema::TemplateDeductionInfo Info(DoLoc);
    TemplateDeductionResult Res =
        DeduceAutoType(Entry.ExplicitTypeInfo->getTypeLoc(), &VoidVal,
                       Entry.DeducedType, Info);
    if (Res != TemplateDeductionResult::Success)
      return ExprError();
    ResultType = Entry.DeducedType;
  } else {
    // No do_return statements and no explicit type: the result is void, like
    // a function with a deduced return type and no return statements.
    ResultType = Context.VoidTy;
    // A co_return, co_yield or co_await that is dropped from the body (there
    // is no coroutine where it is) left it with no do_return: the error is what
    // was reported, and the use of the void that the body has left is not to be
    // reported too.
    BodyHadErrors = Entry.DroppedCoroutineStmt;
  }

  // The result is an object the do-expression creates, like the return value
  // of a function: its type must be complete and not abstract, and not an
  // array or a function type (neither can be returned). (A reference
  // or void creates no object.) The check also keeps MaybeBindToTemporary
  // below from looking up the destructor of an incomplete class.
  if (!ResultType->isDependentType() &&
      (ResultType->isArrayType() || ResultType->isFunctionType())) {
    Diag(DoLoc, diag::err_do_expr_array_or_function_result_type)
        << ResultType->isFunctionType() << ResultType;
    return ExprError();
  }
  if (!ResultType->isVoidType() && !ResultType->isDependentType() &&
      !ResultType->isReferenceType() &&
      (RequireCompleteType(DoLoc, ResultType,
                           diag::err_do_expr_incomplete_result_type) ||
       RequireNonAbstractType(DoLoc, ResultType,
                              diag::err_abstract_type_in_decl,
                              AbstractReturnType)))
    return ExprError();

  // Reachability: a do-expression with a non-void result type is ill-formed
  // if control can fall off the end of the body without exiting via
  // `do_return`, an outer-scope return/break/continue, a throw, or a
  // [[noreturn]] call. (Void do-expressions are like void functions:
  // falling off the end is fine.) Skip the check for dependent types so the
  // analysis runs on each instantiation rather than on the template. So does
  // the one of a body whose control flow depends on what is substituted (see
  // below).
  QualType TypeIfMayFallThrough;
  if (!ResultType->isVoidType() && !ResultType->isDependentType() &&
      doExprBodyMayFallThrough(*this, Compound, getConstevalIfKind(*this)))
    TypeIfMayFallThrough = ResultType;

  // Expressions can't have reference type. If the user wrote
  // `do -> T &` / `T &&`, the do-expression itself is a glvalue of T:
  // strip the reference for the stored type and pick the right value
  // category.
  ExprValueKind VK = VK_PRValue;
  if (const auto *Ref = ResultType->getAs<ReferenceType>()) {
    VK = isa<RValueReferenceType>(Ref) ? VK_XValue : VK_LValue;
    ResultType = Ref->getPointeeType();
  } else {
    // A prvalue of non-class, non-array type never has cv-qualified type
    // ([expr.type]p2) — e.g. `do -> const auto { do_return 42; }` is a
    // prvalue of type 'int', just like calling a function returning
    // 'const int'.
    ResultType = ResultType.getNonLValueExprType(Context);
  }

  if (InitStmt)
    Cleanup.setExprNeedsCleanups(true);

  // The diverging `do_return`s took no part in deducing the type; convert
  // their operands to it now.
  if (Entry.HasDivergingDoReturn && !ResultType->isDependentType())
    convertDivergingReturnOperands(
        Compound,
        VK == VK_LValue   ? Context.getLValueReferenceType(ResultType)
        : VK == VK_XValue ? Context.getRValueReferenceType(ResultType)
                          : ResultType,
        /*IsDoReturn=*/true);

  auto *Result = new (Context) DoExpr(
      InitStmt, Compound, ResultType, VK, ExplicitType, DoLoc, LBraceLoc,
      RBraceLoc, TemplateDepth,
      // A pack can also be named in the result type alone.
      Entry.ContainsUnexpandedParameterPack ||
          (Entry.ExplicitTypeInfo && Entry.ExplicitTypeInfo->getType()
                                         ->containsUnexpandedParameterPack()));

  // (What an or-pattern declares is substituted as well: its handler is
  // instantiated for the alternative that is selected, also outside of a
  // template.)
  if (!TypeIfMayFallThrough.isNull() &&
      ((!CurContext->isDependentContext() &&
        !Result->isInstantiationDependent()) ||
       DependentControlFlowFinder().TraverseStmt(Compound))) {
    Diag(RBraceLoc, diag::err_do_expr_falls_off_end) << TypeIfMayFallThrough;
    return ExprError();
  }

  // A deferred do_return operand that already contains errors makes the whole
  // do-expression erroneous, so callers (e.g. the constant evaluator) can tell
  // it apart from a valid value-dependent expression.
  if (Entry.HasErroneousDoReturn)
    Result->setContainsErrors();

  // A body that had an error and has no do_return is not of a type that its
  // use is to be checked against ("cannot initialize a variable of type 'int'
  // with an rvalue of type 'void'" is the cascade of the error that is
  // reported): the expression is a recovery expression, which has the do-expression
  // for what tools see and a type that nothing is checked against.
  if (BodyHadErrors) {
    Expr *Sub = Result;
    return CreateRecoveryExpr(DoLoc, RBraceLoc, ArrayRef<Expr *>(Sub));
  }

  // Apply the named return value optimization if every value-yielding
  // `do_return` in the body agreed on one candidate -- unless an outer-scope
  // `return` in the body already claimed that variable for the enclosing
  // function's return slot, which it cannot share with ours.
  if (const VarDecl *NRVOCandidate = Entry.NRVOCandidate.value_or(nullptr))
    if (!NRVOCandidate->isNRVOVariable())
      Result->setNRVOCandidate(NRVOCandidate);

  // A do-expression yielding a class prvalue produces a temporary that nobody
  // else owns, exactly like a function call does, so it needs the same
  // CXXBindTemporaryExpr to get it destroyed at the end of the full-expression.
  // Without it a discarded `(void)(do { do_return T{}; });` never runs ~T.
  // MaybeBindToTemporary is a no-op for the glvalue, void, dependent and
  // trivially-destructible cases.
  return MaybeBindToTemporary(Result);
}

StmtResult Sema::ActOnDoReturnStmt(SourceLocation DoReturnLoc, Expr *Operand,
                                   Scope *CurScope) {
  return BuildDoReturnStmt(DoReturnLoc, Operand);
}

StmtResult Sema::BuildDoReturnStmt(SourceLocation DoReturnLoc, Expr *Operand) {
  if (DoExprStack.empty()) {
    Diag(DoReturnLoc, diag::err_do_return_outside_do_expr);
    return StmtError();
  }

  DoExprStackEntry &Entry = DoExprStack.back();

  // Reject `do_return` that crossed a lambda / nested function-scope boundary.
  if (FunctionScopes.size() != Entry.FunctionScopeDepth) {
    Diag(DoReturnLoc, diag::err_do_return_crosses_function_scope);
    return StmtError();
  }

  // A pack named by the operand is either expanded by an expansion enclosing
  // the do-expression -- in which case this records the fact on the
  // do-expression, the way a lambda body does -- or it is genuinely unexpanded
  // and has to be diagnosed here, since no later step looks at the operand as a
  // whole. `return ts;` gets the same treatment from BuildReturnStmt.
  if (Operand && DiagnoseUnexpandedParameterPack(Operand, UPPC_Expression))
    return StmtError();

  // C++17: do_return statements in discarded statements are not considered when
  // deducing a do-expression's result type.
  if (ExprEvalContexts.back().isDiscardedStatementContext()) {
    if (Operand) {
      ExprResult ER =
          ActOnFinishFullExpr(Operand, DoReturnLoc, /*DiscardedValue=*/false);
      if (ER.isInvalid())
        return StmtError();
      Operand = ER.get();
    }
    return new (Context) DoReturnStmt(DoReturnLoc, Operand);
  }

  // Match function return type deduction: in a dependent context, do not
  // deduce the result type yet, even from non-dependent operands. Instantiation
  // will rebuild the live do_return statements and deduce from those.
  if ((Entry.TemplateDepth > 0 || isParsingExpansionStmtPattern(*this)) &&
      doExprHasDeducedResultType(Entry)) {
    Entry.HasDependentDoReturn = true;
    if (Operand && Operand->containsErrors())
      Entry.HasErroneousDoReturn = true;
    return new (Context) DoReturnStmt(DoReturnLoc, Operand);
  }

  if (!Operand) {
    // `do_return;` with no expression: only valid for void result.
    QualType ResultType =
        Entry.TypeIsExplicit && !Entry.ExplicitType->getContainedAutoType()
            ? Entry.ExplicitType
            : Entry.DeducedType;
    if (!ResultType.isNull() && !ResultType->isDependentType() &&
        !ResultType->isVoidType()) {
      Diag(DoReturnLoc, diag::err_do_return_missing_value);
      return StmtError();
    }
    if (Entry.TypeIsExplicit && Entry.ExplicitType->getContainedAutoType()) {
      // As with `return;` in a function with a deduced return type, the type
      // as written must be 'auto' or 'decltype(auto)', possibly cv-qualified
      // or constrained: 'auto*' and the like cannot deduce from void.
      if (!Entry.ExplicitType->getAs<AutoType>()) {
        Diag(DoReturnLoc, diag::err_do_return_void_but_not_auto)
            << Entry.ExplicitType;
        Entry.DeductionFailed = true;
        return StmtError();
      }
      CXXScalarValueInitExpr VoidVal(Context.VoidTy, nullptr, DoReturnLoc);
      sema::TemplateDeductionInfo Info(DoReturnLoc);
      TemplateDeductionResult Res =
          DeduceAutoType(Entry.ExplicitTypeInfo->getTypeLoc(), &VoidVal,
                         Entry.DeducedType, Info);
      if (Res != TemplateDeductionResult::Success)
        return StmtError();
    } else if (!Entry.TypeIsExplicit && Entry.DeducedType.isNull()) {
      Entry.DeducedType = Context.VoidTy;
    }
    return new (Context) DoReturnStmt(DoReturnLoc, nullptr);
  }

  // Defer typing for dependent operands; they'll be re-checked at template
  // instantiation via TreeTransform.
  if (Operand->isTypeDependent()) {
    Entry.HasDependentDoReturn = true;
    if (Operand && Operand->containsErrors())
      Entry.HasErroneousDoReturn = true;
    return new (Context) DoReturnStmt(DoReturnLoc, Operand);
  }

  // P3549: a diverging operand never yields a value. It takes no part in
  // deducing the type (BuildDoExpr converts it once the type is known), and
  // converts to any type as written. A [[noreturn]] call is treated as a
  // std::noreturn_t for that, whatever its declared type.
  if (getLangOpts().DivergingExpressions && Operand->isDiverging()) {
    bool VoidResult = Entry.TypeIsExplicit &&
                      !Entry.ExplicitType->getContainedAutoType() &&
                      Entry.ExplicitType->isVoidType();
    if (VoidResult) {
      if (!Operand->getType()->isVoidType())
        Operand = ImpCastExprToType(Operand, Context.VoidTy, CK_ToVoid).get();
      return new (Context) DoReturnStmt(DoReturnLoc, Operand);
    }
    if (!Operand->getType()->isNoReturnType())
      Operand =
          BuildNoReturnConversion(Operand, Context.NoReturnTy, VK_PRValue);
    if (doExprHasDeducedResultType(Entry)) {
      Entry.HasDivergingDoReturn = true;
      return new (Context) DoReturnStmt(DoReturnLoc, Operand);
    }
    // An explicit type: the ordinary initialization below converts it.
  }

  // Determine move-eligibility BEFORE applying any conversions, so that a
  // named local variable in `do_return r;` gets the same implicit-move
  // treatment as in `return r;` (C++20 [class.copy.elision]p3) -- but only for
  // a variable of the do-expression body itself
  // ([expr.prim.id.unqual]p15.4). Anything declared outside the body outlives
  // the do-expression and stays usable after it, so it is copied.
  // NamedReturnInfo has no default member initializers -- every other user
  // assigns it from getNamedReturnInfo unconditionally -- so value-initialize
  // it here, where the operand may not be a body local at all.
  NamedReturnInfo NRInfo = {};
  if (namesDoExprBodyLocal(Operand, Entry, getSourceManager()))
    NRInfo = getNamedReturnInfo(Operand);

  // Compute the result type. For deduced types, this is the operand's value
  // type after lvalue-to-rvalue/array-to-pointer/function-to-pointer
  // conversions on scalar operands; for class operands, the operand stays an
  // lvalue and the deduced type is its non-reference type.
  QualType ResultType;
  if (Entry.TypeIsExplicit && Entry.ExplicitType->getContainedAutoType()) {
    sema::TemplateDeductionInfo Info(Operand->getExprLoc());
    TemplateDeductionResult Res =
        DeduceAutoType(Entry.ExplicitTypeInfo->getTypeLoc(), Operand,
                       Entry.DeducedType, Info);
    switch (Res) {
    case TemplateDeductionResult::Success:
      break;
    case TemplateDeductionResult::AlreadyDiagnosed:
      return StmtError();
    case TemplateDeductionResult::Inconsistent:
      Diag(DoReturnLoc, diag::err_do_return_type_mismatch)
          << Info.SecondArg << Info.FirstArg;
      Entry.DeductionFailed = true;
      return StmtError();
    default:
      Diag(Operand->getExprLoc(), diag::err_auto_fn_deduction_failure)
          << Entry.ExplicitType << Operand->getType();
      return StmtError();
    }
    ResultType = Entry.DeducedType;
  } else if (Entry.TypeIsExplicit) {
    ResultType = Entry.ExplicitType;
  } else {
    QualType OperandType;
    if (Operand->getType()->isRecordType()) {
      // Don't apply lvalue-to-rvalue to class types — that would force a
      // copy/move and defeat NRVO/move-eligibility. Use the value type.
      //
      // Strip its top-level cv-qualification, though: [expr.prim.do] deduces
      // by the rules in [dcl.spec.auto.general], i.e. as if by `auto x = e;`,
      // and a by-value `auto` never deduces a cv-qualified type. Keeping it
      // made `do_return *p;` for a `const S *p` deduce `const S`, which then
      // conflicts with a later `do_return S{};` that a lambda unifies.
      // Deducing the type is a separate question from how the operand is
      // converted, so this costs the elision nothing.
      OperandType =
          Operand->getType().getNonReferenceType().getUnqualifiedType();
    } else {
      ExprResult Conv = DefaultFunctionArrayLvalueConversion(Operand);
      if (Conv.isInvalid())
        return StmtError();
      Operand = Conv.get();
      OperandType = Operand->getType();
    }

    if (Entry.DeducedType.isNull()) {
      Entry.DeducedType = OperandType;
    } else if (!Context.hasSameType(Entry.DeducedType, OperandType)) {
      Diag(DoReturnLoc, diag::err_do_return_type_mismatch)
          << OperandType << Entry.DeducedType;
      Entry.DeductionFailed = true;
      return StmtError();
    }
    ResultType = Entry.DeducedType;
  }

  // Initialize the do-expression's result from the operand. For reference
  // result types, this triggers the same lifetime checks as a function
  // returning a reference (so e.g. `do_return prvalue();` for a
  // reference-typed do-expression diagnoses the same dangling reference
  // that the equivalent IIFE would) — except that declarations OUTSIDE the
  // do-expression are not "stack memory being returned": they outlive the
  // do-expression, and any dangle through them is diagnosed where the
  // completed do-expression is consumed.
  // As in a function, the copy out of a named body local can be elided by
  // building the local in the result slot to begin with. Record the candidate
  // so BuildDoExpr can check that the whole body agrees on it; the call also
  // brings NRInfo to its final state for the initialization below, exactly as
  // BuildReturnStmt does.
  const VarDecl *NRVOCandidate = getCopyElisionCandidate(NRInfo, ResultType);
  if (!Entry.NRVOCandidate)
    Entry.NRVOCandidate = NRVOCandidate;
  else if (*Entry.NRVOCandidate != NRVOCandidate)
    Entry.NRVOCandidate = nullptr;

  InitializedEntity InitEntity = InitializedEntity::InitializeDoExprResult(
      DoReturnLoc, ResultType, Entry.OuterScope);
  ExprResult Init =
      PerformMoveOrCopyInitialization(InitEntity, NRInfo, Operand);
  if (Init.isInvalid())
    return StmtError();
  Operand = Init.get();

  return new (Context) DoReturnStmt(DoReturnLoc, Operand);
}
