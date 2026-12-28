//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_UTILS_MATCHERS_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_UTILS_MATCHERS_H

#include "ASTUtils.h"
#include "TypeTraits.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/ExpandedCaseCondition.h"
#include "clang/AST/ExprConcepts.h"
#include "clang/AST/StmtCXX.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include <optional>
#include <type_traits>

namespace clang::tidy::matchers {

AST_MATCHER(BinaryOperator, isRelationalOperator) {
  return Node.isRelationalOp();
}

AST_MATCHER(BinaryOperator, isEqualityOperator) { return Node.isEqualityOp(); }

// The matchers for the parts of an if, while or for statement that look through
// the empty statement a case condition (C++29) leaves where the handler was
// written, when the case condition is expanded into instantiations (an
// or-pattern, a braced alternative pattern, a pack): the handler and the
// increment of the loop are in the instantiations of the condition, see
// getExpandedCaseCondition(). The matchers of the same name without the suffix
// see the empty statement.

/// Matches the then-statement of an if statement, or the handler of its
/// expanded case condition.
AST_MATCHER_P(IfStmt, hasThenOrExpandedHandler,
              ast_matchers::internal::Matcher<Stmt>, InnerMatcher) {
  const Stmt *const Then = getThenOrExpandedHandler(&Node);
  return Then != nullptr && InnerMatcher.matches(*Then, Finder, Builder);
}

/// Matches the body of a do, for, while or range-based for statement, or the
/// handler of the expanded case condition of a for or while statement.
AST_POLYMORPHIC_MATCHER_P(hasBodyOrExpandedHandler,
                          AST_POLYMORPHIC_SUPPORTED_TYPES(DoStmt, ForStmt,
                                                          WhileStmt,
                                                          CXXForRangeStmt),
                          ast_matchers::internal::Matcher<Stmt>, InnerMatcher) {
  const Stmt *Body;
  if constexpr (std::is_same_v<NodeType, ForStmt> ||
                std::is_same_v<NodeType, WhileStmt>)
    Body = getBodyOrExpandedHandler(&Node);
  else
    Body = Node.getBody();
  return Body != nullptr && InnerMatcher.matches(*Body, Finder, Builder);
}

/// Matches the increment of a for statement, or the one that its expanded case
/// condition owns.
AST_MATCHER_P(ForStmt, hasIncrementOrExpandedIncrement,
              ast_matchers::internal::Matcher<Expr>, InnerMatcher) {
  const Expr *const Increment = utils::getIncrementOrExpandedIncrement(&Node);
  return Increment != nullptr &&
         InnerMatcher.matches(*Increment, Finder, Builder);
}

/// Matches the condition of an if, for, while, do or switch statement or of a
/// conditional operator, or a part of the condition that an expanded case
/// condition (C++29) owns: the rest of the condition after its \c and is in the
/// instantiations of the case condition, and the statement holds the case
/// condition alone (see getExpandedCaseCondition()). The parts are matched one
/// by one, as the operands of the \c && of the plain form are; the matcher of
/// the same name without the suffix sees the case condition alone.
AST_POLYMORPHIC_MATCHER_P(
    hasConditionOrExpandedContinuation,
    AST_POLYMORPHIC_SUPPORTED_TYPES(IfStmt, ForStmt, WhileStmt, DoStmt,
                                    SwitchStmt, AbstractConditionalOperator),
    ast_matchers::internal::Matcher<Expr>, InnerMatcher) {
  ast_matchers::internal::BoundNodesTreeBuilder Result;
  bool Matched = false;
  const auto TryMatch = [&](const Expr *Part) {
    ast_matchers::internal::BoundNodesTreeBuilder PartBuilder(*Builder);
    if (Part != nullptr && InnerMatcher.matches(*Part, Finder, &PartBuilder)) {
      Matched = true;
      Result.addMatch(PartBuilder);
    }
  };
  const Expr *const Condition = Node.getCond();
  TryMatch(Condition);
  if constexpr (std::is_same_v<NodeType, IfStmt> ||
                std::is_same_v<NodeType, ForStmt> ||
                std::is_same_v<NodeType, WhileStmt>) {
    if (Condition != nullptr)
      for (const Stmt *Continuation :
           getExpandedCaseCondition(Condition).Continuations)
        TryMatch(dyn_cast_or_null<Expr>(Continuation));
  }
  if (Matched)
    *Builder = std::move(Result);
  return Matched;
}

AST_MATCHER(QualType, isExpensiveToCopy) {
  std::optional<bool> IsExpensive =
      utils::type_traits::isExpensiveToCopy(Node, Finder->getASTContext());
  return IsExpensive && *IsExpensive;
}

AST_MATCHER(RecordDecl, isTriviallyDefaultConstructible) {
  return utils::type_traits::recordIsTriviallyDefaultConstructible(
      Node, Finder->getASTContext());
}

AST_MATCHER(QualType, isTriviallyDestructible) {
  return utils::type_traits::isTriviallyDestructible(Node);
}

// Returns QualType matcher for references to const.
AST_MATCHER_FUNCTION(ast_matchers::TypeMatcher, isReferenceToConst) {
  using namespace ast_matchers;
  return referenceType(pointee(qualType(isConstQualified())));
}

// Returns QualType matcher for pointers to const.
AST_MATCHER_FUNCTION(ast_matchers::TypeMatcher, isPointerToConst) {
  using namespace ast_matchers;
  return pointerType(pointee(qualType(isConstQualified())));
}

// Returns QualType matcher for target char type only.
AST_MATCHER(QualType, isSimpleChar) {
  const auto *ActualType = Node.getTypePtr();
  return ActualType &&
         (ActualType->isSpecificBuiltinType(BuiltinType::Char_S) ||
          ActualType->isSpecificBuiltinType(BuiltinType::Char_U));
}

AST_MATCHER(Expr, hasUnevaluatedContext) {
  if (isa<CXXNoexceptExpr>(Node) || isa<RequiresExpr>(Node))
    return true;
  if (const auto *UnaryExpr = dyn_cast<UnaryExprOrTypeTraitExpr>(&Node)) {
    switch (UnaryExpr->getKind()) {
    case UETT_SizeOf:
    case UETT_AlignOf:
      return true;
    default:
      return false;
    }
  }
  if (const auto *TypeIDExpr = dyn_cast<CXXTypeidExpr>(&Node))
    return !TypeIDExpr->isPotentiallyEvaluated();
  return false;
}

// A matcher implementation that matches a list of type name regular expressions
// against a NamedDecl. If a regular expression contains the substring "::"
// matching will occur against the qualified name, otherwise only the typename.
class MatchesAnyListedRegexNameMatcher
    : public ast_matchers::internal::MatcherInterface<NamedDecl> {
public:
  explicit MatchesAnyListedRegexNameMatcher(
      llvm::ArrayRef<StringRef> NameList) {
    std::transform(
        NameList.begin(), NameList.end(), std::back_inserter(NameMatchers),
        [](const llvm::StringRef Name) { return NameMatcher(Name); });
  }

  class NameMatcher {
    llvm::Regex Regex;
    enum class MatchMode {
      // Match against the unqualified name because the regular expression
      // does not contain ":".
      MatchUnqualified,
      // Match against the qualified name because the regular expression
      // contains ":" suggesting name and namespace should be matched.
      MatchQualified,
      // Match against the fully qualified name because the regular expression
      // starts with ":".
      MatchFullyQualified,
    };
    MatchMode Mode;

  public:
    NameMatcher(const llvm::StringRef Regex)
        : Regex(Regex), Mode(determineMatchMode(Regex)) {}

    bool match(const NamedDecl &ND) const {
      switch (Mode) {
      case MatchMode::MatchQualified:
        return Regex.match(ND.getQualifiedNameAsString());
      case MatchMode::MatchFullyQualified:
        return Regex.match("::" + ND.getQualifiedNameAsString());
      default:
        if (const IdentifierInfo *II = ND.getIdentifier())
          return Regex.match(II->getName());
        return false;
      }
    }

  private:
    MatchMode determineMatchMode(llvm::StringRef Regex) {
      if (Regex.starts_with(":") || Regex.starts_with("^:"))
        return MatchMode::MatchFullyQualified;
      return Regex.contains(":") ? MatchMode::MatchQualified
                                 : MatchMode::MatchUnqualified;
    }
  };

  bool matches(
      const NamedDecl &Node, ast_matchers::internal::ASTMatchFinder *Finder,
      ast_matchers::internal::BoundNodesTreeBuilder *Builder) const override {
    return llvm::any_of(NameMatchers, [&Node](const NameMatcher &NM) {
      return NM.match(Node);
    });
  }

private:
  std::vector<NameMatcher> NameMatchers;
};

// Returns a matcher that matches NamedDecl's against a list of provided regular
// expressions. If a regular expression contains starts ':' the NamedDecl's
// qualified name will be used for matching, otherwise its name will be used.
inline ::clang::ast_matchers::internal::Matcher<NamedDecl>
matchesAnyListedRegexName(llvm::ArrayRef<StringRef> NameList) {
  return ::clang::ast_matchers::internal::Matcher(
      new MatchesAnyListedRegexNameMatcher(NameList));
}

// Predicate that verify if statement is not identical to one bound to ID node.
struct NotIdenticalStatementsPredicate {
  bool
  operator()(const clang::ast_matchers::internal::BoundNodesMap &Nodes) const;

  std::string ID;
  ::clang::DynTypedNode Node;
  ASTContext *Context;
};

// Checks if statement is identical (utils::areStatementsIdentical) to one bound
// to ID node.
AST_MATCHER_P(Stmt, isStatementIdenticalToBoundNode, std::string, ID) {
  const NotIdenticalStatementsPredicate Predicate{
      ID, ::clang::DynTypedNode::create(Node), &(Finder->getASTContext())};
  return Builder->removeBindings(Predicate);
}

// A matcher implementation that matches a list of type name regular expressions
// against a QualType.
class MatchesAnyListedTypeNameMatcher
    : public ast_matchers::internal::MatcherInterface<QualType> {
public:
  explicit MatchesAnyListedTypeNameMatcher(llvm::ArrayRef<StringRef> NameList,
                                           bool CanonicalTypes);
  ~MatchesAnyListedTypeNameMatcher() override;
  bool matches(
      const QualType &Node, ast_matchers::internal::ASTMatchFinder *Finder,
      ast_matchers::internal::BoundNodesTreeBuilder *Builder) const override;

private:
  std::vector<llvm::Regex> NameMatchers;
  bool CanonicalTypes;
};

// Matches an expansion statement (C++26, `template for`) with a call in one of
// its instantiations that `InnerMatcher` matches. A traversal of the syntax
// tree (hasDescendant) reaches the pattern of the body, where a call is not
// resolved when the type of the loop variable depends on the range, and not the
// instantiations of the body for the elements of the range.
AST_MATCHER_P(Stmt, isExpansionStmtWithCall,
              ast_matchers::internal::Matcher<Expr>, InnerMatcher) {
  const auto *Expansion = dyn_cast<CXXExpansionStmt>(&Node);
  if (!Expansion)
    return false;
  struct FindCall : DynamicRecursiveASTVisitor {
    llvm::function_ref<bool(const Expr &)> Matches;
    explicit FindCall(llvm::function_ref<bool(const Expr &)> Matches)
        : Matches(Matches) {
      ShouldVisitImplicitCode = true;
      ShouldVisitCaseConditionInstantiations = true;
    }
    bool VisitCallExpr(CallExpr *Call) override { return !Matches(*Call); }
    bool VisitCXXExpansionStmt(CXXExpansionStmt *S) override {
      // (In a template there can be none yet.)
      unsigned N = S->hasDependentSize() ? 0 : S->getNumInstantiations();
      for (unsigned I = 0; I != N; ++I)
        if (!TraverseStmt(S->getInstantiation(I)))
          return false;
      return true;
    }
  };
  auto Matches = [&](const Expr &Call) {
    ast_matchers::internal::BoundNodesTreeBuilder CallBuilder(*Builder);
    if (!InnerMatcher.matches(Call, Finder, &CallBuilder))
      return false;
    *Builder = std::move(CallBuilder);
    return true;
  };
  return !FindCall(Matches).VisitCXXExpansionStmt(
      const_cast<CXXExpansionStmt *>(Expansion));
}

// Returns a matcher that matches QualType against a list of provided regular.
inline ::clang::ast_matchers::internal::Matcher<QualType>
matchesAnyListedTypeName(llvm::ArrayRef<StringRef> NameList,
                         bool CanonicalTypes) {
  return ::clang::ast_matchers::internal::Matcher(
      new MatchesAnyListedTypeNameMatcher(NameList, CanonicalTypes));
}
inline ::clang::ast_matchers::internal::Matcher<QualType>
matchesAnyListedTypeName(llvm::ArrayRef<StringRef> NameList) {
  return matchesAnyListedTypeName(NameList, true);
}

} // namespace clang::tidy::matchers

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANG_TIDY_UTILS_MATCHERS_H
