//===--- ParseStmt.cpp - Statement and Block Parser -----------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Statement and Block portions of the Parser
// interface.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/PrettyDeclStackTrace.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/Basic/Attributes.h"
#include "clang/Basic/PrettyStackTrace.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TokenKinds.h"
#include "clang/Parse/LoopHint.h"
#include "clang/Parse/Parser.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Scope.h"
#include "clang/Sema/SemaCodeCompletion.h"
#include "clang/Sema/SemaObjC.h"
#include "clang/Sema/SemaOpenACC.h"
#include "clang/Sema/SemaOpenMP.h"
#include "clang/Sema/TypoCorrection.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/ScopeExit.h"
#include <optional>

using namespace clang;

//===----------------------------------------------------------------------===//
// C99 6.8: Statements and Blocks.
//===----------------------------------------------------------------------===//

StmtResult Parser::ParseStatement(SourceLocation *TrailingElseLoc,
                                  ParsedStmtContext StmtCtx,
                                  LabelDecl *PrecedingLabel) {
  StmtResult Res;

  // We may get back a null statement if we found a #pragma. Keep going until
  // we get an actual statement.
  StmtVector Stmts;
  do {
    Res = ParseStatementOrDeclaration(Stmts, StmtCtx, TrailingElseLoc,
                                      PrecedingLabel);
  } while (!Res.isInvalid() && !Res.get());

  return Res;
}

StmtResult Parser::ParseStatementOrDeclaration(StmtVector &Stmts,
                                               ParsedStmtContext StmtCtx,
                                               SourceLocation *TrailingElseLoc,
                                               LabelDecl *PrecedingLabel) {

  ParenBraceBracketBalancer BalancerRAIIObj(*this);

  // Because we're parsing either a statement or a declaration, the order of
  // attribute parsing is important. [[]] attributes at the start of a
  // statement are different from [[]] attributes that follow an __attribute__
  // at the start of the statement. Thus, we're not using MaybeParseAttributes
  // here because we don't want to allow arbitrary orderings.
  ParsedAttributes CXX11Attrs(AttrFactory);
  bool HasStdAttr =
      MaybeParseCXX11Attributes(CXX11Attrs, /*MightBeObjCMessageSend*/ true);
  ParsedAttributes GNUOrMSAttrs(AttrFactory);
  if (getLangOpts().OpenCL)
    MaybeParseGNUAttributes(GNUOrMSAttrs);

  if (getLangOpts().HLSL)
    MaybeParseMicrosoftAttributes(GNUOrMSAttrs);

  StmtResult Res = ParseStatementOrDeclarationAfterAttributes(
      Stmts, StmtCtx, TrailingElseLoc, CXX11Attrs, GNUOrMSAttrs,
      PrecedingLabel);
  MaybeDestroyTemplateIds();

  takeAndConcatenateAttrs(CXX11Attrs, std::move(GNUOrMSAttrs));

  assert((CXX11Attrs.empty() || Res.isInvalid() || Res.isUsable()) &&
         "attributes on empty statement");

  if (HasStdAttr && getLangOpts().C23 &&
      (StmtCtx & ParsedStmtContext::AllowDeclarationsInC) ==
          ParsedStmtContext{} &&
      isa_and_present<NullStmt>(Res.get()))
    Diag(CXX11Attrs.Range.getBegin(), diag::warn_attr_in_secondary_block)
        << CXX11Attrs.Range;

  if (CXX11Attrs.empty() || Res.isInvalid())
    return Res;

  return Actions.ActOnAttributedStmt(CXX11Attrs, Res.get());
}

namespace {
class StatementFilterCCC final : public CorrectionCandidateCallback {
public:
  StatementFilterCCC(Token nextTok) : NextToken(nextTok) {
    WantTypeSpecifiers = nextTok.isOneOf(tok::l_paren, tok::less, tok::l_square,
                                         tok::identifier, tok::star, tok::amp);
    WantExpressionKeywords =
        nextTok.isOneOf(tok::l_paren, tok::identifier, tok::arrow, tok::period);
    WantRemainingKeywords =
        nextTok.isOneOf(tok::l_paren, tok::semi, tok::identifier, tok::l_brace);
    WantCXXNamedCasts = false;
  }

  bool ValidateCandidate(const TypoCorrection &candidate) override {
    if (FieldDecl *FD = candidate.getCorrectionDeclAs<FieldDecl>())
      return !candidate.getCorrectionSpecifier() || isa<ObjCIvarDecl>(FD);
    if (NextToken.is(tok::equal))
      return candidate.getCorrectionDeclAs<VarDecl>();
    if (NextToken.is(tok::period) &&
        candidate.getCorrectionDeclAs<NamespaceDecl>())
      return false;
    return CorrectionCandidateCallback::ValidateCandidate(candidate);
  }

  std::unique_ptr<CorrectionCandidateCallback> clone() override {
    return std::make_unique<StatementFilterCCC>(*this);
  }

private:
  Token NextToken;
};
}

StmtResult Parser::ParseStatementOrDeclarationAfterAttributes(
    StmtVector &Stmts, ParsedStmtContext StmtCtx,
    SourceLocation *TrailingElseLoc, ParsedAttributes &CXX11Attrs,
    ParsedAttributes &GNUAttrs, LabelDecl *PrecedingLabel) {
  const char *SemiError = nullptr;
  StmtResult Res;
  SourceLocation GNUAttributeLoc;

  // Cases in this switch statement should fall through if the parser expects
  // the token to end in a semicolon (in which case SemiError should be set),
  // or they directly 'return;' if not.
Retry:
  // 'ns::name!(args);' as a whole statement: a qualified statement macro
  // invocation. (The unqualified form is handled with identifiers below.)
  if (TryAnnotateQualifiedMacroScope(/*EnteringContext=*/false))
    return StmtError();
  if (Tok.is(tok::annot_cxxscope) && isStartOfStmtMacroInvocation()) {
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    return ParseStmtMacroInvocation(StmtCtx);
  }

  tok::TokenKind Kind  = Tok.getKind();
  SourceLocation AtLoc;
  switch (Kind) {
  case tok::at: // May be a @try or @throw statement
    {
      AtLoc = ConsumeToken();  // consume @
      return ParseObjCAtStatement(AtLoc, StmtCtx);
    }

  case tok::code_completion:
    cutOffParsing();
    Actions.CodeCompletion().CodeCompleteOrdinaryName(
        getCurScope(), SemaCodeCompletion::PCC_Statement);
    return StmtError();

  case tok::identifier:
  ParseIdentifier: {
    // 'name!(args);' as a whole statement: a statement macro invocation.
    if (isStartOfStmtMacroInvocation()) {
      ProhibitAttributes(CXX11Attrs);
      ProhibitAttributes(GNUAttrs);
      return ParseStmtMacroInvocation(StmtCtx);
    }

    Token Next = NextToken();
    if (isPrefixMatchTestExpression())
      return ParseExprStatement(StmtCtx);

    SourceLocation MissingCasePatternLoc;
    bool MissingSubjectParens = false;
    if (isPrefixMatchSelection(/*StatementContext=*/true,
                               &MissingCasePatternLoc, &MissingSubjectParens))
      return ParseMatchStatement(MissingSubjectParens);
    if (MissingCasePatternLoc.isValid()) {
      Diag(MissingCasePatternLoc,
           diag::err_expected_case_before_match_pattern)
          << FixItHint::CreateInsertion(MissingCasePatternLoc, "case ");
      Diag(Tok, diag::note_match_type_name_declaration_ambiguity);

      // The construct is not reinterpreted as a match. Skip the invalid
      // declaration-shaped statement to avoid unrelated vexing-parse and
      // declaration diagnostics.
      ConsumeToken();
      TryConsumeToken(tok::kw_constexpr);
      BalancedDelimiterTracker Parens(*this, tok::l_paren);
      if (!Parens.consumeOpen())
        Parens.skipToEnd();
      if (Tok.is(tok::l_brace)) {
        BalancedDelimiterTracker Braces(*this, tok::l_brace);
        Braces.consumeOpen();
        Braces.skipToEnd();
      }
      TryConsumeToken(tok::semi);
      return StmtError();
    }

    if (Next.is(tok::colon)) { // C99 6.8.1: labeled-statement
      // Both C++11 and GNU attributes preceding the label appertain to the
      // label, so put them in a single list to pass on to
      // ParseLabeledStatement().
      takeAndConcatenateAttrs(CXX11Attrs, std::move(GNUAttrs));

      // identifier ':' statement
      return ParseLabeledStatement(CXX11Attrs, StmtCtx, PrecedingLabel);
    }

    // Look up the identifier, and typo-correct it to a keyword if it's not
    // found.
    if (Next.isNot(tok::coloncolon)) {
      // Try to limit which sets of keywords should be included in typo
      // correction based on what the next token is.
      StatementFilterCCC CCC(Next);
      if (TryAnnotateName(&CCC) == AnnotatedNameKind::Error) {
        // Handle errors here by skipping up to the next semicolon or '}', and
        // eat the semicolon if that's what stopped us.
        SkipUntil(tok::r_brace, StopAtSemi | StopBeforeMatch);
        if (Tok.is(tok::semi))
          ConsumeToken();
        return StmtError();
      }

      // If the identifier was annotated, try again.
      if (Tok.isNot(tok::identifier))
        goto Retry;
    }

    // Fall through
    [[fallthrough]];
  }

  default: {
    if (getLangOpts().CPlusPlus && MaybeParseCXX11Attributes(CXX11Attrs, true))
      goto Retry;

    bool HaveAttrs = !CXX11Attrs.empty() || !GNUAttrs.empty();
    auto IsStmtAttr = [](ParsedAttr &Attr) { return Attr.isStmtAttr(); };
    bool AllAttrsAreStmtAttrs = llvm::all_of(CXX11Attrs, IsStmtAttr) &&
                                llvm::all_of(GNUAttrs, IsStmtAttr);
    // In C, the grammar production for statement (C23 6.8.1p1) does not allow
    // for declarations, which is different from C++ (C++23 [stmt.pre]p1). So
    // in C++, we always allow a declaration, but in C we need to check whether
    // we're in a statement context that allows declarations. e.g., in C, the
    // following is invalid: if (1) int x;
    if ((getLangOpts().CPlusPlus || getLangOpts().MicrosoftExt ||
         (StmtCtx & ParsedStmtContext::AllowDeclarationsInC) !=
             ParsedStmtContext()) &&
        ((GNUAttributeLoc.isValid() && !(HaveAttrs && AllAttrsAreStmtAttrs)) ||
         isDeclarationStatement())) {
      SourceLocation DeclStart = Tok.getLocation(), DeclEnd;
      DeclGroupPtrTy Decl;
      if (GNUAttributeLoc.isValid()) {
        DeclStart = GNUAttributeLoc;
        Decl = ParseDeclaration(DeclaratorContext::Block, DeclEnd, CXX11Attrs,
                                GNUAttrs, &GNUAttributeLoc);
      } else {
        Decl = ParseDeclaration(DeclaratorContext::Block, DeclEnd, CXX11Attrs,
                                GNUAttrs);
      }
      if (CXX11Attrs.Range.getBegin().isValid()) {
        // Order of C++11 and GNU attributes is may be arbitrary.
        DeclStart = GNUAttrs.Range.getBegin().isInvalid()
                        ? CXX11Attrs.Range.getBegin()
                        : std::min(CXX11Attrs.Range.getBegin(),
                                   GNUAttrs.Range.getBegin());
      } else if (GNUAttrs.Range.getBegin().isValid())
        DeclStart = GNUAttrs.Range.getBegin();
      return Actions.ActOnDeclStmt(Decl, DeclStart, DeclEnd);
    }

    if (Tok.is(tok::r_brace)) {
      Diag(Tok, diag::err_expected_statement);
      return StmtError();
    }

    switch (Tok.getKind()) {
#define TRANSFORM_TYPE_TRAIT_DEF(_, Trait) case tok::kw___##Trait:
#include "clang/Basic/TransformTypeTraits.def"
      if (NextToken().is(tok::less)) {
        Tok.setKind(tok::identifier);
        Diag(Tok, diag::ext_keyword_as_ident)
            << Tok.getIdentifierInfo()->getName() << 0;
        goto ParseIdentifier;
      }
      [[fallthrough]];
    default:
      return ParseExprStatement(StmtCtx);
    }
  }

  case tok::kw___attribute: {
    GNUAttributeLoc = Tok.getLocation();
    ParseGNUAttributes(GNUAttrs);
    goto Retry;
  }

  case tok::kw_template: {
    if (getLangOpts().Reflection && NextToken().is(tok::l_splice))
      return ParseExprStatement(StmtCtx);

    if (NextToken().is(tok::kw_for)) {  // C++26: Expansion statement
      ExpansionStmtDecl *ExpansionDecl =
          cast<ExpansionStmtDecl>(
              Actions.ActOnExpansionStmtDeclaration(getCurScope(),
                                                    TemplateParameterDepth,
                                                    Tok.getLocation()));
      assert(ExpansionDecl && "no ExpansionStmtDecl returned");

      CXXExpansionStmt *Expansion;
      {
        Sema::ContextRAII CtxGuard(Actions, ExpansionDecl, /*NewThis=*/false);
        TemplateParameterDepthRAII TParamDepthGuard(TemplateParameterDepth);
        ++TParamDepthGuard;

        // Only an error that code cannot be generated after makes the
        // declaration invalid: a warning that -Werror made an error (a body
        // that is not a compound statement, an unused value) leaves the
        // statement as it was parsed, and the expansion statement of a generic
        // lambda or a template is instantiated with the rest of the function.
        // An invalid declaration is instantiated as an invalid one without a
        // diagnostic, the call of the lambda is then an expression with errors
        // that is not an error for the code generator, and it was handed it.
        DiagnosticErrorTrap Errors(Diags);
        StmtResult SR = ParseForStatement(TrailingElseLoc, PrecedingLabel);
        if (SR.isInvalid())
          return SR;
        // A malformed heading ('template for (constexpr auto x(1))') is
        // recovered from as another statement.
        Expansion = dyn_cast_or_null<CXXExpansionStmt>(SR.get());
        if (!Expansion) {
          ExpansionDecl->setInvalidDecl();
          return StmtError();
        }
        ExpansionDecl->setStmt(Expansion);
        if (Errors.hasUnrecoverableErrorOccurred())
          ExpansionDecl->setInvalidDecl();
      }

      DeclSpec DS(AttrFactory);
      DeclGroupPtrTy DeclGroupPtr =
          Actions.FinalizeDeclaratorGroup(getCurScope(), DS, {ExpansionDecl});

      return Actions.ActOnDeclStmt(DeclGroupPtr, Expansion->getBeginLoc(),
                                   Expansion->getEndLoc());
    }

    SourceLocation DeclEnd;
    ParseTemplateDeclarationOrSpecialization(DeclaratorContext::Block, DeclEnd,
                                             getAccessSpecifierIfPresent());
    return StmtError();
  }

  case tok::kw_case:                // C99 6.8.1: labeled-statement
    return ParseCaseStatement(StmtCtx);

  case tok::kw_default:             // C99 6.8.1: labeled-statement
    return ParseDefaultStatement(StmtCtx);

  case tok::l_brace:                // C99 6.8.2: compound-statement
    return ParseCompoundStatement();
  case tok::semi: {                 // C99 6.8.3p3: expression[opt] ';'
    bool HasLeadingEmptyMacro = Tok.hasLeadingEmptyMacro();
    return Actions.ActOnNullStmt(ConsumeToken(), HasLeadingEmptyMacro);
  }

  case tok::kw_if:                  // C99 6.8.4.1: if-statement
    return ParseIfStatement(TrailingElseLoc);
  case tok::kw_switch:              // C99 6.8.4.2: switch-statement
    return ParseSwitchStatement(TrailingElseLoc, PrecedingLabel);

  case tok::kw_while:               // C99 6.8.5.1: while-statement
    return ParseWhileStatement(TrailingElseLoc, PrecedingLabel);
  case tok::kw_do:                  // C99 6.8.5.2: do-statement
    Res = ParseDoStatement(PrecedingLabel);
    SemiError = "do/while";
    break;
  case tok::kw_for:                 // C99 6.8.5.3: for-statement
    return ParseForStatement(TrailingElseLoc, PrecedingLabel);

  case tok::kw_goto:                // C99 6.8.6.1: goto-statement
    Res = ParseGotoStatement();
    SemiError = "goto";
    break;
  case tok::kw_continue:            // C99 6.8.6.2: continue-statement
    Res = ParseContinueStatement();
    SemiError = "continue";
    break;
  case tok::kw_break:               // C99 6.8.6.3: break-statement
    Res = ParseBreakStatement();
    SemiError = "break";
    break;
  case tok::kw_return:              // C99 6.8.6.4: return-statement
    Res = ParseReturnStatement();
    SemiError = "return";
    break;
  case tok::kw_co_return:            // C++ Coroutines: co_return statement
    Res = ParseReturnStatement();
    SemiError = "co_return";
    break;
  case tok::kw__Defer: // C defer TS: defer-statement
    return ParseDeferStatement(TrailingElseLoc);
  case tok::kw_do_return:            // do-expressions: do_return statement
    Res = ParseDoReturnStatement();
    SemiError = "do_return";
    break;

  case tok::kw_contract_assert: // C++26 assertion-statement ([stmt.contract.assert])
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs); // The attributes go after the keyword
    Res = ParseContractAssertStatement();
    SemiError = "contract_assert";
    break;

  case tok::kw_asm: {
    for (const ParsedAttr &AL : CXX11Attrs)
      // Could be relaxed if asm-related regular keyword attributes are
      // added later.
      (AL.isRegularKeywordAttribute()
           ? Diag(AL.getRange().getBegin(), diag::err_keyword_not_allowed)
           : Diag(AL.getRange().getBegin(), diag::warn_attribute_ignored))
          << AL;
    // Prevent these from being interpreted as statement attributes later on.
    CXX11Attrs.clear();
    ProhibitAttributes(GNUAttrs);
    bool msAsm = false;
    Res = ParseAsmStatement(msAsm);
    if (msAsm) return Res;
    SemiError = "asm";
    break;
  }

  case tok::kw___if_exists:
  case tok::kw___if_not_exists:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    ParseMicrosoftIfExistsStatement(Stmts);
    // An __if_exists block is like a compound statement, but it doesn't create
    // a new scope.
    return StmtEmpty();

  case tok::kw_try:                 // C++ 15: try-block
    return ParseCXXTryBlock();

  case tok::kw___try:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    return ParseSEHTryBlock();

  case tok::kw___leave:
    Res = ParseSEHLeaveStatement();
    SemiError = "__leave";
    break;

  case tok::annot_pragma_vis:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaVisibility();
    return StmtEmpty();

  case tok::annot_pragma_pack:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaPack();
    return StmtEmpty();

  case tok::annot_pragma_msstruct:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaMSStruct();
    return StmtEmpty();

  case tok::annot_pragma_align:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaAlign();
    return StmtEmpty();

  case tok::annot_pragma_weak:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaWeak();
    return StmtEmpty();

  case tok::annot_pragma_weakalias:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaWeakAlias();
    return StmtEmpty();

  case tok::annot_pragma_redefine_extname:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaRedefineExtname();
    return StmtEmpty();

  case tok::annot_pragma_fp_contract:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    Diag(Tok, diag::err_pragma_file_or_compound_scope) << "fp_contract";
    ConsumeAnnotationToken();
    return StmtError();

  case tok::annot_pragma_fp:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    Diag(Tok, diag::err_pragma_file_or_compound_scope) << "clang fp";
    ConsumeAnnotationToken();
    return StmtError();

  case tok::annot_pragma_fenv_access:
  case tok::annot_pragma_fenv_access_ms:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    Diag(Tok, diag::err_pragma_file_or_compound_scope)
        << (Kind == tok::annot_pragma_fenv_access ? "STDC FENV_ACCESS"
                                                    : "fenv_access");
    ConsumeAnnotationToken();
    return StmtEmpty();

  case tok::annot_pragma_fenv_round:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    Diag(Tok, diag::err_pragma_file_or_compound_scope) << "STDC FENV_ROUND";
    ConsumeAnnotationToken();
    return StmtError();

  case tok::annot_pragma_cx_limited_range:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    Diag(Tok, diag::err_pragma_file_or_compound_scope)
        << "STDC CX_LIMITED_RANGE";
    ConsumeAnnotationToken();
    return StmtError();

  case tok::annot_pragma_float_control:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    Diag(Tok, diag::err_pragma_file_or_compound_scope) << "float_control";
    ConsumeAnnotationToken();
    return StmtError();

  case tok::annot_pragma_opencl_extension:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaOpenCLExtension();
    return StmtEmpty();

  case tok::annot_pragma_captured:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    return HandlePragmaCaptured();

  case tok::annot_pragma_openmp:
    // Prohibit attributes that are not OpenMP attributes, but only before
    // processing a #pragma omp clause.
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    [[fallthrough]];
  case tok::annot_attr_openmp:
    // Do not prohibit attributes if they were OpenMP attributes.
    return ParseOpenMPDeclarativeOrExecutableDirective(StmtCtx);

  case tok::annot_pragma_openacc:
    return ParseOpenACCDirectiveStmt();

  case tok::annot_pragma_ms_pointers_to_members:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaMSPointersToMembers();
    return StmtEmpty();

  case tok::annot_pragma_ms_pragma:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaMSPragma();
    return StmtEmpty();

  case tok::annot_pragma_ms_vtordisp:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaMSVtorDisp();
    return StmtEmpty();

  case tok::annot_pragma_loop_hint:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    return ParsePragmaLoopHint(Stmts, StmtCtx, TrailingElseLoc, CXX11Attrs,
                               PrecedingLabel);

  case tok::annot_pragma_dump:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaDump();
    return StmtEmpty();

  case tok::annot_pragma_attribute:
    ProhibitAttributes(CXX11Attrs);
    ProhibitAttributes(GNUAttrs);
    HandlePragmaAttribute();
    return StmtEmpty();
  }

  // If we reached this code, the statement must end in a semicolon.
  if (!TryConsumeToken(tok::semi) && !Res.isInvalid()) {
    // If the result was valid, then we do want to diagnose this.  Use
    // ExpectAndConsume to emit the diagnostic, even though we know it won't
    // succeed.
    ExpectAndConsume(tok::semi, diag::err_expected_semi_after_stmt, SemiError);
    // Skip until we see a } or ;, but don't eat it.
    SkipUntil(tok::r_brace, StopAtSemi | StopBeforeMatch);
  }

  return Res;
}

StmtResult Parser::ParseExprStatement(ParsedStmtContext StmtCtx) {
  // If a case keyword is missing, this is where it should be inserted.
  Token OldToken = Tok;

  ExprStatementTokLoc = Tok.getLocation();

  // expression[opt] ';'
  ExprResult Expr(ParseExpression());
  if (Expr.isInvalid()) {
    // If the expression is invalid, skip ahead to the next semicolon or '}'.
    // Not doing this opens us up to the possibility of infinite loops if
    // ParseExpression does not consume any tokens.
    SkipUntil(tok::r_brace, StopAtSemi | StopBeforeMatch);
    if (Tok.is(tok::semi))
      ConsumeToken();
    return Actions.ActOnExprStmtError();
  }

  if (Tok.is(tok::colon) && getCurScope()->isSwitchScope() &&
      Actions.CheckCaseExpression(Expr.get())) {
    // If a constant expression is followed by a colon inside a switch block,
    // suggest a missing case keyword.
    Diag(OldToken, diag::err_expected_case_before_expression)
      << FixItHint::CreateInsertion(OldToken.getLocation(), "case ");

    // Recover parsing as a case statement.
    return ParseCaseStatement(StmtCtx, /*MissingCase=*/true, Expr);
  }

  // In a do-expression, if we see an expression followed by '}' (no semicolon),
  // treat it as an implicit do_return.
  if ((StmtCtx & ParsedStmtContext::InDoExpr) != ParsedStmtContext() &&
      Tok.is(tok::r_brace)) {
    return Actions.ActOnDoReturnStmt(OldToken.getLocation(), Expr.get(),
                                     getCurScope());
  }

  Token *CurTok = nullptr;
  // If the semicolon is missing at the end of REPL input, we want to print
  // the result. Note we shouldn't eat the token since the callback needs it.
  if (Tok.is(tok::annot_repl_input_end))
    CurTok = &Tok;
  else
    // Otherwise, eat the semicolon.
    ExpectAndConsumeSemi(diag::err_expected_semi_after_expr);

  StmtResult R = handleExprStmt(Expr, StmtCtx);
  if (CurTok && !R.isInvalid())
    CurTok->setAnnotationValue(R.get());

  return R;
}

StmtResult Parser::ParseMatchStatement(bool MissingSubjectParens) {
  ExprStatementTokLoc = Tok.getLocation();
  ExprResult Expr =
      ParseMatchSelection(/*IsStatement=*/true, MissingSubjectParens);
  if (Expr.isInvalid())
    return Actions.ActOnExprStmtError();
  return Actions.ActOnExprStmt(Expr, /*DiscardedValue=*/true);
}

StmtResult Parser::ParseSEHTryBlock() {
  assert(Tok.is(tok::kw___try) && "Expected '__try'");
  SourceLocation TryLoc = ConsumeToken();

  if (Tok.isNot(tok::l_brace))
    return StmtError(Diag(Tok, diag::err_expected) << tok::l_brace);

  StmtResult TryBlock(ParseCompoundStatement(
      /*isStmtExpr=*/false, /*isDoExpr=*/false,
      Scope::DeclScope | Scope::CompoundStmtScope | Scope::SEHTryScope));
  if (TryBlock.isInvalid())
    return TryBlock;

  StmtResult Handler;
  if (Tok.is(tok::identifier) &&
      Tok.getIdentifierInfo() == getSEHExceptKeyword()) {
    SourceLocation Loc = ConsumeToken();
    Handler = ParseSEHExceptBlock(Loc);
  } else if (Tok.is(tok::kw___finally)) {
    SourceLocation Loc = ConsumeToken();
    Handler = ParseSEHFinallyBlock(Loc);
  } else {
    return StmtError(Diag(Tok, diag::err_seh_expected_handler));
  }

  if(Handler.isInvalid())
    return Handler;

  return Actions.ActOnSEHTryBlock(false /* IsCXXTry */,
                                  TryLoc,
                                  TryBlock.get(),
                                  Handler.get());
}

StmtResult Parser::ParseSEHExceptBlock(SourceLocation ExceptLoc) {
  PoisonIdentifierRAIIObject raii(Ident__exception_code, false),
    raii2(Ident___exception_code, false),
    raii3(Ident_GetExceptionCode, false);

  if (ExpectAndConsume(tok::l_paren))
    return StmtError();

  ParseScope ExpectScope(this, Scope::DeclScope | Scope::ControlScope |
                                   Scope::SEHExceptScope);

  if (getLangOpts().Borland) {
    Ident__exception_info->setIsPoisoned(false);
    Ident___exception_info->setIsPoisoned(false);
    Ident_GetExceptionInfo->setIsPoisoned(false);
  }

  ExprResult FilterExpr;
  {
    ParseScopeFlags FilterScope(this, getCurScope()->getFlags() |
                                          Scope::SEHFilterScope);
    FilterExpr = ParseExpression();
  }

  if (getLangOpts().Borland) {
    Ident__exception_info->setIsPoisoned(true);
    Ident___exception_info->setIsPoisoned(true);
    Ident_GetExceptionInfo->setIsPoisoned(true);
  }

  if(FilterExpr.isInvalid())
    return StmtError();

  if (ExpectAndConsume(tok::r_paren))
    return StmtError();

  if (Tok.isNot(tok::l_brace))
    return StmtError(Diag(Tok, diag::err_expected) << tok::l_brace);

  StmtResult Block(ParseCompoundStatement());

  if(Block.isInvalid())
    return Block;

  return Actions.ActOnSEHExceptBlock(ExceptLoc, FilterExpr.get(), Block.get());
}

StmtResult Parser::ParseSEHFinallyBlock(SourceLocation FinallyLoc) {
  PoisonIdentifierRAIIObject raii(Ident__abnormal_termination, false),
    raii2(Ident___abnormal_termination, false),
    raii3(Ident_AbnormalTermination, false);

  if (Tok.isNot(tok::l_brace))
    return StmtError(Diag(Tok, diag::err_expected) << tok::l_brace);

  ParseScope FinallyScope(this, 0);
  Actions.ActOnStartSEHFinallyBlock();

  StmtResult Block(ParseCompoundStatement());
  if(Block.isInvalid()) {
    Actions.ActOnAbortSEHFinallyBlock();
    return Block;
  }

  return Actions.ActOnFinishSEHFinallyBlock(FinallyLoc, Block.get());
}

/// Handle __leave
///
/// seh-leave-statement:
///   '__leave' ';'
///
StmtResult Parser::ParseSEHLeaveStatement() {
  SourceLocation LeaveLoc = ConsumeToken();  // eat the '__leave'.
  return Actions.ActOnSEHLeaveStmt(LeaveLoc, getCurScope());
}

static void DiagnoseLabelFollowedByDecl(Parser &P, const Stmt *SubStmt) {
  // When in C mode (but not Microsoft extensions mode), diagnose use of a
  // label that is followed by a declaration rather than a statement.
  if (!P.getLangOpts().CPlusPlus && !P.getLangOpts().MicrosoftExt &&
      isa<DeclStmt>(SubStmt)) {
    P.Diag(SubStmt->getBeginLoc(),
           P.getLangOpts().C23
               ? diag::warn_c23_compat_label_followed_by_declaration
               : diag::ext_c_label_followed_by_declaration);
  }
}

StmtResult Parser::ParseLabeledStatement(ParsedAttributes &Attrs,
                                         ParsedStmtContext StmtCtx,
                                         LabelDecl *PrecedingLabel) {
  assert(Tok.is(tok::identifier) && Tok.getIdentifierInfo() &&
         "Not an identifier!");

  // [OpenMP 5.1] 2.1.3: A stand-alone directive may not be used in place of a
  // substatement in a selection statement, in place of the loop body in an
  // iteration statement, or in place of the statement that follows a label.
  StmtCtx &= ~ParsedStmtContext::AllowStandaloneOpenMPDirectives;

  Token IdentTok = Tok;  // Save the whole token.
  ConsumeToken();  // eat the identifier.

  assert(Tok.is(tok::colon) && "Not a label!");

  // identifier ':' statement
  SourceLocation ColonLoc = ConsumeToken();

  LabelDecl *LD = Actions.LookupOrCreateLabelForStmt(
      IdentTok.getIdentifierInfo(), IdentTok.getLocation());

  // The labels of the statement that follows: those that precede this label
  // ('a: b: while' labels the loop with both), and this one.
  SmallVector<LabelDecl *, 2> ChainOfBody;
  if (PrecedingLabel)
    ChainOfBody.assign(LabelChain.begin(), LabelChain.end());
  ChainOfBody.push_back(LD);
  SmallVector<LabelDecl *, 2> SavedChain = std::move(LabelChain);
  LabelChain = std::move(ChainOfBody);

  // Read label attributes, if present.
  StmtResult SubStmt;
  if (Tok.is(tok::kw___attribute)) {
    ParsedAttributes TempAttrs(AttrFactory);
    ParseGNUAttributes(TempAttrs);

    // In C++, GNU attributes only apply to the label if they are followed by a
    // semicolon, to disambiguate label attributes from attributes on a labeled
    // declaration.
    //
    // This doesn't quite match what GCC does; if the attribute list is empty
    // and followed by a semicolon, GCC will reject (it appears to parse the
    // attributes as part of a statement in that case). That looks like a bug.
    if (!getLangOpts().CPlusPlus || Tok.is(tok::semi))
      Attrs.takeAllAppendingFrom(TempAttrs);
    else {
      StmtVector Stmts;
      ParsedAttributes EmptyCXX11Attrs(AttrFactory);
      SubStmt = ParseStatementOrDeclarationAfterAttributes(
          Stmts, StmtCtx, /*TrailingElseLoc=*/nullptr, EmptyCXX11Attrs,
          TempAttrs, LD);
      if (!TempAttrs.empty() && !SubStmt.isInvalid())
        SubStmt = Actions.ActOnAttributedStmt(TempAttrs, SubStmt.get());
    }
  }

  // The label may have no statement following it
  if (SubStmt.isUnset() && Tok.is(tok::r_brace)) {
    DiagnoseLabelAtEndOfCompoundStatement();
    SubStmt = Actions.ActOnNullStmt(ColonLoc);
  }

  // If we've not parsed a statement yet, parse one now.
  if (SubStmt.isUnset())
    SubStmt = ParseStatement(nullptr, StmtCtx, LD);

  // Broken substmt shouldn't prevent the label from being added to the AST.
  if (SubStmt.isInvalid())
    SubStmt = Actions.ActOnNullStmt(ColonLoc);

  LabelChain = std::move(SavedChain);

  DiagnoseLabelFollowedByDecl(*this, SubStmt.get());

  Actions.ProcessDeclAttributeList(Actions.CurScope, LD, Attrs);
  Attrs.clear();

  return Actions.ActOnLabelStmt(IdentTok.getLocation(), LD, ColonLoc,
                                SubStmt.get());
}
/// ParseCaseStatement
///       labeled-statement:
///         'case' constant-expression ':' statement
/// [GNU]   'case' constant-expression '...' constant-expression ':' statement
///
StmtResult Parser::ParseCaseStatement(ParsedStmtContext StmtCtx,
                                      bool MissingCase, ExprResult Expr) {
  assert((MissingCase || Tok.is(tok::kw_case)) && "Not a case stmt!");

  // [OpenMP 5.1] 2.1.3: A stand-alone directive may not be used in place of a
  // substatement in a selection statement, in place of the loop body in an
  // iteration statement, or in place of the statement that follows a label.
  StmtCtx &= ~ParsedStmtContext::AllowStandaloneOpenMPDirectives;

  // It is very common for code to contain many case statements recursively
  // nested, as in (but usually without indentation):
  //  case 1:
  //    case 2:
  //      case 3:
  //         case 4:
  //           case 5: etc.
  //
  // Parsing this naively works, but is both inefficient and can cause us to run
  // out of stack space in our recursive descent parser.  As a special case,
  // flatten this recursion into an iterative loop.  This is complex and gross,
  // but all the grossness is constrained to ParseCaseStatement (and some
  // weirdness in the actions), so this is just local grossness :).

  // TopLevelCase - This is the highest level we have parsed.  'case 1' in the
  // example above.
  StmtResult TopLevelCase(true);

  // DeepestParsedCaseStmt - This is the deepest statement we have parsed, which
  // gets updated each time a new case is parsed, and whose body is unset so
  // far.  When parsing 'case 4', this is the 'case 3' node.
  Stmt *DeepestParsedCaseStmt = nullptr;

  // While we have case statements, eat and stack them.
  SourceLocation ColonLoc;
  do {
    SourceLocation CaseLoc = MissingCase ? Expr.get()->getExprLoc() :
                                           ConsumeToken();  // eat the 'case'.
    ColonLoc = SourceLocation();

    for (Scope *S = getCurScope(); S; S = S->getParent()) {
      if (S->getFlags() & (Scope::SwitchScope | Scope::FnScope))
        break;
      if (S->getFlags() & Scope::ExpansionStmtScope) {
        Diag(CaseLoc, diag::err_expanded_case_label);
        break;
      }
    }

    if (Tok.is(tok::code_completion)) {
      cutOffParsing();
      Actions.CodeCompletion().CodeCompleteCase(getCurScope());
      return StmtError();
    }

    /// We don't want to treat 'case x : y' as a potential typo for 'case x::y'.
    /// Disable this form of error recovery while we're parsing the case
    /// expression.
    ColonProtectionRAIIObject ColonProtection(*this);

    ExprResult LHS;
    if (!MissingCase) {
      LHS = ParseCaseExpression(CaseLoc);
      if (LHS.isInvalid()) {
        // If constant-expression is parsed unsuccessfully, recover by skipping
        // current case statement (moving to the colon that ends it).
        if (!SkipUntil(tok::colon, tok::r_brace, StopAtSemi | StopBeforeMatch))
          return StmtError();
      }
    } else {
      LHS = Actions.ActOnCaseExpr(CaseLoc, Expr);
      MissingCase = false;
    }

    // GNU case range extension.
    SourceLocation DotDotDotLoc;
    ExprResult RHS;
    if (TryConsumeToken(tok::ellipsis, DotDotDotLoc)) {
      // In C++, this is a GNU extension. In C, it's a C2y extension.
      unsigned DiagId;
      if (getLangOpts().CPlusPlus)
        DiagId = diag::ext_gnu_case_range;
      else if (getLangOpts().C2y)
        DiagId = diag::warn_c23_compat_case_range;
      else
        DiagId = diag::ext_c2y_case_range;
      Diag(DotDotDotLoc, DiagId);
      RHS = ParseCaseExpression(CaseLoc);
      if (RHS.isInvalid()) {
        if (!SkipUntil(tok::colon, tok::r_brace, StopAtSemi | StopBeforeMatch))
          return StmtError();
      }
    }

    ColonProtection.restore();

    if (TryConsumeToken(tok::colon, ColonLoc)) {
    } else if (TryConsumeToken(tok::semi, ColonLoc) ||
               TryConsumeToken(tok::coloncolon, ColonLoc)) {
      // Treat "case blah;" or "case blah::" as a typo for "case blah:".
      Diag(ColonLoc, diag::err_expected_after)
          << "'case'" << tok::colon
          << FixItHint::CreateReplacement(ColonLoc, ":");
    } else {
      SourceLocation ExpectedLoc = getEndOfPreviousToken();

      Diag(ExpectedLoc, diag::err_expected_after)
          << "'case'" << tok::colon
          << FixItHint::CreateInsertion(ExpectedLoc, ":");

      ColonLoc = ExpectedLoc;
    }

    StmtResult Case =
        Actions.ActOnCaseStmt(CaseLoc, LHS, DotDotDotLoc, RHS, ColonLoc);

    // If we had a sema error parsing this case, then just ignore it and
    // continue parsing the sub-stmt.
    if (Case.isInvalid()) {
      if (TopLevelCase.isInvalid())  // No parsed case stmts.
        return ParseStatement(/*TrailingElseLoc=*/nullptr, StmtCtx);
      // Otherwise, just don't add it as a nested case.
    } else {
      // If this is the first case statement we parsed, it becomes TopLevelCase.
      // Otherwise we link it into the current chain.
      Stmt *NextDeepest = Case.get();
      if (TopLevelCase.isInvalid())
        TopLevelCase = Case;
      else
        Actions.ActOnCaseStmtBody(DeepestParsedCaseStmt, Case.get());
      DeepestParsedCaseStmt = NextDeepest;
    }

    // Handle all case statements.
  } while (Tok.is(tok::kw_case));

  // If we found a non-case statement, start by parsing it.
  StmtResult SubStmt;

  if (Tok.is(tok::r_brace)) {
    // "switch (X) { case 4: }", is valid and is treated as if label was
    // followed by a null statement.
    DiagnoseLabelAtEndOfCompoundStatement();
    SubStmt = Actions.ActOnNullStmt(ColonLoc);
  } else {
    SubStmt = ParseStatement(/*TrailingElseLoc=*/nullptr, StmtCtx);
  }

  // Install the body into the most deeply-nested case.
  if (DeepestParsedCaseStmt) {
    // Broken sub-stmt shouldn't prevent forming the case statement properly.
    if (SubStmt.isInvalid())
      SubStmt = Actions.ActOnNullStmt(SourceLocation());
    DiagnoseLabelFollowedByDecl(*this, SubStmt.get());
    Actions.ActOnCaseStmtBody(DeepestParsedCaseStmt, SubStmt.get());
  }

  // Return the top level parsed statement tree.
  return TopLevelCase;
}

StmtResult Parser::ParseDefaultStatement(ParsedStmtContext StmtCtx) {
  assert(Tok.is(tok::kw_default) && "Not a default stmt!");

  // [OpenMP 5.1] 2.1.3: A stand-alone directive may not be used in place of a
  // substatement in a selection statement, in place of the loop body in an
  // iteration statement, or in place of the statement that follows a label.
  StmtCtx &= ~ParsedStmtContext::AllowStandaloneOpenMPDirectives;

  SourceLocation DefaultLoc = ConsumeToken();  // eat the 'default'.

  for (Scope *S = getCurScope(); S; S = S->getParent()) {
    if (S->getFlags() & (Scope::SwitchScope | Scope::FnScope))
      break;
    if (S->getFlags() & Scope::ExpansionStmtScope) {
      Diag(DefaultLoc, diag::err_expanded_case_label);
      break;
    }
  }

  SourceLocation ColonLoc;
  if (TryConsumeToken(tok::colon, ColonLoc)) {
  } else if (TryConsumeToken(tok::semi, ColonLoc)) {
    // Treat "default;" as a typo for "default:".
    Diag(ColonLoc, diag::err_expected_after)
        << "'default'" << tok::colon
        << FixItHint::CreateReplacement(ColonLoc, ":");
  } else {
    SourceLocation ExpectedLoc = PP.getLocForEndOfToken(PrevTokLocation);
    Diag(ExpectedLoc, diag::err_expected_after)
        << "'default'" << tok::colon
        << FixItHint::CreateInsertion(ExpectedLoc, ":");
    ColonLoc = ExpectedLoc;
  }

  StmtResult SubStmt;

  if (Tok.is(tok::r_brace)) {
    // "switch (X) {... default: }", is valid and is treated as if label was
    // followed by a null statement.
    DiagnoseLabelAtEndOfCompoundStatement();
    SubStmt = Actions.ActOnNullStmt(ColonLoc);
  } else {
    SubStmt = ParseStatement(/*TrailingElseLoc=*/nullptr, StmtCtx);
  }

  // Broken sub-stmt shouldn't prevent forming the case statement properly.
  if (SubStmt.isInvalid())
    SubStmt = Actions.ActOnNullStmt(ColonLoc);

  DiagnoseLabelFollowedByDecl(*this, SubStmt.get());
  return Actions.ActOnDefaultStmt(DefaultLoc, ColonLoc,
                                  SubStmt.get(), getCurScope());
}

StmtResult Parser::ParseCompoundStatement(bool isStmtExpr, bool isDoExpr) {
  return ParseCompoundStatement(isStmtExpr, isDoExpr,
                                Scope::DeclScope | Scope::CompoundStmtScope);
}

StmtResult Parser::ParseCompoundStatement(bool isStmtExpr, bool isDoExpr,
                                          Scope::FlagsType ScopeFlags) {
  assert(Tok.is(tok::l_brace) && "Not a compound stmt!");

  // Enter a scope to hold everything within the compound stmt.  Compound
  // statements can always hold declarations.
  ParseScope CompoundScope(this, ScopeFlags);

  // Parse the statements in the body.
  StmtResult R;
  StackHandler.runWithSufficientStackSpace(Tok.getLocation(), [&, this]() {
    R = ParseCompoundStatementBody(isStmtExpr, isDoExpr);
  });
  return R;
}

void Parser::ParseCompoundStatementLeadingPragmas() {
  bool checkForPragmas = true;
  while (checkForPragmas) {
    switch (Tok.getKind()) {
    case tok::annot_pragma_vis:
      HandlePragmaVisibility();
      break;
    case tok::annot_pragma_pack:
      HandlePragmaPack();
      break;
    case tok::annot_pragma_msstruct:
      HandlePragmaMSStruct();
      break;
    case tok::annot_pragma_align:
      HandlePragmaAlign();
      break;
    case tok::annot_pragma_weak:
      HandlePragmaWeak();
      break;
    case tok::annot_pragma_weakalias:
      HandlePragmaWeakAlias();
      break;
    case tok::annot_pragma_redefine_extname:
      HandlePragmaRedefineExtname();
      break;
    case tok::annot_pragma_opencl_extension:
      HandlePragmaOpenCLExtension();
      break;
    case tok::annot_pragma_fp_contract:
      HandlePragmaFPContract();
      break;
    case tok::annot_pragma_fp:
      HandlePragmaFP();
      break;
    case tok::annot_pragma_fenv_access:
    case tok::annot_pragma_fenv_access_ms:
      HandlePragmaFEnvAccess();
      break;
    case tok::annot_pragma_fenv_round:
      HandlePragmaFEnvRound();
      break;
    case tok::annot_pragma_cx_limited_range:
      HandlePragmaCXLimitedRange();
      break;
    case tok::annot_pragma_float_control:
      HandlePragmaFloatControl();
      break;
    case tok::annot_pragma_ms_pointers_to_members:
      HandlePragmaMSPointersToMembers();
      break;
    case tok::annot_pragma_ms_pragma:
      HandlePragmaMSPragma();
      break;
    case tok::annot_pragma_ms_vtordisp:
      HandlePragmaMSVtorDisp();
      break;
    case tok::annot_pragma_dump:
      HandlePragmaDump();
      break;
    default:
      checkForPragmas = false;
      break;
    }
  }

}

void Parser::DiagnoseLabelAtEndOfCompoundStatement() {
  if (getLangOpts().CPlusPlus) {
    Diag(Tok, getLangOpts().CPlusPlus23
                  ? diag::warn_cxx20_compat_label_end_of_compound_statement
                  : diag::ext_cxx_label_end_of_compound_statement);
  } else {
    Diag(Tok, getLangOpts().C23
                  ? diag::warn_c23_compat_label_end_of_compound_statement
                  : diag::ext_c_label_end_of_compound_statement);
  }
}

bool Parser::ConsumeNullStmt(StmtVector &Stmts) {
  if (!Tok.is(tok::semi))
    return false;

  SourceLocation StartLoc = Tok.getLocation();
  SourceLocation EndLoc;

  while (Tok.is(tok::semi) && !Tok.hasLeadingEmptyMacro() &&
         Tok.getLocation().isValid() && !Tok.getLocation().isMacroID()) {
    EndLoc = Tok.getLocation();

    // Don't just ConsumeToken() this tok::semi, do store it in AST.
    StmtResult R =
        ParseStatementOrDeclaration(Stmts, ParsedStmtContext::SubStmt);
    if (R.isUsable())
      Stmts.push_back(R.get());
  }

  // Did not consume any extra semi.
  if (EndLoc.isInvalid())
    return false;

  Diag(StartLoc, diag::warn_null_statement)
      << FixItHint::CreateRemoval(SourceRange(StartLoc, EndLoc));
  return true;
}

StmtResult Parser::handleExprStmt(ExprResult E, ParsedStmtContext StmtCtx) {
  bool IsStmtExprResult = false;
  if ((StmtCtx & ParsedStmtContext::InStmtExpr) != ParsedStmtContext()) {
    // Look ahead to see if the next two tokens close the statement expression;
    // if so, this expression statement is the last statement in a
    // statment expression.
    IsStmtExprResult = Tok.is(tok::r_brace) && NextToken().is(tok::r_paren);
  }

  if (IsStmtExprResult)
    E = Actions.ActOnStmtExprResult(E);
  return Actions.ActOnExprStmt(E, /*DiscardedValue=*/!IsStmtExprResult);
}

void Parser::ParseCompoundStatementSequence(StmtVector &Stmts,
                                            ParsedStmtContext StmtCtx,
                                            bool &LastIsError) {
  while (!tryParseMisplacedModuleImport() && Tok.isNot(tok::r_brace) &&
         Tok.isNot(tok::eof)) {
    if (Tok.is(tok::annot_pragma_unused)) {
      HandlePragmaUnused();
      continue;
    }

    if (ConsumeNullStmt(Stmts))
      continue;

    StmtResult R;
    if (Tok.isNot(tok::kw___extension__)) {
      R = ParseStatementOrDeclaration(Stmts, StmtCtx);
    } else {
      // __extension__ can start declarations and it can also be a unary
      // operator for expressions.  Consume multiple __extension__ markers here
      // until we can determine which is which.
      // FIXME: This loses extension expressions in the AST!
      SourceLocation ExtLoc = ConsumeToken();
      while (Tok.is(tok::kw___extension__))
        ConsumeToken();

      ParsedAttributes attrs(AttrFactory);
      MaybeParseCXX11Attributes(attrs, /*MightBeObjCMessageSend*/ true);

      // If this is the start of a declaration, parse it as such.
      if (isDeclarationStatement()) {
        // __extension__ silences extension warnings in the subdeclaration.
        // FIXME: Save the __extension__ on the decl as a node somehow?
        ExtensionRAIIObject O(Diags);

        SourceLocation DeclStart = Tok.getLocation(), DeclEnd;
        ParsedAttributes DeclSpecAttrs(AttrFactory);
        DeclGroupPtrTy Res = ParseDeclaration(DeclaratorContext::Block, DeclEnd,
                                              attrs, DeclSpecAttrs);
        R = Actions.ActOnDeclStmt(Res, DeclStart, DeclEnd);
      } else {
        // Otherwise this was a unary __extension__ marker.
        ExprResult Res(ParseExpressionWithLeadingExtension(ExtLoc));

        if (Res.isInvalid()) {
          SkipUntil(tok::semi);
          continue;
        }

        // Eat the semicolon at the end of stmt and convert the expr into a
        // statement.
        ExpectAndConsumeSemi(diag::err_expected_semi_after_expr);
        R = handleExprStmt(Res, StmtCtx);
        if (R.isUsable())
          R = Actions.ActOnAttributedStmt(attrs, R.get());
      }
    }

    if (R.isUsable())
      Stmts.push_back(R.get());
    LastIsError = R.isInvalid();

    // Pick up any statements injected by consteval blocks
    // (e.g., return statements from queue_injection).
    if (!Actions.PendingInjectedStmts.empty()) {
      Stmts.append(Actions.PendingInjectedStmts.begin(),
                   Actions.PendingInjectedStmts.end());
      Actions.PendingInjectedStmts.clear();
    }
  }
}

StmtResult Parser::ParseCompoundStatementBody(bool isStmtExpr, bool isDoExpr) {
  PrettyStackTraceLoc CrashInfo(PP.getSourceManager(),
                                Tok.getLocation(),
                                "in compound statement ('{}')");

  // Record the current FPFeatures, restore on leaving the
  // compound statement.
  Sema::FPFeaturesStateRAII SaveFPFeatures(Actions);

  InMessageExpressionRAIIObject InMessage(*this, false);
  BalancedDelimiterTracker T(*this, tok::l_brace);
  if (T.consumeOpen())
    return StmtError();

  Sema::CompoundScopeRAII CompoundScope(Actions, isStmtExpr);

  // A statement of this one frees the template-ids that it annotates, not those
  // of what this is part of: the declaration of a function whose signature has
  // a lambda-expression (or a statement-expression, or a do-expression) is not
  // complete, and its name is a template-id when it is declared as a
  // specialization ('template <> auto f<int>(int) -> decltype([] { return 1;
  // }())').
  KeepTemplateIdsRAII KeepTemplateIds(*this);

  // Parse any pragmas at the beginning of the compound statement.
  ParseCompoundStatementLeadingPragmas();
  Actions.ActOnAfterCompoundStatementLeadingPragmas();

  StmtVector Stmts;

  // "__label__ X, Y, Z;" is the GNU "Local Label" extension.  These are
  // only allowed at the start of a compound stmt regardless of the language.
  while (Tok.is(tok::kw___label__)) {
    SourceLocation LabelLoc = ConsumeToken();

    SmallVector<Decl *, 4> DeclsInGroup;
    while (true) {
      if (Tok.isNot(tok::identifier)) {
        Diag(Tok, diag::err_expected) << tok::identifier;
        break;
      }

      IdentifierInfo *II = Tok.getIdentifierInfo();
      SourceLocation IdLoc = ConsumeToken();
      DeclsInGroup.push_back(Actions.LookupOrCreateLabel(II, IdLoc, LabelLoc));

      if (!TryConsumeToken(tok::comma))
        break;
    }

    DeclSpec DS(AttrFactory);
    DeclGroupPtrTy Res =
        Actions.FinalizeDeclaratorGroup(getCurScope(), DS, DeclsInGroup);
    StmtResult R = Actions.ActOnDeclStmt(Res, LabelLoc, Tok.getLocation());

    ExpectAndConsumeSemi(diag::err_expected_semi_declaration);
    if (R.isUsable())
      Stmts.push_back(R.get());
  }

  ParsedStmtContext SubStmtCtx =
      ParsedStmtContext::Compound |
      (isStmtExpr ? ParsedStmtContext::InStmtExpr : ParsedStmtContext()) |
      (isDoExpr ? ParsedStmtContext::InDoExpr : ParsedStmtContext());

  // Save outer pending injected stmts so a nested compound being parsed
  // through this loop can't drain stmts that belong to the enclosing scope.
  SmallVector<Stmt *> SavedPendingInjected;
  SavedPendingInjected.swap(Actions.PendingInjectedStmts);
  unsigned SavedInjectedLocalDeclsForLookupSize =
      Actions.InjectedLocalDeclsForLookup.size();
  auto RestorePending = llvm::make_scope_exit([&] {
    SavedPendingInjected.swap(Actions.PendingInjectedStmts);
    Actions.InjectedLocalDeclsForLookup.resize(
        SavedInjectedLocalDeclsForLookupSize);
  });

  bool LastIsError = false;
  ParseCompoundStatementSequence(Stmts, SubStmtCtx, LastIsError);
  // StmtExpr needs to do copy initialization for last statement.
  // If last statement is invalid, the last statement in `Stmts` will be
  // incorrect. Then the whole compound statement should also be marked as
  // invalid to prevent subsequent errors.
  if (isStmtExpr && LastIsError && !Stmts.empty())
    return StmtError();

  // Warn the user that using option `-ffp-eval-method=source` on a
  // 32-bit target and feature `sse` disabled, or using
  // `pragma clang fp eval_method=source` and feature `sse` disabled, is not
  // supported.
  if (!PP.getTargetInfo().supportSourceEvalMethod() &&
      (PP.getLastFPEvalPragmaLocation().isValid() ||
       PP.getCurrentFPEvalMethod() ==
           LangOptions::FPEvalMethodKind::FEM_Source))
    Diag(Tok.getLocation(),
         diag::warn_no_support_for_eval_method_source_on_m32);

  SourceLocation CloseLoc = Tok.getLocation();

  // We broke out of the while loop because we found a '}' or EOF.
  if (!T.consumeClose()) {
    // If this is the '})' of a statement expression, check that it's written
    // in a sensible way.
    if (isStmtExpr && Tok.is(tok::r_paren))
      checkCompoundToken(CloseLoc, tok::r_brace, CompoundToken::StmtExprEnd);
  } else {
    // Recover by creating a compound statement with what we parsed so far,
    // instead of dropping everything and returning StmtError().
  }

  if (T.getCloseLocation().isValid())
    CloseLoc = T.getCloseLocation();

  return Actions.ActOnCompoundStmt(T.getOpenLocation(), CloseLoc,
                                   Stmts, isStmtExpr);
}

bool Parser::ParseParenExprOrCondition(StmtResult *InitStmt,
                                       Sema::ConditionResult &Cond,
                                       SourceLocation Loc,
                                       Sema::ConditionKind CK,
                                       SourceLocation &LParenLoc,
                                       SourceLocation &RParenLoc,
                                       InjectedDeclSet *InjectedDecls) {
  BalancedDelimiterTracker T(*this, tok::l_paren);
  T.consumeOpen();
  SourceLocation Start = Tok.getLocation();

  if (getLangOpts().CPlusPlus) {
    Cond = ParseCXXCondition(InitStmt, Loc, CK, false, InjectedDecls);
  } else {
    ExprResult CondExpr = ParseExpression();

    // If required, convert to a boolean value.
    if (CondExpr.isInvalid())
      Cond = Sema::ConditionError();
    else
      Cond = Actions.ActOnCondition(getCurScope(), Loc, CondExpr.get(), CK,
                                    /*MissingOK=*/false);
  }

  // If the parser was confused by the condition and we don't have a ')', try to
  // recover by skipping ahead to a semi and bailing out.  If condexp is
  // semantically invalid but we have well formed code, keep going.
  if (Cond.isInvalid() && Tok.isNot(tok::r_paren)) {
    SkipUntil(tok::semi);
    // Skipping may have stopped if it found the containing ')'.  If so, we can
    // continue parsing the if statement.
    if (Tok.isNot(tok::r_paren))
      return true;
  }

  if (Cond.isInvalid()) {
    ExprResult CondExpr = Actions.CreateRecoveryExpr(
        Start, Tok.getLocation() == Start ? Start : PrevTokLocation, {},
        Actions.PreferredConditionType(CK));
    if (!CondExpr.isInvalid())
      Cond = Actions.ActOnCondition(getCurScope(), Loc, CondExpr.get(), CK,
                                    /*MissingOK=*/false);
  }

  // Either the condition is valid or the rparen is present.
  T.consumeClose();
  LParenLoc = T.getOpenLocation();
  RParenLoc = T.getCloseLocation();

  // Check for extraneous ')'s to catch things like "if (foo())) {".  We know
  // that all callers are looking for a statement after the condition, so ")"
  // isn't valid.
  while (Tok.is(tok::r_paren)) {
    Diag(Tok, diag::err_extraneous_rparen_in_condition)
      << FixItHint::CreateRemoval(Tok.getLocation());
    ConsumeParen();
  }

  return false;
}

namespace {

enum MisleadingStatementKind { MSK_if, MSK_else, MSK_for, MSK_while };

struct MisleadingIndentationChecker {
  Parser &P;
  SourceLocation StmtLoc;
  SourceLocation PrevLoc;
  unsigned NumDirectives;
  MisleadingStatementKind Kind;
  bool ShouldSkip;
  MisleadingIndentationChecker(Parser &P, MisleadingStatementKind K,
                               SourceLocation SL)
      : P(P), StmtLoc(SL), PrevLoc(P.getCurToken().getLocation()),
        NumDirectives(P.getPreprocessor().getNumDirectives()), Kind(K),
        ShouldSkip(P.getCurToken().is(tok::l_brace)) {
    if (!P.MisleadingIndentationElseLoc.isInvalid()) {
      StmtLoc = P.MisleadingIndentationElseLoc;
      P.MisleadingIndentationElseLoc = SourceLocation();
    }
    if (Kind == MSK_else && !ShouldSkip)
      P.MisleadingIndentationElseLoc = SL;
  }

  /// Compute the column number will aligning tabs on TabStop (-ftabstop), this
  /// gives the visual indentation of the SourceLocation.
  static unsigned getVisualIndentation(SourceManager &SM, SourceLocation Loc) {
    unsigned TabStop = SM.getDiagnostics().getDiagnosticOptions().TabStop;

    unsigned ColNo = SM.getSpellingColumnNumber(Loc);
    if (ColNo == 0 || TabStop == 1)
      return ColNo;

    FileIDAndOffset FIDAndOffset = SM.getDecomposedLoc(Loc);

    bool Invalid;
    StringRef BufData = SM.getBufferData(FIDAndOffset.first, &Invalid);
    if (Invalid)
      return 0;

    const char *EndPos = BufData.data() + FIDAndOffset.second;
    // FileOffset are 0-based and Column numbers are 1-based
    assert(FIDAndOffset.second + 1 >= ColNo &&
           "Column number smaller than file offset?");

    unsigned VisualColumn = 0; // Stored as 0-based column, here.
    // Loop from beginning of line up to Loc's file position, counting columns,
    // expanding tabs.
    for (const char *CurPos = EndPos - (ColNo - 1); CurPos != EndPos;
         ++CurPos) {
      if (*CurPos == '\t')
        // Advance visual column to next tabstop.
        VisualColumn += (TabStop - VisualColumn % TabStop);
      else
        VisualColumn++;
    }
    return VisualColumn + 1;
  }

  void Check() {
    Token Tok = P.getCurToken();
    if (P.getActions().getDiagnostics().isIgnored(
            diag::warn_misleading_indentation, Tok.getLocation()) ||
        ShouldSkip || NumDirectives != P.getPreprocessor().getNumDirectives() ||
        Tok.isOneOf(tok::semi, tok::r_brace) || Tok.isAnnotation() ||
        Tok.getLocation().isMacroID() || PrevLoc.isMacroID() ||
        StmtLoc.isMacroID() ||
        (Kind == MSK_else && P.MisleadingIndentationElseLoc.isInvalid())) {
      P.MisleadingIndentationElseLoc = SourceLocation();
      return;
    }
    if (Kind == MSK_else)
      P.MisleadingIndentationElseLoc = SourceLocation();

    SourceManager &SM = P.getPreprocessor().getSourceManager();
    unsigned PrevColNum = getVisualIndentation(SM, PrevLoc);
    unsigned CurColNum = getVisualIndentation(SM, Tok.getLocation());
    unsigned StmtColNum = getVisualIndentation(SM, StmtLoc);

    if (PrevColNum != 0 && CurColNum != 0 && StmtColNum != 0 &&
        ((PrevColNum > StmtColNum && PrevColNum == CurColNum) ||
         !Tok.isAtStartOfLine()) &&
        SM.getPresumedLineNumber(StmtLoc) !=
            SM.getPresumedLineNumber(Tok.getLocation()) &&
        (Tok.isNot(tok::identifier) ||
         P.getPreprocessor().LookAhead(0).isNot(tok::colon))) {
      P.Diag(Tok.getLocation(), diag::warn_misleading_indentation) << Kind;
      P.Diag(StmtLoc, diag::note_previous_statement);
    }
  }
};

}

/// Whether \p CurContext is part of one of the handlers that are being parsed
/// in the contexts \p Roots.
static bool isInCaseExpansionHandler(ArrayRef<DeclContext *> Roots,
                                     DeclContext *CurContext) {
  for (DeclContext *Root : Roots) {
    // The body of a block and the region of a captured statement (an OpenMP
    // construct) are transformed with the handler, and so is a lambda whose
    // closure type the copies of the handler declare: they hold statements of
    // the handler. Any other context is not (another lambda, a local class).
    for (DeclContext *DC = CurContext; DC;) {
      if (DC == Root)
        return true;
      if (isa<BlockDecl, CapturedDecl>(DC)) {
        DC = DC->getParent();
        continue;
      }
      auto *Method = dyn_cast<CXXMethodDecl>(DC);
      if (!Method || !Method->getParent()->isLambda() ||
          !Method->getParent()->isDependentContext())
        break;
      DC = Method->getParent()->getDeclContext();
    }
  }
  return false;
}

bool Parser::isParsingCaseExpansionHandler() const {
  return isInCaseExpansionHandler(CaseExpansionHandlerContexts,
                                  Actions.CurContext);
}

bool Parser::isParsingCaseStatementHandler() const {
  return isInCaseExpansionHandler(CaseExpansionStatementContexts,
                                  Actions.CurContext);
}

/// Whether the code that is being parsed is the code of a template, to be
/// instantiated before it is run: the context it is in is dependent, or it is
/// in the declaration of a template (the trailing return type, the
/// requires-clause or the default template argument of one, the initializer of
/// a variable template, an alias template, a concept), where the context is not
/// (the body of a do-expression or of a lambda that is written there is a
/// context of its own, whose parents are not templates). A case condition in it
/// is instantiated with the arguments: it is left as it is written, the way it
/// is in a dependent context, as the expansion of a condition that was expanded
/// here would be transformed again (and its handler dropped). An explicit
/// specialization (`template <>`) has no template parameters, and no scope for
/// them: the code in it is not instantiated.
static bool isTemplateCode(Sema &Actions, Scope *S) {
  return Actions.CurContext->isDependentContext() ||
         (S && Actions.getTemplateDepth(S) != 0);
}

bool Parser::willExpandCaseCondition(
    const Sema::ConditionResult &Condition) const {
  if (Condition.isInvalid() || isTemplateCode(Actions, getCurScope()))
    return false;
  Expr *ConditionExpr = Condition.get().second;
  if (!ConditionExpr)
    return false;
  // The conditions PrepareCaseCondition attaches to the handler are not
  // expanded; it expands the ones that find a case condition requiring it.
  auto *Match = dyn_cast_if_present<CaseConditionExpr>(
      MatchTestExpr::findInCondition(ConditionExpr));
  if (Match && !Match->needsCaseInstantiation())
    return false;
  return MatchTestExpr::findCaseConditionRequiringInstantiation(
             ConditionExpr) != nullptr;
}

Parser::CaseConditionPreparation Parser::PrepareCaseCondition(
    Sema::ConditionResult &Condition, SourceLocation Loc, Stmt *&Handler,
    Expr *&Increment, Sema::ConditionKind Kind) {
  Expr *ConditionExpr = Condition.get().second;
  auto *Match = dyn_cast_if_present<CaseConditionExpr>(
      MatchTestExpr::findInCondition(ConditionExpr));
  if (isTemplateCode(Actions, getCurScope()))
    return CaseConditionPreparation::Ready;

  if (Match && !Match->needsCaseInstantiation()) {
    ExprResult Attached =
        Actions.AttachMatchTestCondition(Match, Handler, Increment);
    if (Attached.isInvalid())
      return CaseConditionPreparation::Invalid;
    Condition = Actions.ActOnCondition(getCurScope(), Loc, Attached.get(), Kind,
                                       /*MissingOK=*/false);
    if (Condition.isInvalid())
      return CaseConditionPreparation::Invalid;
    return CaseConditionPreparation::Ready;
  }

  MatchTestExpr *MatchToExpand =
      Match && Match->needsCaseInstantiation()
          ? Match
          : MatchTestExpr::findCaseConditionRequiringInstantiation(
                ConditionExpr);
  if (!MatchToExpand)
    return CaseConditionPreparation::Ready;

  // The statements of the handler that were expanded where they are written
  // (expandDeferredCaseStatement) go back to the form that this expansion, and
  // the enclosing one, transform: a transformation starts from the pattern and
  // the handler as they were written.
  restoreEagerCaseExpansions(Handler);
  restoreEagerCaseExpansions(Increment);
  restoreEagerCaseExpansions(ConditionExpr);
  if (VarDecl *ConditionVar = Condition.get().first)
    restoreEagerCaseExpansions(ConditionVar->getInit());

  // The statement is part of a handler that an enclosing expansion transforms
  // once per candidate (isParsingCaseExpansionHandler). Leave the condition
  // and the handler as a template has them, and the transformation expands the
  // statement for each of those candidates, with the handler of the candidate.
  if (isParsingCaseExpansionHandler()) {
    ++DeferredCaseExpansions;
    PendingDeferredCaseStatement = DeferredCaseStatementParts{
        Condition, Handler, Increment, MatchToExpand->getMatchLoc(), Kind};
    return CaseConditionPreparation::Deferred;
  }

  if (Actions.ExpandMatchCondition(Condition, MatchToExpand->getMatchLoc(),
                                   Handler, Increment, Kind))
    return CaseConditionPreparation::Invalid;
  return CaseConditionPreparation::Expanded;
}

namespace {
/// Calls a function on every statement of a tree before the parts of that
/// statement are visited, the statements that children() does not reach
/// included: the subject, the patterns and the guard of a case condition and of
/// a match, the body of a lambda, the initializer of a variable, the body of a
/// block and the statement of a captured region.
class CaseStatementWalker : public RecursiveASTVisitor<CaseStatementWalker> {
  llvm::function_ref<void(Stmt *)> Visit;

public:
  explicit CaseStatementWalker(llvm::function_ref<void(Stmt *)> Visit)
      : Visit(Visit) {}
  bool dataTraverseStmtPre(Stmt *S) {
    Visit(S);
    return true;
  }
  // The body of a lambda whose closure type is the one that was parsed is code
  // of its own: no expansion transforms it.
  bool TraverseLambdaExpr(LambdaExpr *E) {
    if (E->getLambdaClass()->isDependentContext())
      return RecursiveASTVisitor::TraverseLambdaExpr(E);
    for (unsigned I = 0, N = E->capture_size(); I != N; ++I)
      TraverseLambdaCapture(E, E->capture_begin() + I,
                            E->capture_init_begin()[I]);
    return true;
  }
};
} // namespace

/// The labels written in \p S (those of its lambdas as well) and the statement
/// that each designates.
static void collectLabelStatements(
    Stmt *S, SmallVectorImpl<std::pair<LabelDecl *, LabelStmt *>> &Labels) {
  CaseStatementWalker([&](Stmt *Visited) {
    if (auto *Label = dyn_cast<LabelStmt>(Visited))
      Labels.emplace_back(Label->getDecl(), Label->getDecl()->getStmt());
  }).TraverseStmt(S);
}

void Parser::expandDeferredCaseStatement(Stmt *S) {
  std::optional<DeferredCaseStatementParts> Parts =
      std::move(PendingDeferredCaseStatement);
  PendingDeferredCaseStatement.reset();
  // A statement in an arm of a match, and one that expands as a constexpr
  // condition, are left to the transformation.
  if (!Parts || !S || MatchArmHandlers ||
      Parts->Kind != Sema::ConditionKind::Boolean ||
      Parts->Condition.isInvalid() || Parts->Condition.get().first)
    return;

  Sema::ConditionResult Condition = Parts->Condition;
  Stmt *Handler = Parts->Handler;
  Expr *Increment = Parts->Increment;
  EagerCaseExpansion Source{Condition.get().second, Handler, Increment};

  // The diagnostics of an expansion are those of the expansions that the
  // transformation of the enclosing statement makes, with the types of each
  // candidate.
  bool Failed;
  // The expansion points the labels of the handler it transforms to the labels
  // of the copies, and the handler it was made from stays in the tree (see
  // EagerCaseExpansion): the labels are put back, for a jump to them to be
  // analyzed in the form that was written.
  SmallVector<std::pair<LabelDecl *, LabelStmt *>, 4> Labels;
  collectLabelStatements(Source.Body, Labels);
  {
    DiagnosticsEngine &Diags = PP.getDiagnostics();
    bool PreviouslySuppressed = Diags.getSuppressAllDiagnostics();
    llvm::SaveAndRestore TellErrorsOfInstantiations(
        Actions.TellsSuppressedErrorsOfInstantiations,
        Actions.TellsSuppressedErrorsOfInstantiations || !PreviouslySuppressed);
    Diags.setSuppressAllDiagnostics(true);
    llvm::scope_exit RestoreDiagnostics(
        [&] { Diags.setSuppressAllDiagnostics(PreviouslySuppressed); });
    Sema::TentativeAnalysisScope Trap(Actions);
    Failed = Actions.ExpandMatchCondition(Condition, Parts->Loc, Handler,
                                          Increment, Parts->Kind);
  }
  for (auto [Label, Statement] : Labels)
    Label->setStmt(Statement);
  if (Failed || Condition.isInvalid() || Condition.get().first ||
      !Condition.get().second)
    return;
  // The expansion owns the handler: the statement keeps an empty compound
  // statement where it was written.
  if (!Handler)
    Handler = new (Actions.Context)
        CompoundStmt(Source.Body->getBeginLoc(), Source.Body->getEndLoc());

  if (auto *If = dyn_cast<IfStmt>(S)) {
    if (If->getCond() != Source.Condition || If->getThen() != Source.Body)
      return;
    If->setCond(Condition.get().second);
    If->setThen(Handler);
  } else if (auto *While = dyn_cast<WhileStmt>(S)) {
    if (While->getCond() != Source.Condition || While->getBody() != Source.Body)
      return;
    While->setCond(Condition.get().second);
    While->setBody(Handler);
  } else if (auto *For = dyn_cast<ForStmt>(S)) {
    if (For->getCond() != Source.Condition || For->getBody() != Source.Body ||
        For->getInc() != Source.Increment)
      return;
    For->setCond(Condition.get().second);
    For->setBody(Handler);
    For->setInc(Increment ? Actions.MakeFullDiscardedValueExpr(Increment).get()
                          : nullptr);
  } else {
    return;
  }
  Source.ExpandedCondition = Condition.get().second;
  Source.ExpandedBody = Handler;
  Source.ExpandedIncrement = isa<ForStmt>(S) ? cast<ForStmt>(S)->getInc()
                                             : nullptr;
  EagerCaseExpansions[S] = Source;
}

static void setCaseStatementParts(Stmt *S, Expr *Condition, Stmt *Body,
                                  Expr *Increment) {
  if (auto *If = dyn_cast<IfStmt>(S)) {
    If->setCond(Condition);
    If->setThen(Body);
  } else if (auto *While = dyn_cast<WhileStmt>(S)) {
    While->setCond(Condition);
    While->setBody(Body);
  } else if (auto *For = dyn_cast<ForStmt>(S)) {
    For->setCond(Condition);
    For->setBody(Body);
    For->setInc(Increment);
  }
}

void Parser::recordInPlaceCaseExpansion(Stmt *S,
                                        const EagerCaseExpansion &Source) {
  if (!S || !CaseHeaderDepth)
    return;
  EagerCaseExpansion Record = Source;
  Record.InPlace = true;
  EagerCaseExpansions[S] = Record;
}

void Parser::setEagerCaseExpansions(Stmt *S, bool Expanded) {
  if (!S || EagerCaseExpansions.empty())
    return;
  // Every statement of the tree is visited, and every part of a recorded
  // statement: the init-statement, the condition variable and the else branch
  // are not replaced by the expansion, and hold statements of their own (see
  // EagerCaseExpansion). The form of a statement is set before its parts are
  // visited.
  CaseStatementWalker([&](Stmt *Visited) {
    auto Found = EagerCaseExpansions.find(Visited);
    if (Found == EagerCaseExpansions.end())
      return;
    const EagerCaseExpansion &Parts = Found->second;
    // A statement that was expanded where it is written is analyzed as it is.
    if (Parts.InPlace)
      return;
    if (Expanded)
      setCaseStatementParts(Visited, Parts.ExpandedCondition,
                            Parts.ExpandedBody, Parts.ExpandedIncrement);
    else
      setCaseStatementParts(Visited, Parts.Condition, Parts.Body,
                            Parts.Increment);
  }).TraverseStmt(S);
}

void Parser::restoreEagerCaseExpansions(Stmt *S) {
  if (!S || (EagerCaseExpansions.empty() && ExpandedMatchSubjects.empty()))
    return;
  CaseStatementWalker([&](Stmt *Visited) {
    if (auto Subject = ExpandedMatchSubjects.find(Visited);
        Subject != ExpandedMatchSubjects.end()) {
      Expr *Written = Subject->second;
      ExpandedMatchSubjects.erase(Subject);
      if (VarDecl *HoldingVar = cast<MatchSelectExpr>(Visited)->getHoldingVar())
        HoldingVar->setInit(Written);
    }
    auto Found = EagerCaseExpansions.find(Visited);
    if (Found == EagerCaseExpansions.end())
      return;
    EagerCaseExpansion Source = Found->second;
    EagerCaseExpansions.erase(Found);
    setCaseStatementParts(Visited, Source.Condition, Source.Body,
                          Source.Increment);
    if (Source.RestoreElse)
      if (auto *If = dyn_cast<IfStmt>(Visited))
        If->setElse(Source.Else);
  }).TraverseStmt(S);
}

StmtResult Parser::ParseIfStatement(SourceLocation *TrailingElseLoc) {
  assert(Tok.is(tok::kw_if) && "Not an if stmt!");
  // The handler of a case condition in the condition of this statement is
  // copied for each candidate: what the copies diagnose, the parse has
  // diagnosed.
  Sema::CaseCodeDiagnosticsScope CopiedCode(
      Actions, Sema::CaseCodeDiagnosticsScope::Record);
  SourceLocation IfLoc = ConsumeToken();  // eat the 'if'.

  bool IsConstexpr = false;
  bool IsConsteval = false;
  SourceLocation NotLocation;
  SourceLocation ConstevalLoc;

  if (Tok.is(tok::kw_constexpr)) {
    // C23 supports constexpr keyword, but only for object definitions.
    if (getLangOpts().CPlusPlus) {
      Diag(Tok, getLangOpts().CPlusPlus17 ? diag::warn_cxx14_compat_constexpr_if
                                          : diag::ext_constexpr_if);
      IsConstexpr = true;
      ConsumeToken();
    }
  } else {
    if (Tok.is(tok::exclaim)) {
      NotLocation = ConsumeToken();
    }

    if (Tok.is(tok::kw_consteval)) {
      Diag(Tok, getLangOpts().CPlusPlus23 ? diag::warn_cxx20_compat_consteval_if
                                          : diag::ext_consteval_if);
      IsConsteval = true;
      ConstevalLoc = ConsumeToken();
    } else if (Tok.is(tok::code_completion)) {
      cutOffParsing();
      Actions.CodeCompletion().CodeCompleteKeywordAfterIf(
          NotLocation.isValid());
      return StmtError();
    }
  }
  if (!IsConsteval && (NotLocation.isValid() || Tok.isNot(tok::l_paren))) {
    Diag(Tok, diag::err_expected_lparen_after) << "if";
    SkipUntil(tok::semi);
    return StmtError();
  }

  bool C99orCXX = getLangOpts().C99 || getLangOpts().CPlusPlus;

  // C99 6.8.4p3 - In C99, the if statement is a block.  This is not
  // the case for C90.
  //
  // C++ 6.4p3:
  // A name introduced by a declaration in a condition is in scope from its
  // point of declaration until the end of the substatements controlled by the
  // condition.
  // C++ 3.3.2p4:
  // Names declared in the for-init-statement, and in the condition of if,
  // while, for, and switch statements are local to the if, while, for, or
  // switch statement (including the controlled statement).
  //
  ParseScope IfScope(this, Scope::DeclScope | Scope::ControlScope, C99orCXX);

  // Parse the condition.
  StmtResult InitStmt;
  Sema::ConditionResult Cond;
  SourceLocation LParen;
  SourceLocation RParen;
  InjectedDeclSet InjectedDecls;
  std::optional<bool> ConstexprCondition;
  if (!IsConsteval) {

    // The statements in the condition are transformed by the expansion of the
    // condition (see EagerCaseExpansion).
    CaseHeaderRAII Header(*this);
    if (ParseParenExprOrCondition(&InitStmt, Cond, IfLoc,
                                  IsConstexpr ? Sema::ConditionKind::ConstexprIf
                                              : Sema::ConditionKind::Boolean,
                                  LParen, RParen, &InjectedDecls))
      return StmtError();

    if (IsConstexpr)
      ConstexprCondition = Cond.getKnownValue();
  }

  bool IsBracedThen = Tok.is(tok::l_brace);

  // C99 6.8.4p3 - In C99, the body of the if statement is a scope, even if
  // there is no compound stmt.  C90 does not have this clause.  We only do this
  // if the body isn't a compound statement to avoid push/pop in common cases.
  //
  // C++ 6.4p1:
  // The substatement in a selection-statement (each substatement, in the else
  // form of the if statement) implicitly defines a local scope.
  //
  // For C++ we create a scope for the condition and a new scope for
  // substatements because:
  // -When the 'then' scope exits, we want the condition declaration to still be
  //    active for the 'else' scope too.
  // -Sema will detect name clashes by considering declarations of a
  //    'ControlScope' as part of its direct subscope.
  // -If we wanted the condition and substatement to be in the same scope, we
  //    would have to notify ParseStatement not to create a new scope. It's
  //    simpler to let it create a new scope.
  //
  ParseScope InnerScope(this, Scope::DeclScope, C99orCXX, IsBracedThen);

  MisleadingIndentationChecker MIChecker(*this, MSK_if, IfLoc);

  // Read the 'then' stmt.
  SourceLocation ThenStmtLoc = Tok.getLocation();

  SourceLocation InnerStatementTrailingElseLoc;
  StmtResult ThenStmt;
  {
    bool ShouldEnter = ConstexprCondition && !*ConstexprCondition;
    Sema::ExpressionEvaluationContext Context =
        Sema::ExpressionEvaluationContext::DiscardedStatement;
    if (NotLocation.isInvalid() && IsConsteval) {
      Context = Sema::ExpressionEvaluationContext::ImmediateFunctionContext;
      ShouldEnter = true;
    }

    EnterExpressionEvaluationContext PotentiallyDiscarded(
        Actions, Context, nullptr,
        Sema::ExpressionEvaluationContextRecord::EK_Other, ShouldEnter);
    // An expanded case condition transforms this statement for each candidate.
    CaseExpansionHandlerRAII ExpandedHandler(
        *this, !IsConsteval && willExpandCaseCondition(Cond));
    if (IsBracedThen && !InjectedDecls.empty()) {
      ParseScope CompoundScope(this,
                               Scope::DeclScope | Scope::CompoundStmtScope);
      for (Decl *D : InjectedDecls)
        if (auto *ND = dyn_cast<NamedDecl>(D); ND && ND->getDeclName())
          Actions.PushOnScopeChains(ND, getCurScope(),
                                    /*AddToContext=*/false);
      StackHandler.runWithSufficientStackSpace(Tok.getLocation(), [&, this]() {
        ThenStmt = ParseCompoundStatementBody();
      });
    } else {
      for (Decl *D : InjectedDecls)
        if (auto *ND = dyn_cast<NamedDecl>(D); ND && ND->getDeclName())
          Actions.PushOnScopeChains(ND, getCurScope(),
                                    /*AddToContext=*/false);
      ThenStmt = ParseStatement(&InnerStatementTrailingElseLoc);
    }
  }

  if (Tok.isNot(tok::kw_else))
    MIChecker.Check();

  // Pop the 'if' scope if needed.
  InnerScope.Exit();

  // If it has an else, parse it.
  SourceLocation ElseLoc;
  SourceLocation ElseStmtLoc;
  StmtResult ElseStmt;

  if (Tok.is(tok::kw_else)) {
    if (TrailingElseLoc)
      *TrailingElseLoc = Tok.getLocation();

    ElseLoc = ConsumeToken();
    ElseStmtLoc = Tok.getLocation();

    // C99 6.8.4p3 - In C99, the body of the if statement is a scope, even if
    // there is no compound stmt.  C90 does not have this clause.  We only do
    // this if the body isn't a compound statement to avoid push/pop in common
    // cases.
    //
    // C++ 6.4p1:
    // The substatement in a selection-statement (each substatement, in the else
    // form of the if statement) implicitly defines a local scope.
    //
    ParseScope InnerScope(this, Scope::DeclScope, C99orCXX,
                          Tok.is(tok::l_brace));

    MisleadingIndentationChecker MIChecker(*this, MSK_else, ElseLoc);
    bool ShouldEnter = ConstexprCondition && *ConstexprCondition;
    Sema::ExpressionEvaluationContext Context =
        Sema::ExpressionEvaluationContext::DiscardedStatement;
    if (NotLocation.isValid() && IsConsteval) {
      Context = Sema::ExpressionEvaluationContext::ImmediateFunctionContext;
      ShouldEnter = true;
    }

    EnterExpressionEvaluationContext PotentiallyDiscarded(
        Actions, Context, nullptr,
        Sema::ExpressionEvaluationContextRecord::EK_Other, ShouldEnter);
    ElseStmt = ParseStatement();

    if (ElseStmt.isUsable())
      MIChecker.Check();

    // Pop the 'else' scope if needed.
    InnerScope.Exit();
  } else if (Tok.is(tok::code_completion)) {
    cutOffParsing();
    Actions.CodeCompletion().CodeCompleteAfterIf(getCurScope(), IsBracedThen);
    return StmtError();
  } else if (InnerStatementTrailingElseLoc.isValid()) {
    Diag(InnerStatementTrailingElseLoc, diag::warn_dangling_else);
  }

  IfScope.Exit();

  // If the then or else stmt is invalid and the other is valid (and present),
  // turn the invalid one into a null stmt to avoid dropping the other
  // part.  If both are invalid, return error.
  if ((ThenStmt.isInvalid() && ElseStmt.isInvalid()) ||
      (ThenStmt.isInvalid() && ElseStmt.get() == nullptr) ||
      (ThenStmt.get() == nullptr && ElseStmt.isInvalid())) {
    // Both invalid, or one is invalid and other is non-present: return error.
    return StmtError();
  }

  if (IsConsteval) {
    auto IsCompoundStatement = [](const Stmt *S) {
      if (const auto *Outer = dyn_cast_if_present<AttributedStmt>(S))
        S = Outer->getSubStmt();
      return isa_and_nonnull<clang::CompoundStmt>(S);
    };

    if (!IsCompoundStatement(ThenStmt.get())) {
      Diag(ConstevalLoc, diag::err_expected_after) << "consteval"
                                                   << "{";
      return StmtError();
    }
    if (!ElseStmt.isUnset() && !IsCompoundStatement(ElseStmt.get())) {
      Diag(ElseLoc, diag::err_expected_after) << "else"
                                              << "{";
      return StmtError();
    }
  }

  // Now if either are invalid, replace with a ';'.
  if (ThenStmt.isInvalid())
    ThenStmt = Actions.ActOnNullStmt(ThenStmtLoc);
  if (ElseStmt.isInvalid())
    ElseStmt = Actions.ActOnNullStmt(ElseStmtLoc);

  IfStatementKind Kind = IfStatementKind::Ordinary;
  if (IsConstexpr)
    Kind = IfStatementKind::Constexpr;
  else if (IsConsteval)
    Kind = NotLocation.isValid() ? IfStatementKind::ConstevalNegated
                                 : IfStatementKind::ConstevalNonNegated;

  bool AttachPatternCondition =
      Kind == IfStatementKind::Ordinary || Kind == IfStatementKind::Constexpr;
  Stmt *Then = ThenStmt.get();
  Expr *Increment = nullptr;
  EagerCaseExpansion Source{Cond.isInvalid() ? nullptr : Cond.get().second,
                            Then, nullptr};
  CaseConditionPreparation Preparation = CaseConditionPreparation::Ready;
  if (AttachPatternCondition)
    Preparation = PrepareCaseCondition(Cond, IfLoc, Then, Increment,
                                       Kind == IfStatementKind::Constexpr
                                           ? Sema::ConditionKind::ConstexprIf
                                           : Sema::ConditionKind::Boolean);
  if (Preparation == CaseConditionPreparation::Invalid)
    return StmtError();
  assert(!Increment && "if condition acquired an increment");

  bool SelectedConstexprHandler =
      Kind == IfStatementKind::Constexpr &&
      Preparation == CaseConditionPreparation::Expanded && Then;
  if (!Then) {
    // The handler of an expanded case condition is in the candidates and the
    // statement holds an empty compound statement in its place: the check of
    // the body that ActOnIfStmt makes would see the placeholder and not the
    // `;` that was written.
    if (!IsConsteval && !ElseStmt.get())
      Actions.DiagnoseEmptyStmtBody(RParen, ThenStmt.get(),
                                    diag::warn_empty_if_body);
    Then = new (Actions.Context) CompoundStmt(ThenStmt.get()->getBeginLoc(),
                                              ThenStmt.get()->getEndLoc());
  }
  Source.Else = ElseStmt.get();
  if (SelectedConstexprHandler && ElseStmt.get()) {
    Source.RestoreElse = true;
    ElseStmt = new (Actions.Context) CompoundStmt(ElseStmt.get()->getBeginLoc(),
                                                  ElseStmt.get()->getEndLoc());
  }

  StmtResult IfResult =
      Actions.ActOnIfStmt(IfLoc, Kind, LParen, InitStmt.get(), Cond, RParen,
                          Then, ElseLoc, ElseStmt.get());
  if (Preparation == CaseConditionPreparation::Deferred)
    expandDeferredCaseStatement(IfResult.get());
  else if (Preparation == CaseConditionPreparation::Expanded &&
           IfResult.isUsable() && Source.Condition)
    recordInPlaceCaseExpansion(IfResult.get(), Source);
  return IfResult;
}

StmtResult Parser::ParseSwitchStatement(SourceLocation *TrailingElseLoc,
                                        LabelDecl *PrecedingLabel) {
  assert(Tok.is(tok::kw_switch) && "Not a switch stmt!");
  SourceLocation SwitchLoc = ConsumeToken();  // eat the 'switch'.

  if (Tok.isNot(tok::l_paren)) {
    Diag(Tok, diag::err_expected_lparen_after) << "switch";
    SkipUntil(tok::semi);
    return StmtError();
  }

  bool C99orCXX = getLangOpts().C99 || getLangOpts().CPlusPlus;

  // C99 6.8.4p3 - In C99, the switch statement is a block.  This is
  // not the case for C90.  Start the switch scope.
  //
  // C++ 6.4p3:
  // A name introduced by a declaration in a condition is in scope from its
  // point of declaration until the end of the substatements controlled by the
  // condition.
  // C++ 3.3.2p4:
  // Names declared in the for-init-statement, and in the condition of if,
  // while, for, and switch statements are local to the if, while, for, or
  // switch statement (including the controlled statement).
  //
  Scope::FlagsType ScopeFlags = Scope::SwitchScope;
  if (C99orCXX)
    ScopeFlags |= Scope::DeclScope | Scope::ControlScope;
  ParseScope SwitchScope(this, ScopeFlags);

  // Parse the condition.
  StmtResult InitStmt;
  Sema::ConditionResult Cond;
  SourceLocation LParen;
  SourceLocation RParen;
  if (ParseParenExprOrCondition(&InitStmt, Cond, SwitchLoc,
                                Sema::ConditionKind::Switch, LParen, RParen))
    return StmtError();

  StmtResult Switch = Actions.ActOnStartOfSwitchStmt(
      SwitchLoc, LParen, InitStmt.get(), Cond, RParen);

  if (Switch.isInvalid()) {
    // Skip the switch body.
    // FIXME: This is not optimal recovery, but parsing the body is more
    // dangerous due to the presence of case and default statements, which
    // will have no place to connect back with the switch.
    if (Tok.is(tok::l_brace)) {
      ConsumeBrace();
      SkipUntil(tok::r_brace);
    } else
      SkipUntil(tok::semi);
    return Switch;
  }

  // C99 6.8.4p3 - In C99, the body of the switch statement is a scope, even if
  // there is no compound stmt.  C90 does not have this clause.  We only do this
  // if the body isn't a compound statement to avoid push/pop in common cases.
  //
  // C++ 6.4p1:
  // The substatement in a selection-statement (each substatement, in the else
  // form of the if statement) implicitly defines a local scope.
  //
  // See comments in ParseIfStatement for why we create a scope for the
  // condition and a new scope for substatement in C++.
  //
  getCurScope()->AddFlags(Scope::BreakScope);
  getCurScope()->setPrecedingLabels(labelsOfNextStatement(PrecedingLabel));
  ParseScope InnerScope(this, Scope::DeclScope, C99orCXX, Tok.is(tok::l_brace));

  // We have incremented the mangling number for the SwitchScope and the
  // InnerScope, which is one too many.
  if (C99orCXX)
    getCurScope()->decrementMSManglingNumber();

  // Read the body statement.
  StmtResult Body(ParseStatement(TrailingElseLoc));

  // Pop the scopes.
  InnerScope.Exit();
  SwitchScope.Exit();

  StmtResult Result =
      Actions.ActOnFinishSwitchStmt(SwitchLoc, Switch.get(), Body.get());
  return Result;
}

StmtResult Parser::ParseWhileStatement(SourceLocation *TrailingElseLoc,
                                       LabelDecl *PrecedingLabel) {
  assert(Tok.is(tok::kw_while) && "Not a while stmt!");
  // The handler of a case condition in the condition of this statement is
  // copied for each candidate: what the copies diagnose, the parse has
  // diagnosed.
  Sema::CaseCodeDiagnosticsScope CopiedCode(
      Actions, Sema::CaseCodeDiagnosticsScope::Record);
  SourceLocation WhileLoc = Tok.getLocation();
  ConsumeToken();  // eat the 'while'.

  if (Tok.isNot(tok::l_paren)) {
    Diag(Tok, diag::err_expected_lparen_after) << "while";
    SkipUntil(tok::semi);
    return StmtError();
  }

  bool C99orCXX = getLangOpts().C99 || getLangOpts().CPlusPlus;

  // C99 6.8.5p5 - In C99, the while statement is a block.  This is not
  // the case for C90.  Start the loop scope.
  //
  // C++ 6.4p3:
  // A name introduced by a declaration in a condition is in scope from its
  // point of declaration until the end of the substatements controlled by the
  // condition.
  // C++ 3.3.2p4:
  // Names declared in the for-init-statement, and in the condition of if,
  // while, for, and switch statements are local to the if, while, for, or
  // switch statement (including the controlled statement).
  //
  Scope::FlagsType ScopeFlags;
  if (C99orCXX)
    ScopeFlags = Scope::BreakScope | Scope::ContinueScope |
                 Scope::DeclScope  | Scope::ControlScope;
  else
    ScopeFlags = Scope::BreakScope | Scope::ContinueScope;
  ParseScope WhileScope(this, ScopeFlags);

  // Parse the condition. The statements in it are transformed by the expansion
  // of the condition (see EagerCaseExpansion).
  Sema::ConditionResult Cond;
  SourceLocation LParen;
  SourceLocation RParen;
  {
    CaseHeaderRAII Header(*this);
    if (ParseParenExprOrCondition(nullptr, Cond, WhileLoc,
                                  Sema::ConditionKind::Boolean, LParen,
                                  RParen))
      return StmtError();
  }

  // OpenACC Restricts a while-loop inside of certain construct/clause
  // combinations, so diagnose that here in OpenACC mode.
  SemaOpenACC::LoopInConstructRAII LCR{getActions().OpenACC()};
  getActions().OpenACC().ActOnWhileStmt(WhileLoc);
  getCurScope()->setPrecedingLabels(labelsOfNextStatement(PrecedingLabel));

  // C99 6.8.5p5 - In C99, the body of the while statement is a scope, even if
  // there is no compound stmt.  C90 does not have this clause.  We only do this
  // if the body isn't a compound statement to avoid push/pop in common cases.
  //
  // C++ 6.5p2:
  // The substatement in an iteration-statement implicitly defines a local scope
  // which is entered and exited each time through the loop.
  //
  // See comments in ParseIfStatement for why we create a scope for the
  // condition and a new scope for substatement in C++.
  //
  ParseScope InnerScope(this, Scope::DeclScope, C99orCXX, Tok.is(tok::l_brace));

  MisleadingIndentationChecker MIChecker(*this, MSK_while, WhileLoc);

  // Read the body statement. An expanded case condition transforms it for each
  // candidate.
  StmtResult Body;
  {
    CaseExpansionHandlerRAII ExpandedHandler(*this,
                                             willExpandCaseCondition(Cond));
    Body = ParseStatement(TrailingElseLoc);
  }

  if (Body.isUsable())
    MIChecker.Check();
  // Pop the body scope if needed.
  InnerScope.Exit();
  WhileScope.Exit();

  if (Cond.isInvalid() || Body.isInvalid())
    return StmtError();

  Stmt *TransformedBody = Body.get();
  Expr *Increment = nullptr;
  EagerCaseExpansion Source{Cond.get().second, TransformedBody, nullptr};
  CaseConditionPreparation WhilePreparation =
      PrepareCaseCondition(Cond, WhileLoc, TransformedBody, Increment);
  if (WhilePreparation == CaseConditionPreparation::Invalid)
    return StmtError();
  assert(!Increment && "while condition acquired an increment");
  if (!TransformedBody)
    TransformedBody = new (Actions.Context)
        CompoundStmt(Body.get()->getBeginLoc(), Body.get()->getEndLoc());

  StmtResult WhileResult = Actions.ActOnWhileStmt(WhileLoc, LParen, Cond,
                                                  RParen, TransformedBody);
  if (WhilePreparation == CaseConditionPreparation::Deferred)
    expandDeferredCaseStatement(WhileResult.get());
  else if (WhilePreparation == CaseConditionPreparation::Expanded &&
           WhileResult.isUsable() && Source.Condition)
    recordInPlaceCaseExpansion(WhileResult.get(), Source);
  return WhileResult;
}

StmtResult Parser::ParseDoStatement(LabelDecl *PrecedingLabel) {
  assert(Tok.is(tok::kw_do) && "Not a do stmt!");
  SourceLocation DoLoc = ConsumeToken();  // eat the 'do'.

  // C99 6.8.5p5 - In C99, the do statement is a block.  This is not
  // the case for C90.  Start the loop scope.
  Scope::FlagsType ScopeFlags;
  if (getLangOpts().C99)
    ScopeFlags = Scope::BreakScope | Scope::ContinueScope | Scope::DeclScope;
  else
    ScopeFlags = Scope::BreakScope | Scope::ContinueScope;

  ParseScope DoScope(this, ScopeFlags);

  // OpenACC Restricts a do-while-loop inside of certain construct/clause
  // combinations, so diagnose that here in OpenACC mode.
  SemaOpenACC::LoopInConstructRAII LCR{getActions().OpenACC()};
  getActions().OpenACC().ActOnDoStmt(DoLoc);
  getCurScope()->setPrecedingLabels(labelsOfNextStatement(PrecedingLabel));

  // C99 6.8.5p5 - In C99, the body of the do statement is a scope, even if
  // there is no compound stmt.  C90 does not have this clause. We only do this
  // if the body isn't a compound statement to avoid push/pop in common cases.
  //
  // C++ 6.5p2:
  // The substatement in an iteration-statement implicitly defines a local scope
  // which is entered and exited each time through the loop.
  //
  bool C99orCXX = getLangOpts().C99 || getLangOpts().CPlusPlus;
  ParseScope InnerScope(this, Scope::DeclScope, C99orCXX, Tok.is(tok::l_brace));

  // Read the body statement.
  StmtResult Body(ParseStatement());

  // Pop the body scope if needed.
  InnerScope.Exit();

  // Reset this to disallow break/continue out of the condition.
  getCurScope()->setPrecedingLabel(nullptr);

  if (Tok.isNot(tok::kw_while)) {
    if (!Body.isInvalid()) {
      Diag(Tok, diag::err_expected_while);
      Diag(DoLoc, diag::note_matching) << "'do'";
      SkipUntil(tok::semi, StopBeforeMatch);
    }
    return StmtError();
  }
  SourceLocation WhileLoc = ConsumeToken();

  if (Tok.isNot(tok::l_paren)) {
    Diag(Tok, diag::err_expected_lparen_after) << "do/while";
    SkipUntil(tok::semi, StopBeforeMatch);
    return StmtError();
  }

  // Parse the parenthesized expression.
  BalancedDelimiterTracker T(*this, tok::l_paren);
  T.consumeOpen();

  // A do-while expression is not a condition, so can't have attributes.
  DiagnoseAndSkipCXX11Attributes();

  SourceLocation Start = Tok.getLocation();
  ExprResult Cond = ParseExpression();
  if (!Cond.isUsable()) {
    if (!Tok.isOneOf(tok::r_paren, tok::r_square, tok::r_brace))
      SkipUntil(tok::semi);
    Cond = Actions.CreateRecoveryExpr(
        Start, Start == Tok.getLocation() ? Start : PrevTokLocation, {},
        Actions.getASTContext().BoolTy);
  }
  T.consumeClose();
  DoScope.Exit();

  if (Cond.isInvalid() || Body.isInvalid())
    return StmtError();

  return Actions.ActOnDoStmt(DoLoc, Body.get(), WhileLoc, T.getOpenLocation(),
                             Cond.get(), T.getCloseLocation());
}

bool Parser::isForRangeIdentifier() {
  assert(Tok.is(tok::identifier));

  const Token &Next = NextToken();
  if (Next.is(tok::colon))
    return true;

  if (Next.isOneOf(tok::l_square, tok::kw_alignas)) {
    TentativeParsingAction PA(*this);
    ConsumeToken();
    SkipCXX11Attributes();
    bool Result = Tok.is(tok::colon);
    PA.Revert();
    return Result;
  }

  return false;
}

StmtResult Parser::ParseForStatement(SourceLocation *TrailingElseLoc,
                                     LabelDecl *PrecedingLabel) {
  // The handler of a case condition in the condition of this statement is
  // copied for each candidate: what the copies diagnose, the parse has
  // diagnosed.
  Sema::CaseCodeDiagnosticsScope CopiedCode(
      Actions, Sema::CaseCodeDiagnosticsScope::Record);
  SourceLocation TemplateKWLoc;
  NonTypeTemplateParmDecl *ExpansionStmtTemplateParm = nullptr;
  if (Tok.is(tok::kw_template)) {
    TemplateKWLoc = ConsumeToken();
    if (!getLangOpts().ExpansionStatements) {
      Diag(Tok, diag::err_expansion_statements_disabled);
      SkipUntil(tok::semi);
      return StmtError();
    }
    ExpansionStmtDecl *ESD = cast<ExpansionStmtDecl>(Actions.CurContext);
    ExpansionStmtTemplateParm = ESD->getTemplateParm();
  }

  assert(Tok.is(tok::kw_for) && "Not a for stmt!");
  SourceLocation ForLoc = ConsumeToken();  // eat the 'for'.

  SourceLocation CoawaitLoc;
  if (Tok.is(tok::kw_co_await))
    CoawaitLoc = ConsumeToken();

  if (Tok.isNot(tok::l_paren)) {
    Diag(Tok, diag::err_expected_lparen_after) << "for";
    SkipUntil(tok::semi);
    return StmtError();
  }

  bool C99orCXXorObjC = getLangOpts().C99 || getLangOpts().CPlusPlus ||
    getLangOpts().ObjC;

  // C99 6.8.5p5 - In C99, the for statement is a block.  This is not
  // the case for C90.  Start the loop scope.
  //
  // C++ 6.4p3:
  // A name introduced by a declaration in a condition is in scope from its
  // point of declaration until the end of the substatements controlled by the
  // condition.
  // C++ 3.3.2p4:
  // Names declared in the for-init-statement, and in the condition of if,
  // while, for, and switch statements are local to the if, while, for, or
  // switch statement (including the controlled statement).
  // C++ 6.5.3p1:
  // Names declared in the for-init-statement are in the same declarative-region
  // as those declared in the condition.
  //
  Scope::FlagsType ScopeFlags = 0;
  if (C99orCXXorObjC)
    ScopeFlags = Scope::DeclScope | Scope::ControlScope;
  if (TemplateKWLoc.isValid())
    ScopeFlags |= Scope::TemplateParamScope | Scope::ExpansionStmtScope;

  ParseScope ForScope(this, ScopeFlags);

  BalancedDelimiterTracker T(*this, tok::l_paren);
  T.consumeOpen();

  ExprResult Value;

  bool ForEach = false;
  StmtResult FirstPart;
  Sema::ConditionResult SecondPart;
  ExprResult Collection;
  ForRangeInfo ForRangeInfo;
  // A pattern range-for registers its variables as having their initializer
  // parsed, and only the check of the pattern, which needs a usable range-for
  // statement, unregisters them. Keep them registered while the body is parsed,
  // so that a use of an undeduced variable is diagnosed, and forget them on
  // every exit that never checked the pattern.
  llvm::scope_exit DiscardRangePatternDeclarations([&] {
    if (ForRangeInfo.Pattern)
      Actions.DiscardUninitializedMatchPatternDeclarations(
          ForRangeInfo.Pattern);
  });
  FullExprArg ThirdPart(Actions);
  Sema::ConditionResult PatternRangeCondition;

  ForRangeInfo.ExpansionStmt = TemplateKWLoc.isValid();
  const unsigned ErrorsAtForStart = Diags.getNumErrors();

  if (Tok.is(tok::code_completion)) {
    cutOffParsing();
    Actions.CodeCompletion().CodeCompleteOrdinaryName(
        getCurScope(),
        C99orCXXorObjC ? SemaCodeCompletion::PCC_ForInit
                       : SemaCodeCompletion::PCC_Expression,
        SemaCodeCompletion::CaseConditionStart::Range);
    return StmtError();
  }

  ParsedAttributes attrs(AttrFactory);
  MaybeParseCXX11Attributes(attrs);

  SourceLocation EmptyInitStmtSemiLoc;

  // The init-statement of an expansion statement is not part of what is
  // repeated: P1306 has the statement be '{ init-statement; S }'. What it
  // declares belongs to the function (or to the expansion statement) that the
  // statement is in, and what it names is used there.
  OutsideExpansionStmtRAII InitStatement(Actions, TemplateParameterDepth);
  if (ForRangeInfo.ExpansionStmt && Tok.isNot(tok::kw_case)) {
    bool HasInitStatement;
    {
      RevertingTentativeParsingAction Lookahead(*this);
      HasInitStatement =
          SkipUntil(tok::semi, StopBeforeMatch | StopAtCodeCompletion);
    }
    if (HasInitStatement)
      InitStatement.enter(Actions.CurContext->getParent());
  }

  // Parse the first part of the for specifier.
  if (Tok.is(tok::semi)) {  // for (;
    ProhibitAttributes(attrs);
    // no first part, eat the ';'.
    SourceLocation SemiLoc = Tok.getLocation();
    if (!Tok.hasLeadingEmptyMacro() && !SemiLoc.isMacroID())
      EmptyInitStmtSemiLoc = SemiLoc;
    ConsumeToken();
  } else if (getLangOpts().CPlusPlus && Tok.is(tok::identifier) &&
             isForRangeIdentifier()) {
    ProhibitAttributes(attrs);
    IdentifierInfo *Name = Tok.getIdentifierInfo();
    SourceLocation Loc = ConsumeToken();
    MaybeParseCXX11Attributes(attrs);

    ForRangeInfo.ColonLoc = ConsumeToken();
    if (Tok.is(tok::l_brace))
      ForRangeInfo.RangeExpr = ParseBraceInitializer();
    else
      ForRangeInfo.RangeExpr = ParseExpression();

    Diag(Loc, diag::err_for_range_identifier)
      << ((getLangOpts().CPlusPlus11 && !getLangOpts().CPlusPlus17)
              ? FixItHint::CreateInsertion(Loc, "auto &&")
              : FixItHint());

    ForRangeInfo.LoopVar =
        Actions.ActOnCXXForRangeIdentifier(getCurScope(), Loc, Name, attrs);
  } else if (getLangOpts().PatternMatching && Tok.is(tok::kw_case)) {
    ProhibitAttributes(attrs);
    {
      CaseHeaderRAII Header(*this);
      SecondPart = ParseCXXCondition(&FirstPart, ForLoc,
                                     Sema::ConditionKind::Boolean,
                                     /*MissingOK=*/true,
                                     /*InjectedDecls=*/nullptr, &ForRangeInfo);
    }
    if (ForRangeInfo.Pattern) {
      ForRangeInfo.LoopVar = Actions.BuildMatchForRangeLoopVar(
          getCurScope(), ForRangeInfo.PatternCaseLoc);
    }

  } else if (isForInitDeclaration()) {  // for (int X = 4;
    ParenBraceBracketBalancer BalancerRAIIObj(*this);

    // Parse declaration, which eats the ';'.
    if (!C99orCXXorObjC) {   // Use of C99-style for loops in C90 mode?
      Diag(Tok, diag::ext_c99_variable_decl_in_for_loop);
      Diag(Tok, diag::warn_gcc_variable_decl_in_for_loop);
    }
    DeclGroupPtrTy DG;
    SourceLocation DeclStart = Tok.getLocation(), DeclEnd;
    if (!getLangOpts().CPlusPlus &&
        Tok.isOneOf(tok::kw_static_assert, tok::kw__Static_assert)) {
      ProhibitAttributes(attrs);
      Decl *D = ParseStaticAssertDeclaration(DeclEnd);
      DG = Actions.ConvertDeclToDeclGroup(D);
      FirstPart = Actions.ActOnDeclStmt(DG, DeclStart, Tok.getLocation());
    } else if (Tok.is(tok::kw_using)) {
      DG = ParseAliasDeclarationInInitStatement(DeclaratorContext::ForInit,
                                                attrs);
      FirstPart = Actions.ActOnDeclStmt(DG, DeclStart, Tok.getLocation());
    } else {
      // In C++0x, "for (T NS:a" might not be a typo for ::
      bool MightBeForRangeStmt = getLangOpts().CPlusPlus || getLangOpts().ObjC;
      ColonProtectionRAIIObject ColonProtection(*this, MightBeForRangeStmt);
      ParsedAttributes DeclSpecAttrs(AttrFactory);
      DG = ParseSimpleDeclaration(
          DeclaratorContext::ForInit, DeclEnd, attrs, DeclSpecAttrs, false,
          MightBeForRangeStmt ? &ForRangeInfo : nullptr);
      FirstPart = Actions.ActOnDeclStmt(DG, DeclStart, Tok.getLocation());
      if (ForRangeInfo.ParsedForRangeDecl()) {
        Diag(ForRangeInfo.ColonLoc, getLangOpts().CPlusPlus11
                                        ? diag::warn_cxx98_compat_for_range
                                        : diag::ext_for_range);
        ForRangeInfo.LoopVar = FirstPart;
        FirstPart = StmtResult();
      } else if (Tok.is(tok::semi)) { // for (int x = 4;
        ConsumeToken();
      } else if ((ForEach = isTokIdentifier_in())) {
        Actions.ActOnForEachDeclStmt(DG);
        // ObjC: for (id x in expr)
        ConsumeToken(); // consume 'in'

        if (Tok.is(tok::code_completion)) {
          cutOffParsing();
          Actions.CodeCompletion().CodeCompleteObjCForCollection(getCurScope(),
                                                                 DG);
          return StmtError();
        }
        Collection = ParseExpression();
      } else {
        Diag(Tok, diag::err_expected_semi_for);
      }
    }
  } else {
    ProhibitAttributes(attrs);
    Value = ParseExpression();

    ForEach = isTokIdentifier_in();

    // Turn the expression into a stmt.
    if (!Value.isInvalid()) {
      if (ForEach)
        FirstPart = Actions.ActOnForEachLValueExpr(Value.get());
      else {
        // We already know this is not an init-statement within a for loop, so
        // if we are parsing a C++11 range-based for loop, we should treat this
        // expression statement as being a discarded value expression because
        // we will err below. This way we do not warn on an unused expression
        // that was an error in the first place, like with: for (expr : expr);
        bool IsRangeBasedFor =
            getLangOpts().CPlusPlus11 && !ForEach && Tok.is(tok::colon);
        FirstPart = Actions.ActOnExprStmt(Value, !IsRangeBasedFor);
      }
    }

    if (Tok.is(tok::semi)) {
      ConsumeToken();
    } else if (ForEach) {
      ConsumeToken(); // consume 'in'

      if (Tok.is(tok::code_completion)) {
        cutOffParsing();
        Actions.CodeCompletion().CodeCompleteObjCForCollection(getCurScope(),
                                                               nullptr);
        return StmtError();
      }
      Collection = ParseExpression();
    } else if (getLangOpts().CPlusPlus11 && Tok.is(tok::colon) && FirstPart.get()) {
      // User tried to write the reasonable, but ill-formed, for-range-statement
      //   for (expr : expr) { ... }
      Diag(Tok, diag::err_for_range_expected_decl)
        << FirstPart.get()->getSourceRange();
      SkipUntil(tok::r_paren, StopBeforeMatch);
      SecondPart = Sema::ConditionError();
    } else {
      if (!Value.isInvalid()) {
        Diag(Tok, diag::err_expected_semi_for);
      } else {
        // Skip until semicolon or rparen, don't consume it.
        SkipUntil(tok::r_paren, StopAtSemi | StopBeforeMatch);
        if (Tok.is(tok::semi))
          ConsumeToken();
      }
    }
  }

  InitStatement.exit();

  // Parse the second part of the for specifier.
  if (!ForEach && !ForRangeInfo.ParsedForRangeDecl() &&
      !SecondPart.isInvalid()) {
    // Parse the second part of the for specifier.
    if (Tok.is(tok::semi)) {  // for (...;;
      // no second part.
    } else if (Tok.is(tok::r_paren)) {
      // missing both semicolons.
    } else {
      if (getLangOpts().CPlusPlus) {
        // C++2a: We've parsed an init-statement; we might have a
        // for-range-declaration next.
        bool MightBeForRangeStmt = !ForRangeInfo.ParsedForRangeDecl();
        ColonProtectionRAIIObject ColonProtection(*this, MightBeForRangeStmt);
        SourceLocation SecondPartStart = Tok.getLocation();
        Sema::ConditionKind CK = Sema::ConditionKind::Boolean;
        {
          // The statements in the condition are transformed by its expansion
          // (see EagerCaseExpansion).
          CaseHeaderRAII Header(*this);
          SecondPart = ParseCXXCondition(
              /*InitStmt=*/nullptr, ForLoc, CK,
              // FIXME: recovery if we don't see another semi!
              /*MissingOK=*/true, /*InjectedDecls=*/nullptr,
              MightBeForRangeStmt ? &ForRangeInfo : nullptr,
              /*EnterForConditionScope=*/true);
        }

        if (ForRangeInfo.ParsedForRangeDecl()) {
          Diag(FirstPart.get() ? FirstPart.get()->getBeginLoc()
                               : ForRangeInfo.ColonLoc,
               getLangOpts().CPlusPlus20
                   ? diag::warn_cxx17_compat_for_range_init_stmt
                   : diag::ext_for_range_init_stmt)
              << (FirstPart.get() ? FirstPart.get()->getSourceRange()
                                  : SourceRange());
          if (EmptyInitStmtSemiLoc.isValid()) {
            Diag(EmptyInitStmtSemiLoc, diag::warn_empty_init_statement)
                << /*for-loop*/ 2
                << FixItHint::CreateRemoval(EmptyInitStmtSemiLoc);
          }
        }

        // The hidden variable that holds the element is only built in the first
        // part of the heading above: a pattern after an init-statement
        // (`for (int i = 0; case auto t : r)`) finds the range here.
        if (ForRangeInfo.Pattern && !ForRangeInfo.LoopVar.get())
          ForRangeInfo.LoopVar = Actions.BuildMatchForRangeLoopVar(
              getCurScope(), ForRangeInfo.PatternCaseLoc);

        if (SecondPart.isInvalid()) {
          ExprResult CondExpr = Actions.CreateRecoveryExpr(
              SecondPartStart,
              Tok.getLocation() == SecondPartStart ? SecondPartStart
                                                   : PrevTokLocation,
              {}, Actions.PreferredConditionType(CK));
          if (!CondExpr.isInvalid())
            SecondPart = Actions.ActOnCondition(getCurScope(), ForLoc,
                                                CondExpr.get(), CK,
                                                /*MissingOK=*/false);
        }

      } else {
        // We permit 'continue' and 'break' in the condition of a for loop.
        getCurScope()->AddFlags(Scope::BreakScope | Scope::ContinueScope);

        ExprResult SecondExpr = ParseExpression();
        if (SecondExpr.isInvalid())
          SecondPart = Sema::ConditionError();
        else
          SecondPart = Actions.ActOnCondition(
              getCurScope(), ForLoc, SecondExpr.get(),
              Sema::ConditionKind::Boolean, /*MissingOK=*/true);
      }
    }
  }

  // Enter a break / continue scope, if we didn't already enter one while
  // parsing the second part. Note that break and continue are not permitted
  // within expansion statements.
  if (!getCurScope()->isContinueScope())
    getCurScope()->AddFlags(Scope::BreakScope | Scope::ContinueScope);

  // Parse the third part of the for statement.
  if (!ForEach && !ForRangeInfo.ParsedForRangeDecl()) {
    if (Tok.isNot(tok::semi)) {
      if (!SecondPart.isInvalid())
        Diag(Tok, diag::err_expected_semi_for);
      SkipUntil(tok::r_paren, StopAtSemi | StopBeforeMatch);
    }

    if (Tok.is(tok::semi)) {
      ConsumeToken();
    }

    if (Tok.isNot(tok::r_paren)) {   // for (...;...;)
      // The statements in the increment are transformed by the expansion of the
      // condition (see EagerCaseExpansion).
      CaseHeaderRAII Header(*this);
      ExprResult Third = ParseExpression();
      // FIXME: The C++11 standard doesn't actually say that this is a
      // discarded-value expression, but it clearly should be.
      ThirdPart = Actions.MakeFullDiscardedValueExpr(Third.get());
    }
  }
  // Match the ')'.
  T.consumeClose();

  // [stmt.expand]: the heading of an expansion statement is a
  // for-range-declaration and an expansion-initializer, not a loop.
  bool InvalidExpansionHeading =
      ForRangeInfo.ExpansionStmt && !ForRangeInfo.ParsedForRangeDecl();
  if (InvalidExpansionHeading && Diags.getNumErrors() == ErrorsAtForStart)
    Diag(T.getCloseLocation(), diag::err_expected) << tok::colon;

  // C++ Coroutines [stmt.iter]:
  //   'co_await' can only be used for a range-based for statement.
  if (CoawaitLoc.isValid() && !ForRangeInfo.ParsedForRangeDecl()) {
    Diag(CoawaitLoc, diag::err_for_co_await_not_range_for);
    CoawaitLoc = SourceLocation();
  }

  if (CoawaitLoc.isValid() && getLangOpts().CPlusPlus20)
    Diag(CoawaitLoc, diag::warn_deprecated_for_co_await);

  // We need to perform most of the semantic analysis for a C++0x for-range
  // statememt before parsing the body, in order to be able to deduce the type
  // of an auto-typed loop variable.
  StmtResult ForRangeStmt;
  StmtResult ForEachStmt;

  if (ForRangeInfo.ParsedForRangeDecl()) {
    if (ForRangeInfo.ExpansionStmt)
      ForRangeStmt = Actions.ActOnCXXExpansionStmt(
          ExpansionStmtTemplateParm, TemplateKWLoc, ForLoc, T.getOpenLocation(),
          FirstPart.get(), ForRangeInfo.LoopVar.get(), ForRangeInfo.ColonLoc,
          ForRangeInfo.RangeExpr.get(), T.getCloseLocation(), Sema::BFRK_Build,
          ForRangeInfo.LifetimeExtendTemps);
    else
      ForRangeStmt = Actions.ActOnCXXForRangeStmt(
          getCurScope(), ForLoc, CoawaitLoc, FirstPart.get(),
          ForRangeInfo.LoopVar.get(), ForRangeInfo.ColonLoc,
          ForRangeInfo.RangeExpr.get(), T.getCloseLocation(), Sema::BFRK_Build,
          ForRangeInfo.LifetimeExtendTemps);
    // The filter of a pattern, for the range-for statement and for the
    // expansion statement alike: the body runs for the elements the pattern
    // matches.
    if (ForRangeInfo.Pattern && ForRangeStmt.isUsable()) {
      ExprResult Filter = BuildCaseForRangeCondition(ForRangeInfo);
      if (Filter.isInvalid())
        return StmtError();
      PatternRangeCondition = Actions.ActOnCondition(
          getCurScope(), ForLoc, Filter.get(), Sema::ConditionKind::Boolean,
          /*MissingOK=*/false);
      if (PatternRangeCondition.isInvalid())
        return StmtError();
    }
  } else if (ForEach) {
    // Similarly, we need to do the semantic analysis for a for-range
    // statement immediately in order to close over temporaries correctly.
    ForEachStmt = Actions.ObjC().ActOnObjCForCollectionStmt(
        ForLoc, FirstPart.get(), Collection.get(), T.getCloseLocation());
  } else {
    // In OpenMP loop region loop control variable must be captured and be
    // private. Perform analysis of first part (if any).
    if (getLangOpts().OpenMP && FirstPart.isUsable()) {
      Actions.OpenMP().ActOnOpenMPLoopInitialization(ForLoc, FirstPart.get());
    }
  }

  // OpenACC Restricts a for-loop inside of certain construct/clause
  // combinations, so diagnose that here in OpenACC mode.
  SemaOpenACC::LoopInConstructRAII LCR{getActions().OpenACC()};
  if (ForRangeInfo.ParsedForRangeDecl())
    getActions().OpenACC().ActOnRangeForStmtBegin(ForLoc, ForRangeStmt.get());
  else
    getActions().OpenACC().ActOnForStmtBegin(
        ForLoc, FirstPart.get(), SecondPart.get().second, ThirdPart.get());

  // Set this only right before parsing the body to disallow break/continue in
  // the other parts.
  getCurScope()->setPrecedingLabels(labelsOfNextStatement(PrecedingLabel));

  // C99 6.8.5p5 - In C99, the body of the for statement is a scope, even if
  // there is no compound stmt.  C90 does not have this clause.  We only do this
  // if the body isn't a compound statement to avoid push/pop in common cases.
  //
  // C++ 6.5p2:
  // The substatement in an iteration-statement implicitly defines a local scope
  // which is entered and exited each time through the loop.
  //
  // See comments in ParseIfStatement for why we create a scope for
  // for-init-statement/condition and a new scope for substatement in C++.
  //
  ParseScope InnerScope(this, Scope::DeclScope, C99orCXXorObjC,
                        Tok.is(tok::l_brace));

  // The body of the for loop has the same local mangling number as the
  // for-init-statement.
  // It will only be incremented if the body contains other things that would
  // normally increment the mangling number (like a compound statement).
  if (C99orCXXorObjC)
    getCurScope()->decrementMSManglingNumber();

  MisleadingIndentationChecker MIChecker(*this, MSK_for, ForLoc);

  // Read the body statement.
  if (ForRangeInfo.ExpansionStmt && Tok.isNot(tok::l_brace))
    Diag(Tok, diag::ext_expansion_stmt_non_compound_body);
  StmtResult Body;
  {
    // An expanded case condition (the filter of a range, or the condition)
    // transforms the body for each candidate.
    CaseExpansionHandlerRAII ExpandedHandler(
        *this, ForRangeInfo.ParsedForRangeDecl()
                   ? (ForRangeInfo.Pattern &&
                      willExpandCaseCondition(PatternRangeCondition))
                   : willExpandCaseCondition(SecondPart));
    Body = ParseStatement(TrailingElseLoc);
  }

  if (Body.isUsable())
    MIChecker.Check();

  // Pop the body scope if needed.
  InnerScope.Exit();

  // The filter is only built together with a usable range-for or expansion
  // statement; one whose range failed to parse or to analyse has no condition to
  // build it from.
  if (Body.isUsable() && ForRangeInfo.Pattern && ForRangeStmt.isUsable()) {
    Stmt *TransformedBody = Body.get();
    Expr *Increment = nullptr;
    if (PrepareCaseCondition(PatternRangeCondition, ForLoc, TransformedBody,
                             Increment) == CaseConditionPreparation::Invalid)
      return StmtError();
    assert(!Increment && "range condition acquired an increment");
    if (!TransformedBody)
      TransformedBody = new (Actions.Context)
          CompoundStmt(Body.get()->getBeginLoc(), Body.get()->getEndLoc());
    Body = Actions.ActOnIfStmt(
        ForLoc, IfStatementKind::Ordinary, /*LParenLoc=*/{},
        /*InitStmt=*/nullptr, PatternRangeCondition, /*RParenLoc=*/{},
        TransformedBody, /*ElseLoc=*/{}, /*ElseStmt=*/nullptr);
  }

  getActions().OpenACC().ActOnForStmtEnd(ForLoc, Body);

  // Leave the for-scope.
  ForScope.Exit();

  if (Body.isInvalid() || InvalidExpansionHeading)
    return StmtError();

  if (ForEach)
    return Actions.ObjC().FinishObjCForCollectionStmt(ForEachStmt.get(),
                                                      Body.get());

  if (ForRangeInfo.ParsedForRangeDecl()) {
    if (ForRangeInfo.ExpansionStmt)
      return Actions.FinishCXXExpansionStmt(ForRangeStmt.get(), Body.get());
    else
      return Actions.FinishCXXForRangeStmt(ForRangeStmt.get(), Body.get());
  }

  if (ForRangeInfo.ParsedForRangeDecl())
    return Actions.FinishCXXForRangeStmt(ForRangeStmt.get(), Body.get());

  Stmt *TransformedBody = Body.get();
  Expr *Increment = ThirdPart.get();
  EagerCaseExpansion Source{SecondPart.isInvalid() ? nullptr
                                                   : SecondPart.get().second,
                            TransformedBody, Increment};
  CaseConditionPreparation Preparation =
      PrepareCaseCondition(SecondPart, ForLoc, TransformedBody, Increment);
  if (Preparation == CaseConditionPreparation::Invalid)
    return StmtError();
  if (!TransformedBody)
    TransformedBody = new (Actions.Context)
        CompoundStmt(Body.get()->getBeginLoc(), Body.get()->getEndLoc());
  if (Preparation == CaseConditionPreparation::Expanded)
    ThirdPart = Actions.MakeFullDiscardedValueExpr(Increment);

  StmtResult ForResult = Actions.ActOnForStmt(
      ForLoc, T.getOpenLocation(), FirstPart.get(), SecondPart, ThirdPart,
      T.getCloseLocation(), TransformedBody);
  if (Preparation == CaseConditionPreparation::Deferred)
    expandDeferredCaseStatement(ForResult.get());
  else if (Preparation == CaseConditionPreparation::Expanded &&
           ForResult.isUsable() && Source.Condition)
    recordInPlaceCaseExpansion(ForResult.get(), Source);
  return ForResult;
}

StmtResult Parser::ParseGotoStatement() {
  assert(Tok.is(tok::kw_goto) && "Not a goto stmt!");
  SourceLocation GotoLoc = ConsumeToken();  // eat the 'goto'.

  StmtResult Res;
  if (Tok.is(tok::identifier)) {
    LabelDecl *LD = Actions.LookupOrCreateLabel(Tok.getIdentifierInfo(),
                                                Tok.getLocation());
    Res = Actions.ActOnGotoStmt(GotoLoc, Tok.getLocation(), LD);
    ConsumeToken();
  } else if (Tok.is(tok::star)) {
    // GNU indirect goto extension.
    Diag(Tok, diag::ext_gnu_indirect_goto);
    SourceLocation StarLoc = ConsumeToken();
    ExprResult R(ParseExpression());
    if (R.isInvalid()) {  // Skip to the semicolon, but don't consume it.
      SkipUntil(tok::semi, StopBeforeMatch);
      return StmtError();
    }
    Res = Actions.ActOnIndirectGotoStmt(GotoLoc, StarLoc, R.get());
  } else {
    Diag(Tok, diag::err_expected) << tok::identifier;
    return StmtError();
  }

  return Res;
}

StmtResult Parser::ParseBreakOrContinueStatement(bool IsContinue) {
  SourceLocation KwLoc = ConsumeToken(); // Eat the keyword.
  SourceLocation LabelLoc;
  LabelDecl *Target = nullptr;
  if (Tok.is(tok::code_completion)) {
    cutOffParsing();
    if (getLangOpts().NamedLoops)
      Actions.CodeCompletion().CodeCompleteBreakContinueLabel(getCurScope(),
                                                              IsContinue);
    return StmtError();
  }
  if (Tok.is(tok::identifier)) {
    // The label of the innermost enclosing statement that is labeled by this
    // name (a label may be defined more than once in C++29, P3568R4).
    Target = Actions.LookupLabelForBreakContinue(
        getCurScope(), Tok.getIdentifierInfo(), IsContinue);
    if (!Target)
      Target = Actions.LookupExistingLabel(Tok.getIdentifierInfo(),
                                           Tok.getLocation());
    LabelLoc = ConsumeToken();
    if (!getLangOpts().NamedLoops)
      // TODO: Make this a compatibility/extension warning instead once the
      // syntax of this feature is finalised.
      Diag(LabelLoc, diag::err_c2y_labeled_break_continue) << IsContinue;
    if (!Target) {
      Diag(LabelLoc, diag::err_break_continue_label_not_found) << IsContinue;
      return StmtError();
    }
  }

  if (IsContinue)
    return Actions.ActOnContinueStmt(KwLoc, getCurScope(), Target, LabelLoc);
  return Actions.ActOnBreakStmt(KwLoc, getCurScope(), Target, LabelLoc);
}

StmtResult Parser::ParseContinueStatement() {
  return ParseBreakOrContinueStatement(/*IsContinue=*/true);
}

StmtResult Parser::ParseBreakStatement() {
  return ParseBreakOrContinueStatement(/*IsContinue=*/false);
}

StmtResult Parser::ParseReturnStatement() {
  assert((Tok.is(tok::kw_return) || Tok.is(tok::kw_co_return)) &&
         "Not a return stmt!");
  bool IsCoreturn = Tok.is(tok::kw_co_return);
  SourceLocation ReturnLoc = ConsumeToken();  // eat the 'return'.

  ExprResult R;
  if (Tok.isNot(tok::semi)) {
    if (!IsCoreturn)
      PreferredType.enterReturn(Actions, Tok.getLocation());
    // FIXME: Code completion for co_return.
    if (Tok.is(tok::code_completion) && !IsCoreturn) {
      cutOffParsing();
      Actions.CodeCompletion().CodeCompleteExpression(
          getCurScope(), PreferredType.get(Tok.getLocation()));
      return StmtError();
    }

    if (Tok.is(tok::l_brace) && getLangOpts().CPlusPlus) {
      R = ParseInitializer();
      if (R.isUsable())
        Diag(R.get()->getBeginLoc(),
             getLangOpts().CPlusPlus11
                 ? diag::warn_cxx98_compat_generalized_initializer_lists
                 : diag::ext_generalized_initializer_lists)
            << R.get()->getSourceRange();
    } else
      R = ParseExpression();
    if (R.isInvalid()) {
      SkipUntil(tok::r_brace, StopAtSemi | StopBeforeMatch);
      return StmtError();
    }
  }
  if (IsCoreturn)
    return Actions.ActOnCoreturnStmt(getCurScope(), ReturnLoc, R.get());
  return Actions.ActOnReturnStmt(ReturnLoc, R.get(), getCurScope());
}

StmtResult Parser::ParseDeferStatement(SourceLocation *TrailingElseLoc) {
  assert(Tok.is(tok::kw__Defer));
  SourceLocation DeferLoc = ConsumeToken();

  Actions.ActOnStartOfDeferStmt(DeferLoc, getCurScope());

  llvm::scope_exit OnError([&] { Actions.ActOnDeferStmtError(getCurScope()); });

  StmtResult Res = ParseStatement(TrailingElseLoc);
  if (!Res.isUsable())
    return StmtError();

  // The grammar specifically calls for an unlabeled-statement here.
  if (auto *L = dyn_cast<LabelStmt>(Res.get())) {
    Diag(L->getIdentLoc(), diag::err_defer_ts_labeled_stmt);
    return StmtError();
  }

  OnError.release();
  return Actions.ActOnEndOfDeferStmt(Res.get(), getCurScope());
}

StmtResult Parser::ParsePragmaLoopHint(StmtVector &Stmts,
                                       ParsedStmtContext StmtCtx,
                                       SourceLocation *TrailingElseLoc,
                                       ParsedAttributes &Attrs,
                                       LabelDecl *PrecedingLabel) {
  // Create temporary attribute list.
  ParsedAttributes TempAttrs(AttrFactory);

  SourceLocation StartLoc = Tok.getLocation();

  // Get loop hints and consume annotated token.
  while (Tok.is(tok::annot_pragma_loop_hint)) {
    LoopHint Hint;
    if (!HandlePragmaLoopHint(Hint))
      continue;

    ArgsUnion ArgHints[] = {Hint.PragmaNameLoc, Hint.OptionLoc, Hint.StateLoc,
                            ArgsUnion(Hint.ValueExpr)};
    TempAttrs.addNew(Hint.PragmaNameLoc->getIdentifierInfo(), Hint.Range,
                     AttributeScopeInfo(), ArgHints, /*numArgs=*/4,
                     ParsedAttr::Form::Pragma());
  }

  // Get the next statement.
  MaybeParseCXX11Attributes(Attrs);

  ParsedAttributes EmptyDeclSpecAttrs(AttrFactory);
  StmtResult S = ParseStatementOrDeclarationAfterAttributes(
      Stmts, StmtCtx, TrailingElseLoc, Attrs, EmptyDeclSpecAttrs,
      PrecedingLabel);

  Attrs.takeAllPrependingFrom(TempAttrs);

  // Start of attribute range may already be set for some invalid input.
  // See PR46336.
  if (Attrs.Range.getBegin().isInvalid())
    Attrs.Range.setBegin(StartLoc);

  return S;
}

Decl *Parser::ParseFunctionStatementBody(Decl *Decl, ParseScope &BodyScope,
                                         CachedTokens *Contracts) {
  assert(Tok.is(tok::l_brace));
  SourceLocation LBraceLoc = Tok.getLocation();

  PrettyDeclStackTraceEntry CrashInfo(Actions.Context, Decl, LBraceLoc,
                                      "parsing function body");

  // Save and reset current vtordisp stack if we have entered a C++ method body.
  bool IsCXXMethod =
      getLangOpts().CPlusPlus && Decl && isa<CXXMethodDecl>(Decl);
  Sema::PragmaStackSentinelRAII
    PragmaStackSentinel(Actions, "InternalPragmaState", IsCXXMethod);

  // Do not enter a scope for the brace, as the arguments are in the same scope
  // (the function body) as the body itself.  Instead, just read the statement
  // list and put it into a CompoundStmt for safe keeping.
  StmtResult FnBody(ParseCompoundStatementBody());

  // If the function body could not be parsed, make a bogus compoundstmt.
  if (FnBody.isInvalid()) {
    Sema::CompoundScopeRAII CompoundScope(Actions);
    FnBody = Actions.ActOnCompoundStmt(LBraceLoc, LBraceLoc, {}, false);
  }

  BodyScope.Exit();
  if (Decl && Contracts && !Contracts->empty())
    ParseContractsAfterBody(*Contracts, Decl->getAsFunction(), FnBody.get());
  return Actions.ActOnFinishFunctionBody(Decl, FnBody.get());
}

Decl *Parser::ParseFunctionTryBlock(Decl *Decl, ParseScope &BodyScope,
                                    CachedTokens *Contracts) {
  assert(Tok.is(tok::kw_try) && "Expected 'try'");
  SourceLocation TryLoc = ConsumeToken();

  PrettyDeclStackTraceEntry CrashInfo(Actions.Context, Decl, TryLoc,
                                      "parsing function try block");

  // Constructor initializer list?
  if (Tok.is(tok::colon))
    ParseConstructorInitializer(Decl);
  else
    Actions.ActOnDefaultCtorInitializers(Decl);

  // Save and reset current vtordisp stack if we have entered a C++ method body.
  bool IsCXXMethod =
      getLangOpts().CPlusPlus && Decl && isa<CXXMethodDecl>(Decl);
  Sema::PragmaStackSentinelRAII
    PragmaStackSentinel(Actions, "InternalPragmaState", IsCXXMethod);

  SourceLocation LBraceLoc = Tok.getLocation();
  StmtResult FnBody(ParseCXXTryBlockCommon(TryLoc, /*FnTry*/true));
  // If we failed to parse the try-catch, we just give the function an empty
  // compound statement as the body.
  if (FnBody.isInvalid()) {
    Sema::CompoundScopeRAII CompoundScope(Actions);
    FnBody = Actions.ActOnCompoundStmt(LBraceLoc, LBraceLoc, {}, false);
  }

  BodyScope.Exit();
  if (Decl && Contracts && !Contracts->empty())
    ParseContractsAfterBody(*Contracts, Decl->getAsFunction(), FnBody.get());
  return Actions.ActOnFinishFunctionBody(Decl, FnBody.get());
}

bool Parser::trySkippingFunctionBody() {
  assert(SkipFunctionBodies &&
         "Should only be called when SkipFunctionBodies is enabled");
  if (!PP.isCodeCompletionEnabled()) {
    SkipFunctionBody();
    return true;
  }

  // We're in code-completion mode. Skip parsing for all function bodies unless
  // the body contains the code-completion point.
  TentativeParsingAction PA(*this);
  bool IsTryCatch = Tok.is(tok::kw_try);
  CachedTokens Toks;
  bool ErrorInPrologue = ConsumeAndStoreFunctionPrologue(Toks);
  if (llvm::any_of(Toks, [](const Token &Tok) {
        return Tok.is(tok::code_completion);
      })) {
    PA.Revert();
    return false;
  }
  if (ErrorInPrologue) {
    PA.Commit();
    SkipMalformedDecl();
    return true;
  }
  if (!SkipUntil(tok::r_brace, StopAtCodeCompletion)) {
    PA.Revert();
    return false;
  }
  while (IsTryCatch && Tok.is(tok::kw_catch)) {
    if (!SkipUntil(tok::l_brace, StopAtCodeCompletion) ||
        !SkipUntil(tok::r_brace, StopAtCodeCompletion)) {
      PA.Revert();
      return false;
    }
  }
  PA.Commit();
  return true;
}

StmtResult Parser::ParseCXXTryBlock() {
  assert(Tok.is(tok::kw_try) && "Expected 'try'");

  SourceLocation TryLoc = ConsumeToken();
  return ParseCXXTryBlockCommon(TryLoc);
}

StmtResult Parser::ParseCXXTryBlockCommon(SourceLocation TryLoc, bool FnTry) {
  if (Tok.isNot(tok::l_brace))
    return StmtError(Diag(Tok, diag::err_expected) << tok::l_brace);

  StmtResult TryBlock(ParseCompoundStatement(
      /*isStmtExpr=*/false, /*isDoExpr=*/false,
      Scope::DeclScope | Scope::TryScope | Scope::CompoundStmtScope |
          (FnTry ? Scope::FnTryCatchScope : Scope::NoScope)));
  if (TryBlock.isInvalid())
    return TryBlock;

  // Borland allows SEH-handlers with 'try'

  if ((Tok.is(tok::identifier) &&
       Tok.getIdentifierInfo() == getSEHExceptKeyword()) ||
      Tok.is(tok::kw___finally)) {
    // TODO: Factor into common return ParseSEHHandlerCommon(...)
    StmtResult Handler;
    if(Tok.getIdentifierInfo() == getSEHExceptKeyword()) {
      SourceLocation Loc = ConsumeToken();
      Handler = ParseSEHExceptBlock(Loc);
    }
    else {
      SourceLocation Loc = ConsumeToken();
      Handler = ParseSEHFinallyBlock(Loc);
    }
    if(Handler.isInvalid())
      return Handler;

    return Actions.ActOnSEHTryBlock(true /* IsCXXTry */,
                                    TryLoc,
                                    TryBlock.get(),
                                    Handler.get());
  }
  else {
    StmtVector Handlers;

    // C++11 attributes can't appear here, despite this context seeming
    // statement-like.
    DiagnoseAndSkipCXX11Attributes();

    if (Tok.isNot(tok::kw_catch))
      return StmtError(Diag(Tok, diag::err_expected_catch));
    while (Tok.is(tok::kw_catch)) {
      StmtResult Handler(ParseCXXCatchBlock(FnTry));
      if (!Handler.isInvalid())
        Handlers.push_back(Handler.get());
    }
    // Don't bother creating the full statement if we don't have any usable
    // handlers.
    if (Handlers.empty())
      return StmtError();

    return Actions.ActOnCXXTryBlock(TryLoc, TryBlock.get(), Handlers);
  }
}

StmtResult Parser::ParseCXXCatchBlock(bool FnCatch) {
  assert(Tok.is(tok::kw_catch) && "Expected 'catch'");

  SourceLocation CatchLoc = ConsumeToken();

  BalancedDelimiterTracker T(*this, tok::l_paren);
  if (T.expectAndConsume())
    return StmtError();

  // C++ 3.3.2p3:
  // The name in a catch exception-declaration is local to the handler and
  // shall not be redeclared in the outermost block of the handler.
  ParseScope CatchScope(
      this, Scope::DeclScope | Scope::ControlScope | Scope::CatchScope |
                (FnCatch ? Scope::FnTryCatchScope : Scope::NoScope));

  // exception-declaration is equivalent to '...' or a parameter-declaration
  // without default arguments.
  Decl *ExceptionDecl = nullptr;
  if (Tok.isNot(tok::ellipsis)) {
    ParsedAttributes Attributes(AttrFactory);
    MaybeParseCXX11Attributes(Attributes);

    DeclSpec DS(AttrFactory);

    if (ParseCXXTypeSpecifierSeq(DS))
      return StmtError();

    Declarator ExDecl(DS, Attributes, DeclaratorContext::CXXCatch);
    ParseDeclarator(ExDecl);
    ExceptionDecl = Actions.ActOnExceptionDeclarator(getCurScope(), ExDecl);
  } else
    ConsumeToken();

  T.consumeClose();
  if (T.getCloseLocation().isInvalid())
    return StmtError();

  if (Tok.isNot(tok::l_brace))
    return StmtError(Diag(Tok, diag::err_expected) << tok::l_brace);

  // FIXME: Possible draft standard bug: attribute-specifier should be allowed?
  StmtResult Block(ParseCompoundStatement());
  if (Block.isInvalid())
    return Block;

  return Actions.ActOnCXXCatchBlock(CatchLoc, ExceptionDecl, Block.get());
}

void Parser::ParseMicrosoftIfExistsStatement(StmtVector &Stmts) {
  IfExistsCondition Result;
  if (ParseMicrosoftIfExistsCondition(Result))
    return;

  // Handle dependent statements by parsing the braces as a compound statement.
  // This is not the same behavior as Visual C++, which don't treat this as a
  // compound statement, but for Clang's type checking we can't have anything
  // inside these braces escaping to the surrounding code.
  if (Result.Behavior == IfExistsBehavior::Dependent) {
    if (!Tok.is(tok::l_brace)) {
      Diag(Tok, diag::err_expected) << tok::l_brace;
      return;
    }

    StmtResult Compound = ParseCompoundStatement();
    if (Compound.isInvalid())
      return;

    StmtResult DepResult = Actions.ActOnMSDependentExistsStmt(Result.KeywordLoc,
                                                              Result.IsIfExists,
                                                              Result.SS,
                                                              Result.Name,
                                                              Compound.get());
    if (DepResult.isUsable())
      Stmts.push_back(DepResult.get());
    return;
  }

  BalancedDelimiterTracker Braces(*this, tok::l_brace);
  if (Braces.consumeOpen()) {
    Diag(Tok, diag::err_expected) << tok::l_brace;
    return;
  }

  switch (Result.Behavior) {
  case IfExistsBehavior::Parse:
    // Parse the statements below.
    break;

  case IfExistsBehavior::Dependent:
    llvm_unreachable("Dependent case handled above");

  case IfExistsBehavior::Skip:
    Braces.skipToEnd();
    return;
  }

  // Condition is true, parse the statements.
  while (Tok.isNot(tok::r_brace)) {
    StmtResult R =
        ParseStatementOrDeclaration(Stmts, ParsedStmtContext::Compound);
    if (R.isUsable())
      Stmts.push_back(R.get());
  }
  Braces.consumeClose();
}

ExprResult Parser::ParseDoExpression() {
  assert(Tok.is(tok::kw_do) && "Not a do-expression!");
  SourceLocation DoLoc = ConsumeToken(); // eat 'do'

  // The parameter of an expansion statement in the body (see
  // Sema::ActOnExpansionStmtDeclaration) is one level further in than the
  // 'auto' of the parameters before the one whose default argument, or whose
  // type, the do-expression is in, as the parameters of a generic lambda are.
  TemplateParameterDepthRAII AbbreviatedTemplateDepth(TemplateParameterDepth);
  if (unsigned Depth = getDepthInsideAbbreviatedTemplate();
      Depth > TemplateParameterDepth)
    AbbreviatedTemplateDepth.addDepth(Depth - TemplateParameterDepth);

  if (Tok.is(tok::code_completion)) {
    cutOffParsing();
    Actions.CodeCompletion().CodeCompleteDoExprIntroducer(
        getCurScope(), /*AfterCaptures=*/false);
    return ExprError();
  }

  // Push a do-expression context before parsing either the optional
  // parenthesized init statements or the body. At namespace scope this creates
  // the synthetic function context that makes those declarations local to the
  // do-expression.
  Actions.ActOnStartDoExpr(DoLoc, QualType());
  // A label is declared in the scope of the function it is in: where there is
  // none (namespace scope, a default member initializer, a default argument),
  // the body has one of its own, as the function context it has.
  //
  // The function that a class is in (a local class) is not the function of a
  // body that is in the class (a default member initializer, a default argument
  // of one of its members): a class that the body declares is a local class of
  // the body, as it is where the class that has the body is not a local one,
  // and is not a nested class of the class that has the body (the scopes that
  // tell the two apart stop at a function scope).
  bool InFunction = false;
  for (const Scope *S = getCurScope(); S; S = S->getParent()) {
    if (S->isFunctionScope()) {
      InFunction = true;
      break;
    }
    if (S->isClassScope())
      break;
  }
  unsigned DoExprScopeFlags = Scope::DeclScope;
  if (!InFunction)
    DoExprScopeFlags |= Scope::FnScope;
  ParseScope DoExprScope(this, DoExprScopeFlags);

  // Optional init-captures: `[ name = init, ... ]`. Each `name = init` becomes
  // a `decltype((init))` local declaration, registered in order so a later
  // capture can name an earlier one.
  StmtResult InitStmt;
  if (Tok.is(tok::l_square)) {
    BalancedDelimiterTracker T(*this, tok::l_square);
    if (T.consumeOpen()) {
      Actions.ActOnDoExprError();
      return ExprError();
    }

    // A lambda in an init-capture, or in the body below, is in what the
    // do-expression is in (the initializer of a variable, a default argument,
    // a default member initializer): the closure type is mangled, and numbered,
    // there.
    EnterExpressionEvaluationContext EvalContext(
        Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated,
        Actions.currentEvaluationContext().ManglingContextDecl,
        Sema::ExpressionEvaluationContextRecord::EK_Other,
        /*ShouldEnter=*/true);
    Actions.currentEvaluationContext().InLifetimeExtendingContext = true;

    SmallVector<Stmt *, 4> InitStmts;
    while (Tok.isNot(tok::r_square)) {
      if (Tok.is(tok::eof)) {
        Diag(Tok, diag::err_expected) << tok::r_square;
        Actions.ActOnDoExprError();
        return ExprError();
      }

      if (Tok.isNot(tok::identifier)) {
        Diag(Tok, diag::err_expected) << tok::identifier;
        // `[&x]`, `[=]`, `[this]`, `[*this]` and `[...xs]` are lambda-capture
        // spellings. A do-expression has no captures, so say so once instead
        // of leaving the user to guess what the identifier was wanted for.
        if (Tok.isOneOf(tok::amp, tok::equal, tok::kw_this, tok::star,
                        tok::ellipsis))
          Diag(Tok, diag::note_do_expr_init_hoist_not_a_capture);
        SkipUntil(tok::r_square, StopAtSemi | StopBeforeMatch);
        Actions.ActOnDoExprError();
        return ExprError();
      }
      IdentifierInfo *Id = Tok.getIdentifierInfo();
      SourceLocation IdLoc = ConsumeToken();

      if (!TryConsumeToken(tok::equal)) {
        Diag(Tok, diag::err_expected) << tok::equal;
        // `do [x] { ... }` is what a user migrating from `[x] { ... }()`
        // writes first. The hoist that copies `x` is what they meant.
        if (Tok.isOneOf(tok::comma, tok::r_square))
          Diag(IdLoc, diag::note_do_expr_init_hoist_not_a_capture)
              << FixItHint::CreateInsertion(
                     Tok.getLocation(), (Twine(" = ") + Id->getName()).str());
        SkipUntil(tok::r_square, StopAtSemi | StopBeforeMatch);
        Actions.ActOnDoExprError();
        return ExprError();
      }
      SourceLocation EqLoc = PrevTokLocation;

      ExprResult Init = ParseAssignmentExpression();
      if (Init.isInvalid()) {
        SkipUntil(tok::r_square, StopAtSemi | StopBeforeMatch);
        Actions.ActOnDoExprError();
        return ExprError();
      }

      DeclResult Capture = Actions.ActOnDoExprInitCapture(
          getCurScope(), Id, IdLoc, EqLoc, Init.get());
      if (Capture.isInvalid()) {
        SkipUntil(tok::r_square, StopAtSemi | StopBeforeMatch);
        Actions.ActOnDoExprError();
        return ExprError();
      }

      StmtResult DeclStmt = Actions.ActOnDeclStmt(
          Actions.ConvertDeclToDeclGroup(Capture.get()), IdLoc,
          PrevTokLocation);
      if (DeclStmt.isUsable())
        InitStmts.push_back(DeclStmt.get());

      if (!TryConsumeToken(tok::comma))
        break;
    }

    if (Tok.isNot(tok::r_square)) {
      Diag(Tok, diag::err_expected) << tok::r_square;
      SkipUntil(tok::r_square, StopAtSemi | StopBeforeMatch);
      Actions.ActOnDoExprError();
      return ExprError();
    }

    SourceLocation LSquareLoc = T.getOpenLocation();
    SourceLocation RSquareLoc = Tok.getLocation();
    T.consumeClose();
    auto LifetimeExtendTemps =
        Actions.currentEvaluationContext().ForRangeLifetimeExtendTemps;
    if (!InitStmts.empty())
      InitStmt = Actions.ActOnDoExprInitStmt(LSquareLoc, RSquareLoc, InitStmts,
                                             LifetimeExtendTemps);
  }

  if (Tok.is(tok::code_completion)) {
    cutOffParsing();
    Actions.CodeCompletion().CodeCompleteDoExprIntroducer(
        getCurScope(), /*AfterCaptures=*/true);
    Actions.ActOnDoExprError();
    return ExprError();
  }

  TypeSourceInfo *ExplicitTSI = nullptr;
  QualType ExplicitType;
  if (Tok.is(tok::arrow)) {
    SourceRange Range;
    // Completion inside the type should also offer the `{` that ends it.
    size_t DoDepth = Actions.DoExprStack.size();
    if (DoDepth)
      Actions.DoExprStack.back().ParsingResultType = true;
    TypeResult TR =
        ParseTrailingReturnType(Range, /*MayBeFollowedByDirectInit=*/false);
    if (Actions.DoExprStack.size() == DoDepth && DoDepth)
      Actions.DoExprStack.back().ParsingResultType = false;
    if (TR.isInvalid()) {
      SkipUntil(tok::r_brace, StopAtSemi | StopBeforeMatch);
      Actions.ActOnDoExprError();
      return ExprError();
    }
    ExplicitType = Actions.GetTypeFromParser(TR.get(), &ExplicitTSI);
    Actions.ActOnDoExprExplicitType(ExplicitTSI);
  }

  if (Tok.isNot(tok::l_brace)) {
    Diag(Tok, diag::err_expected) << tok::l_brace;
    Actions.ActOnDoExprError();
    return ExprError();
  }

  SourceLocation LBraceLoc = Tok.getLocation();

  // Parse the body as a compound statement. We deliberately do NOT introduce
  // a function/break/continue scope: `return`, `break`, `continue` inside the
  // body operate on the enclosing function/loop, exactly as if the body were
  // inlined at the use site.
  //
  // The body does get its own expression evaluation context, the way a
  // statement expression's does. The body is a sequence of *statements*, each
  // with full-expressions of its own, but it is parsed in the middle of the
  // enclosing full-expression -- whose pending cleanup state would otherwise
  // be visible to them. The first nested full-expression in the body would
  // then consume it and become the ExprWithCleanups that the enclosing
  // full-expression needed, moving the enclosing temporaries' destruction out
  // to the end of the block. Entering a context resets the cleanup state for
  // the body and merges it back on the way out, so a `do_return` operand's
  // temporaries still reach the enclosing full-expression.
  StmtResult Body;
  {
    EnterExpressionEvaluationContext BodyContext(
        Actions, Actions.currentEvaluationContext().Context,
        Sema::ReuseLambdaContextDecl);
    Body = ParseCompoundStatement(/*isStmtExpr=*/false, /*isDoExpr=*/true);
  }

  if (Body.isInvalid()) {
    Actions.ActOnDoExprError();
    return ExprError();
  }

  SourceLocation RBraceLoc = PrevTokLocation;

  // The scope ends while the function scope that stands for the body, if it
  // has one, is still there: what is diagnosed when a scope is popped (a 'goto'
  // to a label that is defined more than once) is known to it, as it is to the
  // function scope of a function body, which is finished after the scope of
  // the body.
  DoExprScope.Exit();

  return Actions.ActOnDoExpr(DoLoc, LBraceLoc,
                             InitStmt.isUsable() ? InitStmt.get() : nullptr,
                             Body.get(), RBraceLoc, ExplicitTSI);
}

StmtResult Parser::ParseDoReturnStatement() {
  assert(Tok.is(tok::kw_do_return) && "Not a do_return statement!");
  SourceLocation DoReturnLoc = ConsumeToken();

  // The operand converts to the result type of the do-expression when the
  // user wrote one (`do -> T { ... }`); enterTypeCast is only a way of saying
  // "prefer this type" to code completion.
  if (!Actions.DoExprStack.empty() &&
      !Actions.DoExprStack.back().ExplicitType.isNull() &&
      !Actions.DoExprStack.back().ExplicitType->getContainedAutoType())
    PreferredType.enterTypeCast(Tok.getLocation(),
                                Actions.DoExprStack.back().ExplicitType);

  ExprResult R;
  if (Tok.isNot(tok::semi)) {
    if (Tok.is(tok::l_brace) && getLangOpts().CPlusPlus) {
      R = ParseInitializer();
    } else {
      R = ParseExpression();
    }
    if (R.isInvalid()) {
      SkipUntil(tok::r_brace, StopAtSemi | StopBeforeMatch);
      return StmtError();
    }
  }
  return Actions.ActOnDoReturnStmt(DoReturnLoc, R.get(), getCurScope());
}
