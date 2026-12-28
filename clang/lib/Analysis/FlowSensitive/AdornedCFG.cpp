//===- AdornedCFG.cpp ---------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines an `AdornedCFG` class that is used by dataflow analyses
//  that run over Control-Flow Graphs (CFGs).
//
//===----------------------------------------------------------------------===//

#include "clang/Analysis/FlowSensitive/AdornedCFG.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Stmt.h"
#include "clang/Analysis/CFG.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Error.h"
#include <utility>

namespace clang {
namespace dataflow {

/// Fills `StmtToBlock` with a map from statements to basic blocks that contain
/// them. A statement that is held by several blocks (see
/// `StmtToBlockMap::lookupAll()`) has one entry in `StmtToBlocks` with all of
/// them.
static void buildStmtToBasicBlockMap(
    const CFG &Cfg, llvm::DenseMap<const Stmt *, const CFGBlock *> &StmtToBlock,
    llvm::DenseMap<const Stmt *, llvm::SmallVector<const CFGBlock *, 2>>
        &StmtToBlocks) {
  // Notes that `S`, which `Known` holds, is held by `Other` as well.
  auto NoteShared = [&StmtToBlocks](const Stmt *S, const CFGBlock *Known,
                                    const CFGBlock *Other) {
    llvm::SmallVector<const CFGBlock *, 2> &Blocks = StmtToBlocks[S];
    if (Blocks.empty())
      Blocks.push_back(Known);
    if (!llvm::is_contained(Blocks, Other))
      Blocks.push_back(Other);
  };

  for (const CFGBlock *Block : Cfg) {
    if (Block == nullptr)
      continue;

    for (const CFGElement &Element : *Block) {
      auto Stmt = Element.getAs<CFGStmt>();
      if (!Stmt)
        continue;

      auto [It, Inserted] = StmtToBlock.try_emplace(Stmt->getStmt(), Block);
      if (!Inserted && It->second != Block) {
        NoteShared(Stmt->getStmt(), It->second, Block);
        It->second = Block;
      }
    }
  }
  // Some terminator conditions don't appear as a `CFGElement` anywhere else -
  // for example, this is true if the terminator condition is a `&&` or `||`
  // operator.
  // We associate these conditions with the block the terminator appears in,
  // but only if the condition has not already appeared as a regular
  // `CFGElement`. (The `try_emplace()` below does nothing if the key already
  // exists in the map.)
  llvm::SmallPtrSet<const Stmt *, 8> TerminatorConds;
  for (const CFGBlock *Block : Cfg) {
    if (Block == nullptr)
      continue;
    if (const Stmt *TerminatorCond = Block->getTerminatorCondition()) {
      auto [It, Inserted] = StmtToBlock.try_emplace(TerminatorCond, Block);
      if (Inserted)
        TerminatorConds.insert(TerminatorCond);
      else if (It->second != Block && TerminatorConds.contains(TerminatorCond))
        NoteShared(TerminatorCond, It->second, Block);
    }
  }
  // Terminator statements typically don't appear as a `CFGElement` anywhere
  // else, so we want to associate them with the block that they terminate.
  // However, there are some important special cases:
  // -  The conditional operator is a type of terminator, but it also appears
  //    as a regular `CFGElement`, and we want to associate it with the block
  //    in which it appears as a `CFGElement`.
  // -  The `&&` and `||` operators are types of terminators, but like the
  //    conditional operator, they can appear as a regular `CFGElement` or
  //    as a terminator condition (see above).
  // We process terminators last to make sure that we only associate them with
  // the block they terminate if they haven't previously occurred as a regular
  // `CFGElement` or as a terminator condition.
  llvm::SmallPtrSet<const Stmt *, 8> TerminatorStmts;
  for (const CFGBlock *Block : Cfg) {
    if (Block == nullptr)
      continue;
    if (const Stmt *TerminatorStmt = Block->getTerminatorStmt()) {
      auto [It, Inserted] = StmtToBlock.try_emplace(TerminatorStmt, Block);
      if (Inserted)
        TerminatorStmts.insert(TerminatorStmt);
      else if (It->second != Block && TerminatorStmts.contains(TerminatorStmt))
        NoteShared(TerminatorStmt, It->second, Block);
    }
  }
}

/// Returns the number of edges of the shortest path from `From` to the block
/// with ID `ToID`, or `Limit` if there is none that is shorter than `Limit`.
static unsigned distanceToBlock(const CFGBlock &From, unsigned ToID,
                                unsigned Limit) {
  llvm::SmallPtrSet<const CFGBlock *, 16> Seen;
  llvm::SmallVector<const CFGBlock *, 8> Level{&From}, Next;
  Seen.insert(&From);
  for (unsigned Distance = 0; Distance < Limit && !Level.empty(); ++Distance) {
    Next.clear();
    for (const CFGBlock *Block : Level) {
      if (Block->getBlockID() == ToID)
        return Distance;
      for (const CFGBlock *Succ : Block->succs())
        if (Succ && Seen.insert(Succ).second)
          Next.push_back(Succ);
    }
    std::swap(Level, Next);
  }
  return Limit;
}

/// Returns the one of `Candidates` (blocks that hold the same statement) that
/// is nearest to the block with ID `UserID` on the paths that lead to it.
static const CFGBlock *
nearestBlockBefore(llvm::ArrayRef<const CFGBlock *> Candidates,
                   unsigned UserID) {
  const CFGBlock *Best = nullptr;
  unsigned BestDistance = ~0u;
  for (const CFGBlock *Candidate : Candidates) {
    unsigned Distance = distanceToBlock(*Candidate, UserID, BestDistance);
    if (Distance < BestDistance) {
      Best = Candidate;
      BestDistance = Distance;
    }
  }
  // No candidate leads to the user (a block that is not reachable from the
  // entry, for example): any of them.
  return Best ? Best : Candidates.back();
}

static llvm::BitVector findReachableBlocks(const CFG &Cfg) {
  llvm::BitVector BlockReachable(Cfg.getNumBlockIDs(), false);

  llvm::SmallVector<const CFGBlock *> BlocksToVisit;
  BlocksToVisit.push_back(&Cfg.getEntry());
  while (!BlocksToVisit.empty()) {
    const CFGBlock *Block = BlocksToVisit.back();
    BlocksToVisit.pop_back();

    if (BlockReachable[Block->getBlockID()])
      continue;

    BlockReachable[Block->getBlockID()] = true;

    for (const CFGBlock *Succ : Block->succs())
      if (Succ)
        BlocksToVisit.push_back(Succ);
  }

  return BlockReachable;
}

static llvm::DenseSet<const CFGBlock *>
buildContainsExprConsumedInDifferentBlock(
    const CFG &Cfg, const internal::StmtToBlockMap &StmtToBlock) {
  llvm::DenseSet<const CFGBlock *> Result;

  auto CheckChildExprs =
      [&Result,
       &StmtToBlock](const Stmt *S, const CFGBlock *Block,
                     const llvm::SmallPtrSetImpl<const Stmt *> &StmtsOfBlock) {
        for (const Stmt *Child : S->children()) {
          if (!isa_and_nonnull<Expr>(Child))
            continue;
          // The same statement can be an element of more than one block: the
          // blocks of an expanded case condition (C++29, P2688) with an
          // or-pattern repeat the elements of the pattern, the rest of the
          // condition and the handler. The child that is an element of the
          // block that consumes it is evaluated in that block, and is not
          // consumed in a different block.
          if (StmtsOfBlock.contains(Child))
            continue;
          // A child that is shared by several parts of the function is
          // consumed by the parent of its part, which is the nearest one of the
          // blocks that hold it on the paths that lead to this block.
          llvm::ArrayRef<const CFGBlock *> ChildBlocks =
              StmtToBlock.lookupAll(*Child);
          const CFGBlock *ChildBlock =
              ChildBlocks.size() > 1
                  ? nearestBlockBefore(ChildBlocks, Block->getBlockID())
                  : StmtToBlock.lookup(*Child);
          if (ChildBlock != Block)
            Result.insert(ChildBlock);
        }
      };

  for (const CFGBlock *Block : Cfg) {
    if (Block == nullptr)
      continue;

    llvm::SmallPtrSet<const Stmt *, 16> StmtsOfBlock;
    for (const CFGElement &Element : *Block)
      if (auto S = Element.getAs<CFGStmt>())
        StmtsOfBlock.insert(S->getStmt());

    for (const CFGElement &Element : *Block)
      if (auto S = Element.getAs<CFGStmt>())
        CheckChildExprs(S->getStmt(), Block, StmtsOfBlock);

    if (const Stmt *TerminatorCond = Block->getTerminatorCondition())
      CheckChildExprs(TerminatorCond, Block, StmtsOfBlock);
  }

  return Result;
}

namespace internal {

StmtToBlockMap::StmtToBlockMap(const CFG &Cfg) {
  buildStmtToBasicBlockMap(Cfg, StmtToBlock, StmtToBlocks);
}

} // namespace internal

const CFGBlock *AdornedCFG::blockForStmt(const Stmt &S,
                                         unsigned UserBlockID) const {
  llvm::ArrayRef<const CFGBlock *> Blocks = StmtToBlock.lookupAll(S);
  if (Blocks.size() < 2)
    return StmtToBlock.lookup(S);
  return nearestBlockBefore(Blocks, UserBlockID);
}

llvm::Expected<AdornedCFG> AdornedCFG::build(const FunctionDecl &Func) {
  if (!Func.doesThisDeclarationHaveABody())
    return llvm::createStringError(
        std::make_error_code(std::errc::invalid_argument),
        "Cannot analyze function without a body");

  return build(Func, *Func.getBody(), Func.getASTContext());
}

llvm::Expected<AdornedCFG> AdornedCFG::build(const Decl &D, Stmt &S,
                                             ASTContext &C) {
  if (D.isTemplated())
    return llvm::createStringError(
        std::make_error_code(std::errc::invalid_argument),
        "Cannot analyze templated declarations");

  // The shape of certain elements of the AST can vary depending on the
  // language. We currently only support C++.
  if (!C.getLangOpts().CPlusPlus || C.getLangOpts().ObjC)
    return llvm::createStringError(
        std::make_error_code(std::errc::invalid_argument),
        "Can only analyze C++");

  CFG::BuildOptions Options;
  Options.PruneTriviallyFalseEdges = true;
  Options.AddImplicitDtors = true;
  Options.AddTemporaryDtors = true;
  Options.AddInitializers = true;
  Options.AddCXXDefaultInitExprInCtors = true;
  Options.AddLifetime = true;

  // Ensure that all sub-expressions in basic blocks are evaluated.
  Options.setAllAlwaysAdd();

  auto Cfg = CFG::buildCFG(&D, &S, &C, Options);
  if (Cfg == nullptr)
    return llvm::createStringError(
        std::make_error_code(std::errc::invalid_argument),
        "CFG::buildCFG failed");

  internal::StmtToBlockMap StmtToBlock(*Cfg);

  llvm::BitVector BlockReachable = findReachableBlocks(*Cfg);

  llvm::DenseSet<const CFGBlock *> ContainsExprConsumedInDifferentBlock =
      buildContainsExprConsumedInDifferentBlock(*Cfg, StmtToBlock);

  return AdornedCFG(D, std::move(Cfg), std::move(StmtToBlock),
                    std::move(BlockReachable),
                    std::move(ContainsExprConsumedInDifferentBlock));
}

} // namespace dataflow
} // namespace clang
