//===-- AdornedCFG.h ------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file defines an AdornedCFG class that is used by dataflow analyses that
//  run over Control-Flow Graphs (CFGs).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_ANALYSIS_FLOWSENSITIVE_ADORNEDCFG_H
#define LLVM_CLANG_ANALYSIS_FLOWSENSITIVE_ADORNEDCFG_H

#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/Stmt.h"
#include "clang/Analysis/CFG.h"
#include "clang/Analysis/FlowSensitive/ASTOps.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/BitVector.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/Support/Error.h"
#include <memory>
#include <utility>

namespace clang {
namespace dataflow {

namespace internal {
class StmtToBlockMap {
public:
  StmtToBlockMap(const CFG &Cfg);

  /// Returns a block that holds `S`. If `S` is held by several blocks (see
  /// `lookupAll()`), this is the last one that was found.
  const CFGBlock *lookup(const Stmt &S) const {
    return StmtToBlock.lookup(&ignoreCFGOmittedNodes(S));
  }

  /// Returns the blocks that hold `S`, if there are at least two of them (and
  /// none otherwise: use `lookup()`).
  ///
  /// The statements that are shared by several parts of the function are held
  /// by one block for every part: the blocks of an expanded case condition
  /// (C++29, P2688) with an or-pattern repeat the elements of the rest of the
  /// condition and of the handler, and so do the instantiations of an
  /// expansion statement; the nodes of the AST that do not depend on what
  /// differs between the copies are the same nodes in all of them.
  llvm::ArrayRef<const CFGBlock *> lookupAll(const Stmt &S) const {
    auto It = StmtToBlocks.find(&ignoreCFGOmittedNodes(S));
    return It == StmtToBlocks.end()
               ? llvm::ArrayRef<const CFGBlock *>()
               : llvm::ArrayRef<const CFGBlock *>(It->second);
  }

private:
  llvm::DenseMap<const Stmt *, const CFGBlock *> StmtToBlock;
  llvm::DenseMap<const Stmt *, llvm::SmallVector<const CFGBlock *, 2>>
      StmtToBlocks;
};
} // namespace internal

/// Holds CFG with additional information derived from it that is needed to
/// perform dataflow analysis.
class AdornedCFG {
public:
  /// Builds an `AdornedCFG` from a `FunctionDecl`.
  /// `Func.doesThisDeclarationHaveABody()` must be true, and
  /// `Func.isTemplated()` must be false.
  static llvm::Expected<AdornedCFG> build(const FunctionDecl &Func);

  /// Builds an `AdornedCFG` from an AST node. `D` is the function in which
  /// `S` resides. `D.isTemplated()` must be false.
  static llvm::Expected<AdornedCFG> build(const Decl &D, Stmt &S,
                                          ASTContext &C);

  /// Returns the `Decl` containing the statement used to construct the CFG, if
  /// available.
  const Decl &getDecl() const { return ContainingDecl; }

  /// Returns the CFG that is stored in this context.
  const CFG &getCFG() const { return *Cfg; }

  /// Returns the basic block that contains `S`, or null if no basic block
  /// containing `S` is found.
  const CFGBlock *blockForStmt(const Stmt &S) const {
    return StmtToBlock.lookup(S);
  }

  /// Returns the basic block that contains the instance of `S` that the block
  /// `UserBlockID` uses: `S` is a statement that is shared by several parts of
  /// the function (for example by the copies of the handler of an or-pattern,
  /// or by the instantiations of an expansion statement), and the block of the
  /// part that the user belongs to is the one that is nearest to it on the
  /// paths that lead to it (it is the user block itself if that holds `S`).
  /// For any other statement, this is `blockForStmt(S)`.
  const CFGBlock *blockForStmt(const Stmt &S, unsigned UserBlockID) const;

  /// Returns whether `B` is reachable from the entry block.
  bool isBlockReachable(const CFGBlock &B) const {
    return BlockReachable[B.getBlockID()];
  }

  /// Returns whether `B` contains an expression that is consumed in a
  /// different block than `B` (i.e. the parent of the expression is in a
  /// different block).
  /// This happens if there is control flow within a full-expression (triggered
  /// by `&&`, `||`, or the conditional operator). Note that the operands of
  /// these operators are not the only expressions that can be consumed in a
  /// different block. For example, in the function call
  /// `f(&i, cond() ? 1 : 0)`, `&i` is in a different block than the `CallExpr`.
  bool containsExprConsumedInDifferentBlock(const CFGBlock &B) const {
    return ContainsExprConsumedInDifferentBlock.contains(&B);
  }

private:
  AdornedCFG(
      const Decl &D, std::unique_ptr<CFG> Cfg,
      internal::StmtToBlockMap StmtToBlock, llvm::BitVector BlockReachable,
      llvm::DenseSet<const CFGBlock *> ContainsExprConsumedInDifferentBlock)
      : ContainingDecl(D), Cfg(std::move(Cfg)),
        StmtToBlock(std::move(StmtToBlock)),
        BlockReachable(std::move(BlockReachable)),
        ContainsExprConsumedInDifferentBlock(
            std::move(ContainsExprConsumedInDifferentBlock)) {}

  /// The `Decl` containing the statement used to construct the CFG.
  const Decl &ContainingDecl;
  std::unique_ptr<CFG> Cfg;
  internal::StmtToBlockMap StmtToBlock;
  llvm::BitVector BlockReachable;
  llvm::DenseSet<const CFGBlock *> ContainsExprConsumedInDifferentBlock;
};

} // namespace dataflow
} // namespace clang

#endif // LLVM_CLANG_ANALYSIS_FLOWSENSITIVE_ADORNEDCFG_H
