//===-- Metafunction.h - Classes for representing metafunctions--*- C++ -*-===//
//
// Copyright 2024 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// \brief Defines facilities for representing functions involving reflections.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_METAFUNCTION_H
#define LLVM_CLANG_AST_METAFUNCTION_H

#include "clang/AST/ASTContext.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/MetaActions.h"
#include "clang/AST/Type.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/StringRef.h"
#include <functional>
#include <optional>
#include <string>


namespace clang {

class APValue;

class Metafunction {
public:
  // Enumerators identifying the return-type of a metafunction.
  enum ResultKind : unsigned {
    MFRK_bool,
    MFRK_metaInfo,
    MFRK_tokenSequence,
    MFRK_token,
    MFRK_tokenPtr,
    MFRK_sizeT,
    MFRK_sourceLoc,
    MFRK_spliceFromArg,
  };

  using EvaluateFn = CXXMetafunctionExpr::EvaluateFn;
  using DiagnoseFn = CXXMetafunctionExpr::DiagnoseFn;
  using ThrowFn = CXXMetafunctionExpr::ThrowFn;

private:
  using impl_fn_t = bool (*)(APValue &Result,
                             ASTContext &C,
                             MetaActions &Meta,
                             EvaluateFn Evaluator,
                             DiagnoseFn Diagnoser,
                             bool AllowInjection,
                             QualType ResultType,
                             SourceRange Range,
                             ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

  ResultKind Kind;
  unsigned MinArgs;
  unsigned MaxArgs;
  impl_fn_t ImplFn;
  bool Throws;
  bool WantsMacroExpansionContext;

public:
  constexpr Metafunction(ResultKind ResultKind,
                         unsigned MinArgs,
                         unsigned MaxArgs,
                         impl_fn_t ImplFn,
                         bool Throws = false,
                         bool WantsMacroExpansionContext = false)
      : Kind(ResultKind), MinArgs(MinArgs), MaxArgs(MaxArgs),
        ImplFn(ImplFn), Throws(Throws),
        WantsMacroExpansionContext(WantsMacroExpansionContext) { }

  ResultKind getResultKind() const {
    return Kind;
  }

  // When set, the 'ContainingDecl' argument delivers the context the expansion
  // of the enclosing expression macro lands in, rather than the declaration
  // being constant-evaluated. Null outside a macro body. This is opt-in
  // because 'ContainingDecl' otherwise carries the injection target, which
  // define_aggregate and annotate depend on.
  bool wantsMacroExpansionContext() const {
    return WantsMacroExpansionContext;
  }

  // Whether the metafunction asks only what a reflected expression is (its
  // spelling, location, type, or operator structure), never what it
  // evaluates to -- so it can answer for a value-dependent expression.
  bool isSafeOnValueDependentExpressions() const;

  // EXPERIMENTAL (benchmarking a vector<token> model): metafunctions the
  // constant evaluator implements natively on an array of token sequences,
  // as it does __builtin_memcpy -- reading the array (Join) or writing a
  // token sequence's tokens into it (Fill).
  enum class TokenArrayOp { None, Join, Fill };
  TokenArrayOp getTokenArrayOp() const;

  // The member queries (members_of, bases_of, ...), gathered natively: the
  // constant evaluator writes the reflections straight into the caller's
  // buffer (or, given a null one, returns their count).
  bool isMemberGather() const;

  // std::meta::__x::__recover, done natively: it records the recovery
  // expansion of the macro body being evaluated in the evaluator's state.
  bool isMacroRecover() const;

  unsigned getMinArgs() const {
    return MinArgs;
  }

  unsigned getMaxArgs() const {
    return MaxArgs;
  }

  bool evaluate(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvaluateFn Evaluator, DiagnoseFn Diagnoser, ThrowFn Thrower,
                bool AllowInjection, QualType ResultType, SourceRange Range,
                ArrayRef<Expr *> Args, Decl *ContainingDecl) const;

  // Get a pointer to the metafunction with the given ID.
  // Returns true in the case of error (i.e., no such metafunction exists).
  static bool Lookup(unsigned ID, const Metafunction *&result);
};

/// Whether \p V is, or contains, a reflection or an address of something that
/// belongs to a template, or an expression that depends on one. What is asked
/// about it, or what it leads to (the class a member is of), is only known once
/// the template is instantiated, also if its type does not depend on that.
bool refersToTemplatedEntity(const APValue &V);

/// Whether the value of \p E can only be known once the template around it is
/// instantiated although \p E does not depend on the template: it contains a
/// reflection of a member, names a member (whose initializer can contain one),
/// or asks for the context, also in a default argument.
bool refersToTemplatedEntity(const Expr *E);

/// The kinds of macro record remark an expression-macro expansion carries
/// (-Rmacro-role and -Rmacro-record): private transport from the evaluator
/// through Sema to tools.
enum class MacroRecordKind {
  None,
  Role,
  Completion,
  Invocation,
  Reference,
  Hover,
  Link
};

/// The status of a macro invocation record (remark_macro_invocation, its
/// first argument). The values are the transport's, so they never change.
enum MacroInvocationStatus : unsigned {
  /// The body returned an expansion.
  MIS_Expanded = 0,
  /// The body reported located errors and returned: its records are
  /// delivered.
  MIS_LocatedError = 1,
  /// Every other failure: no records are delivered.
  MIS_Failed = 2,
  /// The body asked to wait for instantiation.
  MIS_Deferred = 3,
};

/// The most records of a kind that Sema emits for one evaluation. The
/// evaluator keeps one more, so Sema can tell that records were dropped.
/// Roles are not capped.
constexpr unsigned MacroCompletionRecordCap = 128;
constexpr unsigned MacroReferenceRecordCap = 4096;
constexpr unsigned MacroHoverRecordCap = 1024;
constexpr unsigned MacroLinkRecordCap = 4096;
/// The most bytes of hover text, over all hovers, that Sema emits for one
/// evaluation.
constexpr unsigned MacroHoverTextCap = 256 * 1024;

/// The record kind of a diagnostic ID; None for every other ID.
MacroRecordKind getMacroRecordKind(unsigned DiagID);

/// True for every macro record remark: role, completion, invocation,
/// reference, hover, link. clangd swallows these; the evaluator buffers them.
bool isExpressionMacroRecordDiag(unsigned DiagID);

/// Maps the tokens First..Last to one character range in one file:
/// [begin of First, end of Last). Each end is peeled through
/// macro-argument expansions level by level (getImmediateSpellingLoc while
/// isMacroArgExpansion). At every level both ends must be macro-argument
/// expansions with the same immediate expansion location (one use of one
/// parameter), or both file locations; the FileID of the macro-argument
/// SLocEntry is not compared, because updateConsecutiveMacroArgTokens
/// splits one argument's tokens into several entries (a gap over 50 bytes).
/// After peeling, both ends must be in the same FileID. Returns
/// std::nullopt for an invalid, scratch-space or macro-body location, for
/// ends in different files or arguments, and when Last begins before First.
/// The end is Lexer::getLocForEndOfToken of Last.
std::optional<CharSourceRange> mapRecordRange(const SourceManager &SM,
                                              const LangOptions &LangOpts,
                                              SourceLocation First,
                                              SourceLocation Last);

/// Reads Snippet as the snippet a macro may supply as a completion's insert
/// text (__complete with __snippet) and returns the text it inserts in an
/// editor without snippets, or std::nullopt when Snippet is not a snippet. It
/// is the one parser of the grammar: the evaluator records a snippet candidate
/// only when this succeeds, and clangd sends the result to clients without
/// snippet support. The grammar, and what each part inserts as plain text:
/// text, where \$, \} and \\ escape a character (inserting it) and any other
/// backslash is itself; tab stops $N and ${N} (nothing); placeholders
/// ${N:snippet}, which nest (their text); choices ${N|a,b|} (the first
/// option), whose options also escape \, and \|. N is decimal digits; there
/// are no variables. A '{' is text, and so is a '}' outside a placeholder.
/// One pass, no recursion.
std::optional<std::string> macroSnippetPlainText(llvm::StringRef Snippet);

} // namespace clang

#endif
