//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "StandaloneEmptyCheck.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/ExpandedCaseCondition.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/Stmt.h"
#include "clang/AST/StmtCXX.h"
#include "clang/AST/StmtObjC.h"
#include "clang/AST/StmtOpenACC.h"
#include "clang/AST/StmtOpenMP.h"
#include "clang/AST/Type.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Lex/Lexer.h"
#include "clang/Sema/HeuristicResolver.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/Casting.h"
#include <vector>

namespace clang::tidy::bugprone {

using ast_matchers::BoundNodes;
using ast_matchers::callee;
using ast_matchers::callExpr;
using ast_matchers::classTemplateDecl;
using ast_matchers::cxxMemberCallExpr;
using ast_matchers::cxxMethodDecl;
using ast_matchers::expr;
using ast_matchers::functionDecl;
using ast_matchers::hasAncestor;
using ast_matchers::hasName;
using ast_matchers::hasParent;
using ast_matchers::ignoringImplicit;
using ast_matchers::ignoringParenImpCasts;
using ast_matchers::MatchFinder;
using ast_matchers::optionally;
using ast_matchers::returns;
using ast_matchers::stmt;
using ast_matchers::stmtExpr;
using ast_matchers::unless;
using ast_matchers::voidType;

static const Expr *getCondition(const BoundNodes &Nodes,
                                const StringRef NodeId) {
  const auto *If = Nodes.getNodeAs<IfStmt>(NodeId);
  if (If != nullptr)
    return If->getCond();

  const auto *For = Nodes.getNodeAs<ForStmt>(NodeId);
  if (For != nullptr)
    return For->getCond();

  const auto *While = Nodes.getNodeAs<WhileStmt>(NodeId);
  if (While != nullptr)
    return While->getCond();

  const auto *Do = Nodes.getNodeAs<DoStmt>(NodeId);
  if (Do != nullptr)
    return Do->getCond();

  const auto *Switch = Nodes.getNodeAs<SwitchStmt>(NodeId);
  if (Switch != nullptr)
    return Switch->getCond();

  return nullptr;
}

/// Whether \p Operand is the condition \p Cond of its parent statement, or the
/// rest of the condition after a case condition that was expanded into
/// instantiations (`w.empty()` in `if (case [0, int v] or [int v, 0] = p and
/// w.empty())`): the rest belongs to the instantiations, and its parent is the
/// statement rather than the `&&` that joins it to the case condition in the
/// plain form.
static bool isCondition(const Expr *Cond, const Stmt *Operand) {
  if (Cond == nullptr)
    return false;
  return Cond == Operand ||
         llvm::is_contained(getExpandedCaseCondition(Cond).Continuations,
                            Operand);
}

/// Whether \p Parent, a statement that is not an expression, uses the value of
/// \p Operand, one of its operands, rather than discarding it.
static bool consumesOperand(const Stmt *Parent, const Expr *Operand) {
  if (Parent == nullptr)
    return false;

  // A statement whose expression operand is a used value: `return`,
  // `do_return`, `co_return`, an asm operand, a contract assertion, an SEH
  // `__except` filter, and the Objective-C `@throw` and `@synchronized`.
  if (isa<ReturnStmt, DoReturnStmt, CoreturnStmt, AsmStmt, ContractStmt,
          SEHExceptStmt, ObjCAtThrowStmt, ObjCAtSynchronizedStmt>(Parent))
    return true;

  // `for (id x in empty(w))` uses the collection; the body is a statement of
  // its own.
  if (const auto *ForCollection = dyn_cast<ObjCForCollectionStmt>(Parent))
    return ForCollection->getCollection() == Operand;

  // An OpenMP or OpenACC directive has two kinds of children: the operands of
  // its clauses (`if(v.empty())`), which are used, and the statement it
  // applies to, which can itself be an expression statement whose result is
  // discarded (`#pragma omp critical` followed by `v.empty();`).
  if (const auto *OMP = dyn_cast<OMPExecutableDirective>(Parent))
    return !OMP->hasAssociatedStmt() || OMP->getAssociatedStmt() != Operand;
  // The associated statement of an OpenACC construct is its only child; a
  // clause is not a child, so the operand of one is not in the list. The
  // children are asked of the statement: OpenACCConstructStmt::children() is not
  // virtual and is empty, and dyn_cast to the class that has the statement is
  // always null (its classof says no).
  if (isa<OpenACCComputeConstruct, OpenACCLoopConstruct,
          OpenACCCombinedConstruct, OpenACCDataConstruct,
          OpenACCHostDataConstruct, OpenACCAtomicConstruct>(Parent))
    return !llvm::is_contained(Parent->children(), Operand);
  // The other constructs have no associated statement: their children are the
  // operands of the construct itself (`wait(devnum: n : queues: q)`).
  if (isa<OpenACCConstructStmt>(Parent))
    return true;

  return false;
}

/// The non-const members of \p Record named `clear` that take no arguments.
///
/// The class of the argument of a non-member `empty` need not be complete: the
/// call binds a reference, so a specialization of a class template that
/// nothing else needed is declared and never instantiated, and a class that was
/// only declared has no definition. Members are not looked up in a class
/// that has no definition (the lookup asserts on one): it is not known whether
/// the class has a `clear`, and the result of `empty` is reported without
/// suggesting it.
static std::vector<const NamedDecl *> lookupClear(CXXRecordDecl *Record) {
  if (!Record->hasDefinition())
    return {};
  ASTContext &Context = Record->getASTContext();
  const DeclarationName Name =
      Context.DeclarationNames.getIdentifier(&Context.Idents.get("clear"));
  return HeuristicResolver(Context).lookupDependentName(
      Record, Name, [](const NamedDecl *ND) {
        return isa<CXXMethodDecl>(ND) &&
               llvm::cast<CXXMethodDecl>(ND)->getMinRequiredArguments() == 0 &&
               !llvm::cast<CXXMethodDecl>(ND)->isConst();
      });
}

void StandaloneEmptyCheck::registerMatchers(ast_matchers::MatchFinder *Finder) {
  // Ignore empty calls in a template definition which fall under callExpr
  // non-member matcher even if they are methods.
  const auto NonMemberMatcher = expr(ignoringImplicit(ignoringParenImpCasts(
      callExpr(
          hasParent(stmt(optionally(hasParent(stmtExpr().bind("stexpr"))))
                        .bind("parent")),
          unless(hasAncestor(classTemplateDecl())),
          callee(functionDecl(hasName("empty"), unless(returns(voidType())))))
          .bind("empty"))));
  const auto MemberMatcher =
      expr(ignoringImplicit(ignoringParenImpCasts(cxxMemberCallExpr(
               hasParent(stmt(optionally(hasParent(stmtExpr().bind("stexpr"))))
                             .bind("parent")),
               callee(cxxMethodDecl(hasName("empty"),
                                    unless(returns(voidType()))))))))
          .bind("empty");

  Finder->addMatcher(MemberMatcher, this);
  Finder->addMatcher(NonMemberMatcher, this);
}

void StandaloneEmptyCheck::check(const MatchFinder::MatchResult &Result) {
  // Skip if the parent node is Expr.
  if (Result.Nodes.getNodeAs<Expr>("parent"))
    return;

  const auto *PParentStmtExpr = Result.Nodes.getNodeAs<Expr>("stexpr");
  const auto *ParentCompStmt = Result.Nodes.getNodeAs<CompoundStmt>("parent");
  const auto *ParentCond = getCondition(Result.Nodes, "parent");
  const auto *Parent = Result.Nodes.getNodeAs<Stmt>("parent");

  if (const auto *MemberCall =
          Result.Nodes.getNodeAs<CXXMemberCallExpr>("empty")) {
    // Skip if it's a condition of the parent statement.
    if (isCondition(ParentCond, MemberCall->getExprStmt()))
      return;
    // Skip if it's the last statement in the GNU extension
    // statement expression.
    if (PParentStmtExpr && ParentCompStmt &&
        ParentCompStmt->body_back() == MemberCall->getExprStmt())
      return;
    // Skip if it's the operand of a statement that uses its value, such as
    // `return`, `do_return`, `co_return`, an asm operand, a contract assertion
    // or a clause of an OpenMP or OpenACC directive.
    if (consumesOperand(Parent, MemberCall))
      return;

    const SourceLocation MemberLoc = MemberCall->getBeginLoc();
    const SourceLocation ReplacementLoc = MemberCall->getExprLoc();
    const SourceRange ReplacementRange =
        SourceRange(ReplacementLoc, ReplacementLoc);

    auto Candidates = lookupClear(MemberCall->getRecordDecl());

    const bool HasClear = !Candidates.empty();
    if (HasClear) {
      const auto *Clear = llvm::cast<CXXMethodDecl>(Candidates.at(0));
      const QualType RangeType =
          MemberCall->getImplicitObjectArgument()->getType();
      const bool QualifierIncompatible =
          (!Clear->isVolatile() && RangeType.isVolatileQualified()) ||
          RangeType.isConstQualified();
      if (!QualifierIncompatible) {
        diag(MemberLoc,
             "ignoring the result of 'empty()'; did you mean 'clear()'? ")
            << FixItHint::CreateReplacement(ReplacementRange, "clear");
        return;
      }
    }

    diag(MemberLoc, "ignoring the result of 'empty()'");

  } else if (const auto *NonMemberCall =
                 Result.Nodes.getNodeAs<CallExpr>("empty")) {
    if (isCondition(ParentCond, NonMemberCall->getExprStmt()))
      return;
    if (PParentStmtExpr && ParentCompStmt &&
        ParentCompStmt->body_back() == NonMemberCall->getExprStmt())
      return;
    if (consumesOperand(Parent, NonMemberCall))
      return;
    if (NonMemberCall->getNumArgs() != 1)
      return;

    const SourceLocation NonMemberLoc = NonMemberCall->getExprLoc();
    const SourceLocation NonMemberEndLoc = NonMemberCall->getEndLoc();

    const Expr *Arg = NonMemberCall->getArg(0);
    CXXRecordDecl *ArgRecordDecl = Arg->getType()->getAsCXXRecordDecl();
    if (ArgRecordDecl == nullptr)
      return;

    auto Candidates = lookupClear(ArgRecordDecl);

    const bool HasClear = !Candidates.empty();

    if (HasClear) {
      const auto *Clear = llvm::cast<CXXMethodDecl>(Candidates.at(0));
      const bool QualifierIncompatible =
          (!Clear->isVolatile() && Arg->getType().isVolatileQualified()) ||
          Arg->getType().isConstQualified();
      if (!QualifierIncompatible) {
        const std::string ReplacementText =
            std::string(Lexer::getSourceText(
                CharSourceRange::getTokenRange(Arg->getSourceRange()),
                *Result.SourceManager, getLangOpts())) +
            ".clear()";
        const SourceRange ReplacementRange =
            SourceRange(NonMemberLoc, NonMemberEndLoc);
        diag(NonMemberLoc,
             "ignoring the result of '%0'; did you mean 'clear()'?")
            << llvm::dyn_cast<NamedDecl>(NonMemberCall->getCalleeDecl())
                   ->getQualifiedNameAsString()
            << FixItHint::CreateReplacement(ReplacementRange, ReplacementText);
        return;
      }
    }

    diag(NonMemberLoc, "ignoring the result of '%0'")
        << llvm::dyn_cast<NamedDecl>(NonMemberCall->getCalleeDecl())
               ->getQualifiedNameAsString();
  }
}

} // namespace clang::tidy::bugprone
