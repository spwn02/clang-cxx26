
#include "clang/Parse/Parser.h"

#include "clang/AST/ASTContext.h"
#include "clang/AST/PrettyDeclStackTrace.h"
#include "clang/AST/StmtCXX.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/TargetInfo.h"
#include "clang/Basic/TokenKinds.h"
#include "clang/Parse/Parser.h"
#include "clang/Parse/RAIIObjectsForParser.h"
#include "clang/Sema/DeclSpec.h"
#include "clang/Sema/EnterExpressionEvaluationContext.h"
#include "clang/Sema/Scope.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/TimeProfiler.h"
#include "llvm/ADT/ScopeExit.h"
#include <optional>

using namespace clang;

std::optional<ContractKind>
Parser::getContractKeyword(const Token &Token) const {
  // We offer the reserved keywords as identifiers in C++11 mode.
  if (!getLangOpts().CPlusPlus11 ||
      (Token.isNot(tok::identifier) && !Token.is(tok::kw_contract_assert)))
    return std::nullopt;

  // If we have a contract_assert keyword, we've may be using contract as an
  // extension, so don't check the language options.
  if (Token.is(tok::kw_contract_assert))
    return ContractKind::Assert;

  const IdentifierInfo *II = Token.getIdentifierInfo();
  assert(II && "Missing identifier info");

  if (!Ident_pre) {
    Ident_pre = &PP.getIdentifierTable().get("pre");
    Ident___pre = &PP.getIdentifierTable().get("__pre");

    Ident_post = &PP.getIdentifierTable().get("post");
    Ident___post = &PP.getIdentifierTable().get("__post");
  }

  if ((II == Ident_pre && getLangOpts().Contracts) || II == Ident___pre)
    return ContractKind::Pre;

  if ((II == Ident_post && getLangOpts().Contracts) || II == Ident___post)
    return ContractKind::Post;

  return std::nullopt;
}

bool Parser::isAssertionControlAfterTrailingReturnType(const Declarator &D) {
  if (D.getContext() != DeclaratorContext::TrailingReturn &&
      D.getContext() != DeclaratorContext::TrailingReturnVar)
    return false;
  // The control is only recognized where ParseFunctionContractSpecifierImpl
  // and LateParseFunctionContractSpecifier accept it.
  if (!getLangOpts().CPlusPlus26 || !isFunctionContractKeyword() ||
      NextToken().isNot(tok::less))
    return false;

  // Only a template-id followed by '::' continues the type-id (the
  // nested-name-specifier of a pointer to member, `int pre<T>::*`, when a
  // template named 'pre' exists). Otherwise the type-id ended before the
  // keyword, and annotating `pre<...>` as a template-id (which C++20
  // [temp.names]p3 allows for an undeclared name or a function name) would
  // swallow the keyword.
  return !isTemplateIdBeforeScopeResolution();
}

void Parser::LateParseFunctionContractSpecifierSeq(CachedTokens &Toks) {
  while (isFunctionContractKeyword(Tok)) {
    if (!LateParseFunctionContractSpecifier(Toks)) {
      return;
    }
  }
}

static const char *getContractKeywordStr(ContractKind CK) {
  switch (CK) {
  case ContractKind::Pre:
    return "pre";
  case ContractKind::Post:
    return "post";
  case ContractKind::Assert:
    return "contract_assert";
  }
  llvm_unreachable("unhandled case");
}

bool Parser::LateParseFunctionContractSpecifier(CachedTokens &Toks) {
  assert(isFunctionContractKeyword(Tok) && "Not in a contract");
  ContractKind CK = getContractKeyword(Tok).value();
  const char *CKStr = getContractKeywordStr(CK);

  // Consume and cache the starting token.
  Token StartTok = Tok;
  SourceRange ContractRange = SourceRange(ConsumeToken());

  // A specifier that is not cached whole is not cached: parsed later, its
  // keyword alone would diagnose again what is diagnosed here.
  const size_t FirstToken = Toks.size();
  bool Cached = false;
  auto DropPartialSpecifier = llvm::make_scope_exit([&] {
    if (!Cached)
      Toks.truncate(FirstToken);
  });

  Toks.push_back(StartTok);
  // Preserve the assertion-control id-expression for the late parse. This
  // syntax is only recognized after one of the contract keywords.
  if (getLangOpts().CPlusPlus26 && Tok.is(tok::less)) {
    unsigned AngleDepth = 0;
    do {
      Toks.push_back(Tok);
      if (Tok.is(tok::less))
        ++AngleDepth;
      else if (Tok.is(tok::greater))
        --AngleDepth;
      else if (Tok.is(tok::greatergreater))
        AngleDepth -= std::min(AngleDepth, 2u);
      ConsumeAnyToken();
    } while (AngleDepth != 0 && Tok.isNot(tok::eof));
    if (AngleDepth != 0)
      return false;
  }
  // Attributes belong to the assertion and must survive delayed parsing.
  while (Tok.is(tok::l_square) && NextToken().is(tok::l_square)) {
    Toks.push_back(Tok);
    ConsumeBracket();
    if (!ConsumeAndStoreUntil(tok::r_square, Toks, /*StopAtSemi=*/true,
                             /*ConsumeFinalToken=*/true))
      return false;
  }

  // Check for a '('.
  if (!Tok.is(tok::l_paren)) {
    // If this is a bare 'noexcept', we're done.

    Diag(Tok, diag::err_expected_lparen_after) << CKStr;
    return false;
  }

  // Cache the tokens for the exception-specification.

  Toks.push_back(Tok);                  // '('
  ContractRange.setEnd(ConsumeParen()); // '('

  ConsumeAndStoreUntil(tok::r_paren, Toks,
                       /*StopAtSemi=*/true,
                       /*ConsumeFinalToken=*/true);
  ContractRange.setEnd(Toks.back().getLocation());
  Cached = true;
  return true;
}

/// ParseContractAssertStatement
///
///  assertion-statement:
///     'contract_assert' attribute-specifier-seq[opt] '('
///     conditional-expression ')' ';'
///
StmtResult Parser::ParseContractAssertStatement() {
  assert((Tok.is(tok::kw_contract_assert)) &&
         "Not a contract asssert statement");
  bool IsInvalidTmp = false;
  return ParseFunctionContractSpecifierImpl({}, CSO_FunctionContext, IsInvalidTmp);
}

/// ParseFunctionContractSpecifierSeq - Parse a series of pre/post contracts on
/// a function declaration.
///
///   function-contract-specifier-seq :
///       function-contract-specifier function-contract-specifier-seq
//
///   function-contract-specifier:
///       precondition-specifier
///       postcondition-specifier
//
///   precondition-specifier:
///       pre attribute-specifier-seq[opt] ( conditional-expression )
///
///   postcondition-specifier:
///       post attribute-specifier-seq[opt] ( result-name-introducer[opt]
///       conditional-expression )
///
///   result-name-introducer:
///       attributed-identifier :
/// True if `Tok` is genuinely the code-completion token, or -- defensively,
/// for a case not reproduced but plausible -- an identifier sitting exactly
/// at the recorded completion location while completion is pending. Prefer
/// this over a bare `Tok.is(tok::code_completion)` inside the specifier loop
/// below.
///
/// This also covers a partial later specifier, e.g. `void f() pre(x)
/// po<cursor>`. Lexer::LexIdentifier returns tok::code_completion when the
/// completion offset is at the end of an identifier, so parser recovery (and
/// ParseFunctionDefinition's SkipUntil) is not involved in this case.
static bool isAtCodeCompletionPoint(const Preprocessor &PP, const Token &Tok) {
  return Tok.is(tok::code_completion) ||
         (PP.isCodeCompletionReached() &&
          Tok.getLocation() == PP.getCodeCompletionLoc());
}

void Parser::ParseContractSpecifierSequence(Declarator &DeclarationInfo,
                                            bool EnterScope,
                                            QualType TrailingReturnType) {
  // Contract specifiers are parsed after the virt-specifiers, past the point
  // CodeCompleteFunctionQualifiers covers. A code-completion token is not a
  // contract keyword, so without this the early return below would silently
  // drop the completion instead of offering `pre`/`post`. Gated on Contracts
  // so that translation units without the feature keep their prior behavior.
  // Fixes the *first* specifier position, e.g. `void f() <cursor>` -- see
  // isAtCodeCompletionPoint's doc comment for what this does not fix.
  if (isAtCodeCompletionPoint(PP, Tok) && getLangOpts().Contracts) {
    cutOffParsing();
    Actions.CodeCompletion().CodeCompleteFunctionContractSpecifiers();
    return;
  }

  if (!isFunctionContractKeyword(Tok))
    return;

  // A function-contract-specifier follows the declarator of a function; after
  // anything else ('int (x) post', 'int x pre(1);') the token is not one.
  if (!DeclarationInfo.isFunctionDeclarator())
    return;

  // The predicate is parsed while the declarator that it is part of is: the
  // lambdas and the do-expressions in it end with a statement, and the
  // statement frees the template-ids that were annotated so far, among them the
  // name of the declarator ('template <> int f<char>(char) pre([]{...}())'),
  // which the function is declared with after this.
  DelayTemplateIdDestructionRAII DontDestroyTemplateIds(
      *this, /*DelayTemplateIdDestruction=*/true);

  // The parameters that the 'auto' of the parameters of the function are
  // ('int f(const auto q) pre(...)') are the template parameters of a level of
  // their own, which the parse of the predicate is in: the lambdas that are
  // written in it ('[&](auto a) {...}') have their template parameters one
  // level further in, or they are the parameters of the same level ('a' and
  // 'q' would be the same type), and what the call of one is called with is not
  // deduced. A function that is declared in its class is not affected: its
  // specifiers are parsed after the function is, with the level in place.
  AbbreviatedTemplateRAII InTemplate(
      Actions, TemplateParameterDepth,
      DeclarationInfo.getInventedTemplateParameterList());

  std::optional<QualType> CachedType;
  auto ReturnTypeResolver = [&](SourceRange &Written) {
    const auto &FTI = DeclarationInfo.getFunctionTypeInfo();
    Written = FTI.hasTrailingReturnType()
                  ? FTI.getTrailingReturnTypeLoc()
                  : DeclarationInfo.getDeclSpec().getTypeSpecTypeLoc();
    if (!CachedType) {
      QualType ReturnType = TrailingReturnType;
      if (ReturnType.isNull()) {
        TypeSourceInfo *TInfo = Actions.GetTypeForDeclarator(DeclarationInfo);
        assert(TInfo && TInfo->getType()->isFunctionType());
        ReturnType = TInfo->getType()->getAs<FunctionType>()->getReturnType();
      }
      CachedType = ReturnType;
    }
    return CachedType.value();
  };

  // The type of the result of a function that is not a template, and has a
  // placeholder for its return type, is known when the body is parsed: the
  // contracts that have a name for the result are parsed after it. (Any other
  // declaration cannot have one, [dcl.contract.res]p2.)
  auto IsReturnTypeOfBody = [&] {
    SourceRange Written;
    if (!EnterScope) {
      auto *Call = cast<FunctionDecl>(Actions.CurContext);
      return !Call->isDependentContext() && !Actions.getCurGenericLambda() &&
             Call->getReturnType()->isUndeducedType();
    }
    return DeclarationInfo.getContext() == DeclaratorContext::File &&
           DeclarationInfo.getDeclSpec().hasAutoTypeSpec() &&
           Actions.getTemplateDepth(getCurScope()) == 0 &&
           !DeclarationInfo.getInventedTemplateParameterList() &&
           ReturnTypeResolver(Written)->isUndeducedType();
  };
  // (The code completion skips the bodies.)
  if (getLangOpts().CPlusPlus && !PP.isCodeCompletionEnabled() &&
      IsReturnTypeOfBody() && isResultNamedInDefinition()) {
    LateParseFunctionContractSpecifierSeq(DeclarationInfo.LateParsedContracts);
    return;
  }

  // For an out-of-line member function declarator (e.g. `void B::u(...)`),
  // re-enter the declarator's qualified scope so that access checks (e.g.
  // friend access) performed while parsing the contract conditions see the
  // same context they would for a noexcept-specifier or trailing
  // requires-clause on the same declarator. See
  // Parser::ParseTrailingRequiresClause for the identical pattern. This must
  // be the outermost scope entered/exited here (declared first, so it is
  // destroyed last) to keep the parser's scope stack balanced with the
  // scopes pushed below.
  CXXScopeSpec &ContractSS = DeclarationInfo.getCXXScopeSpec();
  DeclaratorScopeObj ContractDeclScopeObj(*this, ContractSS);
  if (EnterScope && ContractSS.isValid() &&
      Actions.ShouldEnterDeclaratorScope(getCurScope(), ContractSS))
    ContractDeclScopeObj.EnterDeclaratorScope();

  std::optional<ParseScope> ParserScope;

  std::optional<Sema::CXXThisScopeRAII> ThisScope;

  if (EnterScope) {
    ParserScope.emplace(this, Scope::DeclScope | Scope::FunctionPrototypeScope |
                                  Scope::FunctionDeclarationScope);

    auto FTI = DeclarationInfo.getFunctionTypeInfo();

    for (unsigned i = 0; i != FTI.NumParams; ++i) {
      ParmVarDecl *Param = cast<ParmVarDecl>(FTI.Params[i].Param);
      Actions.ActOnReenterCXXMethodParameter(getCurScope(), Param);
    }
  }

  // [expr.prim.this]: 'this' shall not appear in the declaration of an
  // explicit object member function, and a name of a member cannot be used
  // without an object there either: leave the scope out, and the predicate is
  // diagnosed as it is in the function body, not accepted and then emitted
  // with no 'this' to load.
  if (!DeclarationInfo.isExplicitObjectMemberFunction())
    InitCXXThisScopeForDeclaratorIfRelevant(DeclarationInfo,
                                            DeclarationInfo.getDeclSpec(),
                                            ThisScope);
  bool IsInvalid = false;
  SourceLocation StartLoc = Tok.getLocation();

  SmallVector<ContractStmt *, 4> Contracts;
  while (true) {
    // Same completion check as above the loop, needed again for every
    // specifier after the first so a *genuine* code-completion token
    // arriving here isn't silently treated as "no more specifiers" by
    // isFunctionContractKeyword() below. Does not by itself fix completing
    // the second-or-later specifier in the common case -- see
    // isAtCodeCompletionPoint's doc comment.
    if (isAtCodeCompletionPoint(PP, Tok) && getLangOpts().Contracts) {
      cutOffParsing();
      Actions.CodeCompletion().CodeCompleteFunctionContractSpecifiers();
      break;
    }
    if (!isFunctionContractKeyword(Tok))
      break;
    bool IsInvalidTmp = false;
    StmtResult Contract =
        ParseFunctionContractSpecifierImpl(ReturnTypeResolver, EnterScope ? CSO_ParentContext : CSO_FunctionContext, IsInvalidTmp);
    IsInvalid |= IsInvalidTmp;
    if (Contract.isUsable())
      Contracts.push_back(cast<ContractStmt>(Contract.get()));
  }
  ContractSpecifierDecl *Seq = Actions.ActOnFinishContractSpecifierSequence(
      Contracts, StartLoc, IsInvalid);

  assert(DeclarationInfo.Contracts == nullptr && "Already have contracts?");

  DeclarationInfo.Contracts = Seq;
}

StmtResult Parser::ParseFunctionContractSpecifierImpl(
    llvm::function_ref<QualType(SourceRange &)> ReturnTypeResolver,
    ContractScopeOffset ScopeOffset, bool &IsInvalid) {
  assert(isAnyContractKeyword(Tok) && "Not a contract keyword?");
  ContractKind CK = getContractKeyword(Tok).value();
  assert((CK == ContractKind::Assert || ReturnTypeResolver) &&
         "Missing return type resolver for function contract sequence");
  assert((ScopeOffset == CSO_FunctionContext || CK != ContractKind::Assert) &&
         "Incorrect scope offset for contract assert");
  auto SetInvalidOnExit = llvm::make_scope_exit([&]() { IsInvalid = true; });

  const char *CKStr = getContractKeywordStr(CK);

  SourceLocation KeywordLoc = Tok.getLocation();
  ConsumeToken();

  ExprResult Control;
  bool InvalidControl = false;
  if (getLangOpts().CPlusPlus26 && Tok.is(tok::less)) {
    ConsumeToken();
    bool OldGreaterThanIsOperator = GreaterThanIsOperator;
    GreaterThanIsOperator = false;
    {
      // The id-expression names the control entity; it is not an evaluated
      // operand and must not leave a pending odr-use in the containing body.
      EnterExpressionEvaluationContext Unevaluated(
          Actions, Sema::ExpressionEvaluationContext::Unevaluated);
      Control = ParseCXXIdExpression();
    }
    GreaterThanIsOperator = OldGreaterThanIsOperator;
    InvalidControl = Control.isInvalid();
    if (ExpectAndConsume(tok::greater))
      return StmtError();
  }

  ParsedAttributes CXX11Attrs(AttrFactory);
  MaybeParseCXX11Attributes(CXX11Attrs);

  if (Tok.isNot(tok::l_paren)) {
    Diag(Tok, diag::err_expected_lparen_after) << CKStr;
    SkipUntil({tok::equal, tok::l_brace, tok::arrow, tok::kw_try, tok::comma,
               tok::l_paren},
              StopAtSemi | StopBeforeMatch);

    return StmtError();
  }

  BalancedDelimiterTracker T(*this, tok::l_paren);
  SourceLocation ExprLoc = Tok.getLocation();

  if (T.expectAndConsume(diag::err_expected_lparen_after, CKStr,
                         tok::r_paren)) {
    return StmtError();
  }

  ParseScope ContractScope(this, Scope::DeclScope | Scope::ContractAssertScope);
  EnterExpressionEvaluationContext EC(
      Actions, Sema::ExpressionEvaluationContext::PotentiallyEvaluated);

  ResultNameDecl *RND = nullptr;
  // [dcl.contract.res]: only a postcondition-specifier can have a
  // result-name-introducer. It is parsed in a precondition-specifier so that it
  // can be diagnosed there; an assertion-statement has no such grammar, so
  // 'contract_assert(r: x)' is an ordinary syntax error.
  if ((CK != ContractKind::Assert) && Tok.is(tok::identifier) &&
      (NextToken().is(tok::colon) ||
       (NextToken().is(tok::l_square) &&
        GetLookAheadToken(2).is(tok::l_square)))) {
    // Let this parse for non-post contracts. We'll diagnose it later.

    IdentifierInfo *Id = Tok.getIdentifierInfo();
    SourceLocation IdLoc = ConsumeToken();

    ParsedAttributes ResultAttrs(AttrFactory);
    MaybeParseCXX11Attributes(ResultAttrs);
    if (ExpectAndConsume(tok::colon))
      return StmtError();
    ExprLoc = Tok.getLocation();
    SourceRange ReturnTypeRange;
    QualType ReturnType = ReturnTypeResolver(ReturnTypeRange);

    RND = Actions.ActOnResultNameDeclarator(
        CK, getCurScope(), ReturnType, IdLoc, Id,
        getCurScope()->getFunctionPrototypeDepth(), ReturnTypeRange);

    if (!RND)
      return StmtError();

    Actions.ProcessDeclAttributeList(getCurScope(), RND, ResultAttrs);
    if (RND->isInvalidDecl())
      IsInvalid = true;
  }

  ExprResult Cond = [&]() {
    Sema::ContractScopeRAII ContractScope(Actions, CK, ScopeOffset, KeywordLoc);
    ExprResult CondResult = ParseConditionalExpression();
    if (CondResult.isInvalid())
      return CondResult;
    return Actions.ActOnContractAssertCondition(CondResult.get());
  }();
  SourceLocation EndLoc = Tok.getLocation();

  T.consumeClose();

  if (Cond.isInvalid()) {
    Cond =
        Actions.CreateRecoveryExpr(ExprLoc, EndLoc, {}, Actions.Context.BoolTy);
  } else {
    SetInvalidOnExit.release();
  }

  StmtResult Res =
      Actions.ActOnContractAssert(CK, KeywordLoc, Cond.get(), RND,
                                  InvalidControl ? nullptr : Control.get(),
                                  CXX11Attrs, T.getCloseLocation());
  if (Res.isInvalid())
    IsInvalid = true;
  return Res;
}

bool Parser::isResultNamedInDefinition() {
  RevertingTentativeParsingAction PA(*this);
  bool HasResultName = false;
  while (isFunctionContractKeyword(Tok)) {
    ConsumeToken();
    // (The control object and the attributes are before the parenthesis.)
    if (!SkipUntil(tok::l_paren, StopAtSemi))
      return false;
    HasResultName |=
        Tok.is(tok::identifier) && (NextToken().is(tok::colon) ||
                                    (NextToken().is(tok::l_square) &&
                                     GetLookAheadToken(2).is(tok::l_square)));
    if (!SkipUntil(tok::r_paren, StopAtSemi))
      return false;
  }
  while (HasResultName && Tok.is(tok::kw___attribute)) {
    ConsumeToken();
    if (Tok.isNot(tok::l_paren))
      return false;
    ConsumeParen();
    if (!SkipUntil(tok::r_paren, StopAtSemi))
      return false;
  }
  return HasResultName && Tok.isOneOf(tok::l_brace, tok::kw_try);
}

void Parser::ParseContractsAfterBody(CachedTokens &Toks, FunctionDecl *FD,
                                     Stmt *Body) {
  Actions.deduceReturnTypeOfBody(FD, Body);
  // (What the type is not deduced for was diagnosed.)
  // After an error in the body, 'void' can be what is left of a type that was
  // not deduced.
  if (FD->isInvalidDecl() || FD->getReturnType()->isUndeducedType() ||
      (FD->getReturnType()->isVoidType() &&
       Actions.getCurFunction()->hasUnrecoverableErrorOccurred())) {
    Toks.clear();
    return;
  }

  // The scopes of the body are left: only the parameters, and what the function
  // is a member of, are found by their names.
  ParseScope PrototypeScope(this, Scope::DeclScope |
                                      Scope::FunctionPrototypeScope |
                                      Scope::FunctionDeclarationScope);
  getCurScope()->setEntity(FD);
  for (ParmVarDecl *Param : FD->parameters())
    Actions.ActOnReenterCXXMethodParameter(getCurScope(), Param);

  // The token after the body has been lexed. If it begins a module directive,
  // it is a keyword that the preprocessor made of an identifier: it would not
  // be one when it is lexed again.
  Token Next = Tok;
  bool IsInImport = PP.suspendModuleImport();
  ParseLexedFunctionContracts(Toks, FD);
  if (Next.isOneOf(tok::kw_import, tok::kw_module))
    Tok = Next;
  if (IsInImport)
    PP.resumeModuleImport();

  if (FunctionDecl *Previous = FD->getPreviousDecl())
    Actions.CheckEquivalentContractSequence(Previous, FD);
  Actions.ActOnContractsOnFinishFunctionDecl(FD, /*IsDefinition=*/true);
}

void Parser::ParseLexedFunctionContracts(CachedTokens &ContractToks, Decl *FD) {
  // Add the 'stop' token.
  Token LastContractToken = ContractToks.back();
  Token ContractEnd;
  ContractEnd.startToken();
  ContractEnd.setKind(tok::eof);
  ContractEnd.setLocation(LastContractToken.getEndLoc());
  ContractEnd.setEofData(FD);
  ContractToks.push_back(ContractEnd);

  // Parse the contracts from their saved token stream.
  ContractToks.push_back(Tok); // So that the current token doesn't get lost
  PP.EnterTokenStream(ContractToks, true, /*IsReinject*/ true);

  // Consume the previously-pushed token.
  ConsumeAnyToken();

  FunctionDecl *Function = FD->getAsFunction();

  // DeclScope as for a function body: an error in the predicate can still
  // declare a label there (see ParseLexedMethodDeclaration).
  ParseScope FnScope(this, Scope::FnScope | Scope::DeclScope);
  std::optional<Sema::ContextRAII> FnContext;
  std::optional<Sema::FunctionScopeRAII> PopFnContext;
  std::optional<Sema::CXXThisScopeRAII> ThisScope;
  // The contracts of a lambda are parsed in the scope of the lambda, which has
  // its captures.
  if (!isLambdaCallOperator(Function)) {
    FnContext.emplace(Actions, Function, /*NewThisContext=*/true);
    PopFnContext.emplace(Actions);
    Actions.PushFunctionScope();

    // C++11 [expr.prim.general]p3:
    //   If a declaration declares a member function or member function
    //   template of a class X, the expression this is a prvalue of type
    //   "pointer to cv-qualifier-seq X" between the optional cv-qualifer-seq
    //   and the end of the function-definition, member-declarator, or
    //   declarator.
    // Only a member function with an implicit object parameter has 'this': not
    // a static one, nor one with an explicit object parameter.
    auto *Method = dyn_cast<CXXMethodDecl>(Function);
    ThisScope.emplace(Actions, Method ? Method->getParent() : nullptr,
                      Method ? Method->getMethodQualifiers() : Qualifiers{},
                      Method && Method->isImplicitObjectMemberFunction() &&
                          getLangOpts().CPlusPlus11);
  }

  SmallVector<ContractStmt *> Contracts;
  assert(isFunctionContractKeyword(Tok));

  SourceLocation StartLoc = Tok.getLocation();

  auto ReturnTypeResolver = [&](SourceRange &Written) {
    Written = Function->getReturnTypeSourceRange();
    return Function->getReturnType();
  };
  bool IsInvalid = false;
  while (isFunctionContractKeyword(Tok)) {
    assert(Actions.CurContext == Function);
    bool IsInvalidTmp = false;
    StmtResult Contract =
        ParseFunctionContractSpecifierImpl(ReturnTypeResolver, CSO_FunctionContext, IsInvalidTmp);
    if (Contract.isUsable())
      Contracts.push_back(cast<ContractStmt>(Contract.get()));
    IsInvalid |= IsInvalidTmp;
  }
  ContractSpecifierDecl *Seq = Actions.ActOnFinishContractSpecifierSequence(
      Contracts, StartLoc, IsInvalid);
  Function->setContracts(Seq);

  // There could be leftover tokens (e.g. because of an error).
  // Skip through until we reach the original token position.
  while (Tok.isNot(tok::eof))
    ConsumeAnyToken();

  // Clean up the remaining EOF token.
  if (Tok.is(tok::eof) && Tok.getEofData() == FD)
    ConsumeAnyToken();

  ContractToks.clear();
}
