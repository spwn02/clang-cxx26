//===--- ParentMap.cpp - Mappings from Stmts to their Parents ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines the ParentMap class.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ParentMap.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/StmtObjC.h"
#include "llvm/ADT/DenseMap.h"

using namespace clang;

typedef llvm::DenseMap<Stmt*, Stmt*> MapTy;

enum OpaqueValueMode {
  OV_Transparent,
  OV_Opaque
};

static void BuildParentMap(MapTy& M, Stmt* S,
                           OpaqueValueMode OVMode = OV_Transparent) {
  if (!S)
    return;

  switch (S->getStmtClass()) {
  case Stmt::PseudoObjectExprClass: {
    PseudoObjectExpr *POE = cast<PseudoObjectExpr>(S);
    Expr *SF = POE->getSyntacticForm();

    auto [Iter, Inserted] = M.try_emplace(SF, S);
    if (!Inserted) {
      // Nothing more to do in opaque mode if we are updating an existing map.
      if (OVMode == OV_Opaque)
        break;
      // Update the entry in transparent mode, and clear existing state.
      Iter->second = S;
      for (Stmt *SubStmt : S->children())
        M.erase(SubStmt);
    }
    BuildParentMap(M, SF, OV_Transparent);

    for (PseudoObjectExpr::semantics_iterator I = POE->semantics_begin(),
                                              E = POE->semantics_end();
         I != E; ++I) {
      M[*I] = S;
      BuildParentMap(M, *I, OV_Opaque);
    }
    break;
  }
  case Stmt::BinaryConditionalOperatorClass: {
    assert(OVMode == OV_Transparent && "Should not appear alongside OVEs");
    BinaryConditionalOperator *BCO = cast<BinaryConditionalOperator>(S);

    M[BCO->getCommon()] = S;
    BuildParentMap(M, BCO->getCommon(), OV_Transparent);

    M[BCO->getCond()] = S;
    BuildParentMap(M, BCO->getCond(), OV_Opaque);

    M[BCO->getTrueExpr()] = S;
    BuildParentMap(M, BCO->getTrueExpr(), OV_Opaque);

    M[BCO->getFalseExpr()] = S;
    BuildParentMap(M, BCO->getFalseExpr(), OV_Transparent);

    break;
  }
  case Stmt::OpaqueValueExprClass: {
    // FIXME: This isn't correct; it assumes that multiple OpaqueValueExprs
    // share a single source expression, but in the AST a single
    // OpaqueValueExpr is shared among multiple parent expressions.
    // The right thing to do is to give the OpaqueValueExpr its syntactic
    // parent, then not reassign that when traversing the semantic expressions.
    OpaqueValueExpr *OVE = cast<OpaqueValueExpr>(S);
    Expr *SrcExpr = OVE->getSourceExpr();
    auto [Iter, Inserted] = M.try_emplace(SrcExpr, S);
    // Force update in transparent mode.
    if (!Inserted && OVMode == OV_Transparent) {
      Iter->second = S;
      Inserted = true;
    }
    if (Inserted)
      BuildParentMap(M, SrcExpr, OV_Transparent);
    break;
  }
  case Stmt::MatchTestExprClass:
  case Stmt::CaseConditionExprClass: {
    // A test of a pattern (C++29, P2688) has no children that a traversal of
    // the statement reaches: its subject, its guard and the parts of the
    // statement that its instantiations own (the rest of the condition, the
    // handler, the increment) are held by the node.
    auto *Match = cast<MatchTestExpr>(S);
    auto Add = [&](Stmt *Child) {
      if (Child) {
        M[Child] = S;
        BuildParentMap(M, Child, OVMode);
      }
    };
    auto AddGuard = [&](const MatchGuard &Guard) {
      Add(Guard.Init);
      if (Guard.ConditionVariable)
        Add(Guard.ConditionVariable->getInit());
      Add(Guard.Condition);
    };
    if (VarDecl *HoldingVar = Match->getHoldingVar())
      Add(HoldingVar->getInit());
    Add(Match->getSubject());
    AddGuard(Match->getGuard());
    for (const MatchTestInstantiation &Instantiation :
         Match->getInstantiations()) {
      AddGuard(Instantiation.Guard);
      Add(Instantiation.Condition);
      Add(Instantiation.Handler);
      Add(Instantiation.Increment);
    }
    break;
  }
  case Stmt::MatchSelectExprClass: {
    // Likewise for a selection: the statements, the subject and the arms are
    // held by the node, and so are the arms that the expansion of a pattern
    // made.
    auto *Match = cast<MatchSelectExpr>(S);
    auto Add = [&](Stmt *Child) {
      if (Child) {
        M[Child] = S;
        BuildParentMap(M, Child, OVMode);
      }
    };
    auto AddGuard = [&](const MatchGuard &Guard) {
      Add(Guard.Init);
      if (Guard.ConditionVariable)
        Add(Guard.ConditionVariable->getInit());
      Add(Guard.Condition);
    };
    Add(Match->getInitStmt());
    if (VarDecl *HoldingVar = Match->getHoldingVar())
      Add(HoldingVar->getInit());
    Add(Match->getSubject());
    for (Stmt *Statement : Match->getPreamble())
      Add(Statement);
    for (const MatchCase &Case : Match->getCases()) {
      AddGuard(Case.Guard);
      Add(Case.Handler);
    }
    for (const MatchCaseInstantiation &Case : Match->getCaseInstantiations()) {
      AddGuard(Case.Guard);
      Add(Case.Handler);
    }
    break;
  }
  case Stmt::DeclStmtClass: {
    for (Stmt *SubStmt : S->children()) {
      if (SubStmt) {
        M[SubStmt] = S;
        BuildParentMap(M, SubStmt, OVMode);
      }
    }
    // The statement of an expansion statement (`template for`, C++26 P1306) is
    // held by its declaration, which is no child of the declaration statement.
    auto *DS = cast<DeclStmt>(S);
    if (DS->isSingleDecl())
      if (auto *ESD = dyn_cast<ExpansionStmtDecl>(DS->getSingleDecl()))
        if (Stmt *Expansion = ESD->getStmt()) {
          M[Expansion] = S;
          BuildParentMap(M, Expansion, OVMode);
        }
    break;
  }
  case Stmt::CXXIndeterminateExpansionStmtClass:
  case Stmt::CXXDestructurableExpansionStmtClass:
  case Stmt::CXXIterableExpansionStmtClass:
  case Stmt::CXXInitListExpansionStmtClass: {
    // What the control flow graph has of an expansion statement is its
    // init-statement, the declaration of the range (and of the iterator to the
    // begin of it) or of its decomposition that the instantiations refer to,
    // and the instantiations of the body, one for each element of the range.
    // None of them is a child of the
    // statement, whose children are the dependent pattern of the body.
    auto *Expansion = cast<CXXExpansionStmt>(S);
    auto Add = [&](Stmt *Child) {
      if (Child) {
        M[Child] = S;
        BuildParentMap(M, Child, OVMode);
      }
    };
    Add(Expansion->getInit());
    if (Expansion->hasDependentSize())
      break;
    const Expr *Select = Expansion->getExpansionVariable()->getInit();
    if (const auto *WithCleanups = dyn_cast_or_null<ExprWithCleanups>(Select))
      Select = WithCleanups->getSubExpr();
    if (const auto *Destructurable =
            dyn_cast_or_null<CXXDestructurableExpansionSelectExpr>(Select))
      Add(Destructurable->getDecompositionDecl()->getInit());
    else if (const auto *Iterable =
                 dyn_cast_or_null<CXXIterableExpansionSelectExpr>(Select)) {
      Add(Iterable->getRangeVar()->getInit());
      if (VarDecl *Begin = Iterable->getBeginVar())
        Add(Begin->getInit());
    }
    for (unsigned I = 0, N = Expansion->getNumInstantiations(); I != N; ++I)
      Add(Expansion->getInstantiation(I));
    break;
  }
  case Stmt::CapturedStmtClass:
    for (Stmt *SubStmt : S->children()) {
      if (SubStmt) {
        M[SubStmt] = S;
        BuildParentMap(M, SubStmt, OVMode);
      }
    }
    if (Stmt *SubStmt = cast<CapturedStmt>(S)->getCapturedStmt()) {
      M[SubStmt] = S;
      BuildParentMap(M, SubStmt, OVMode);
    }
    break;
  default:
    for (Stmt *SubStmt : S->children()) {
      if (SubStmt) {
        M[SubStmt] = S;
        BuildParentMap(M, SubStmt, OVMode);
      }
    }
    break;
  }
}

ParentMap::ParentMap(Stmt *S) : Impl(nullptr) {
  if (S) {
    MapTy *M = new MapTy();
    BuildParentMap(*M, S);
    Impl = M;
  }
}

ParentMap::~ParentMap() {
  delete (MapTy*) Impl;
}

void ParentMap::addStmt(Stmt* S) {
  if (S) {
    BuildParentMap(*(MapTy*) Impl, S);
  }
}

void ParentMap::setParent(const Stmt *S, const Stmt *Parent) {
  assert(S);
  assert(Parent);
  MapTy *M = reinterpret_cast<MapTy *>(Impl);
  M->insert(std::make_pair(const_cast<Stmt *>(S), const_cast<Stmt *>(Parent)));
}

Stmt* ParentMap::getParent(Stmt* S) const {
  MapTy* M = (MapTy*) Impl;
  return M->lookup(S);
}

Stmt *ParentMap::getParentIgnoreParens(Stmt *S) const {
  do {
    S = getParent(S);
  } while (isa_and_nonnull<ParenExpr>(S));
  return S;
}

Stmt *ParentMap::getParentIgnoreParenCasts(Stmt *S) const {
  do {
    S = getParent(S);
  }
  while (S && (isa<ParenExpr>(S) || isa<CastExpr>(S)));

  return S;
}

Stmt *ParentMap::getParentIgnoreParenImpCasts(Stmt *S) const {
  do {
    S = getParent(S);
  } while (isa_and_nonnull<Expr>(S) &&
           cast<Expr>(S)->IgnoreParenImpCasts() != S);

  return S;
}

Stmt *ParentMap::getOuterParenParent(Stmt *S) const {
  Stmt *Paren = nullptr;
  while (isa<ParenExpr>(S)) {
    Paren = S;
    S = getParent(S);
  };
  return Paren;
}

bool ParentMap::isConsumedExpr(Expr* E) const {
  Stmt *P = getParent(E);
  Stmt *DirectChild = E;

  // Ignore parents that don't guarantee consumption.
  while (P && (isa<ParenExpr>(P) || isa<CastExpr>(P) ||
               isa<FullExpr>(P))) {
    DirectChild = P;
    P = getParent(P);
  }

  if (!P)
    return false;

  switch (P->getStmtClass()) {
    default:
      return isa<Expr>(P);
    case Stmt::DeclStmtClass:
      return true;
    case Stmt::BinaryOperatorClass: {
      BinaryOperator *BE = cast<BinaryOperator>(P);
      // If it is a comma, only the right side is consumed.
      // If it isn't a comma, both sides are consumed.
      return BE->getOpcode()!=BO_Comma ||DirectChild==BE->getRHS();
    }
    case Stmt::ForStmtClass:
      return DirectChild == cast<ForStmt>(P)->getCond();
    case Stmt::WhileStmtClass:
      return DirectChild == cast<WhileStmt>(P)->getCond();
    case Stmt::DoStmtClass:
      return DirectChild == cast<DoStmt>(P)->getCond();
    case Stmt::IfStmtClass:
      return DirectChild == cast<IfStmt>(P)->getCond();
    case Stmt::IndirectGotoStmtClass:
      return DirectChild == cast<IndirectGotoStmt>(P)->getTarget();
    case Stmt::SwitchStmtClass:
      return DirectChild == cast<SwitchStmt>(P)->getCond();
    case Stmt::ObjCForCollectionStmtClass:
      return DirectChild == cast<ObjCForCollectionStmt>(P)->getCollection();
    case Stmt::ReturnStmtClass:
      return true;
  }
}

