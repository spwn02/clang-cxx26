//===- Nodes.cpp ----------------------------------------------*- C++ -*-=====//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#include "clang/Tooling/Syntax/Nodes.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

raw_ostream &syntax::operator<<(raw_ostream &OS, NodeKind K) {
  switch (K) {
#define CONCRETE_NODE(Kind, Parent)                                            \
  case NodeKind::Kind:                                                         \
    return OS << #Kind;
#include "clang/Tooling/Syntax/Nodes.inc"
  }
  llvm_unreachable("unknown node kind");
}

raw_ostream &syntax::operator<<(raw_ostream &OS, NodeRole R) {
  switch (R) {
  case syntax::NodeRole::Detached:
    return OS << "Detached";
  case syntax::NodeRole::Unknown:
    return OS << "Unknown";
  case syntax::NodeRole::OpenParen:
    return OS << "OpenParen";
  case syntax::NodeRole::CloseParen:
    return OS << "CloseParen";
  case syntax::NodeRole::IntroducerKeyword:
    return OS << "IntroducerKeyword";
  case syntax::NodeRole::LiteralToken:
    return OS << "LiteralToken";
  case syntax::NodeRole::ArrowToken:
    return OS << "ArrowToken";
  case syntax::NodeRole::ExternKeyword:
    return OS << "ExternKeyword";
  case syntax::NodeRole::TemplateKeyword:
    return OS << "TemplateKeyword";
  case syntax::NodeRole::BodyStatement:
    return OS << "BodyStatement";
  case syntax::NodeRole::ListElement:
    return OS << "ListElement";
  case syntax::NodeRole::ListDelimiter:
    return OS << "ListDelimiter";
  case syntax::NodeRole::CaseValue:
    return OS << "CaseValue";
  case syntax::NodeRole::ReturnValue:
    return OS << "ReturnValue";
  case syntax::NodeRole::ThenStatement:
    return OS << "ThenStatement";
  case syntax::NodeRole::ElseKeyword:
    return OS << "ElseKeyword";
  case syntax::NodeRole::ElseStatement:
    return OS << "ElseStatement";
  case syntax::NodeRole::OperatorToken:
    return OS << "OperatorToken";
  case syntax::NodeRole::Operand:
    return OS << "Operand";
  case syntax::NodeRole::LeftHandSide:
    return OS << "LeftHandSide";
  case syntax::NodeRole::RightHandSide:
    return OS << "RightHandSide";
  case syntax::NodeRole::Expression:
    return OS << "Expression";
  case syntax::NodeRole::Statement:
    return OS << "Statement";
  case syntax::NodeRole::Condition:
    return OS << "Condition";
  case syntax::NodeRole::Message:
    return OS << "Message";
  case syntax::NodeRole::Declarator:
    return OS << "Declarator";
  case syntax::NodeRole::Declaration:
    return OS << "Declaration";
  case syntax::NodeRole::Size:
    return OS << "Size";
  case syntax::NodeRole::Parameters:
    return OS << "Parameters";
  case syntax::NodeRole::TrailingReturn:
    return OS << "TrailingReturn";
  case syntax::NodeRole::UnqualifiedId:
    return OS << "UnqualifiedId";
  case syntax::NodeRole::Qualifier:
    return OS << "Qualifier";
  case syntax::NodeRole::SubExpression:
    return OS << "SubExpression";
  case syntax::NodeRole::Object:
    return OS << "Object";
  case syntax::NodeRole::AccessToken:
    return OS << "AccessToken";
  case syntax::NodeRole::Member:
    return OS << "Member";
  case syntax::NodeRole::Callee:
    return OS << "Callee";
  case syntax::NodeRole::Arguments:
    return OS << "Arguments";
  case syntax::NodeRole::Declarators:
    return OS << "Declarators";
  case syntax::NodeRole::Wildcard:
    return OS << "Wildcard";
  case syntax::NodeRole::Pattern:
    return OS << "Pattern";
  case syntax::NodeRole::Alternatives:
    return OS << "Alternatives";
  case syntax::NodeRole::Elements:
    return OS << "Elements";
  case syntax::NodeRole::Guard:
    return OS << "Guard";
  case syntax::NodeRole::Subject:
    return OS << "Subject";
  case syntax::NodeRole::Subjects:
    return OS << "Subjects";
  case syntax::NodeRole::Bindings:
    return OS << "Bindings";
  case syntax::NodeRole::BindingName:
    return OS << "BindingName";
  case syntax::NodeRole::ContractSpecifier:
    return OS << "ContractSpecifier";
  case syntax::NodeRole::AssertionControl:
    return OS << "AssertionControl";
  case syntax::NodeRole::ResultName:
    return OS << "ResultName";
  case syntax::NodeRole::OpenAngle:
    return OS << "OpenAngle";
  case syntax::NodeRole::CloseAngle:
    return OS << "CloseAngle";
  case syntax::NodeRole::Colon:
    return OS << "Colon";
  case syntax::NodeRole::Case:
    return OS << "Case";
  case syntax::NodeRole::CaseKeyword:
    return OS << "CaseKeyword";
  case syntax::NodeRole::EqualSign:
    return OS << "EqualSign";
  case syntax::NodeRole::ConstexprKeyword:
    return OS << "ConstexprKeyword";
  case syntax::NodeRole::ResultType:
    return OS << "ResultType";
  case syntax::NodeRole::NotReturnKeyword:
    return OS << "NotReturnKeyword";
  }
  llvm_unreachable("invalid role");
}

// We could have an interator in list to not pay memory costs of temporary
// vector
std::vector<syntax::NameSpecifier *>
syntax::NestedNameSpecifier::getSpecifiers() {
  auto SpecifiersAsNodes = getElementsAsNodes();
  std::vector<syntax::NameSpecifier *> Children;
  for (const auto &Element : SpecifiersAsNodes) {
    Children.push_back(llvm::cast<syntax::NameSpecifier>(Element));
  }
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::NameSpecifier>>
syntax::NestedNameSpecifier::getSpecifiersAndDoubleColons() {
  auto SpecifiersAsNodesAndDoubleColons = getElementsAsNodesAndDelimiters();
  std::vector<syntax::List::ElementAndDelimiter<syntax::NameSpecifier>>
      Children;
  for (const auto &SpecifierAndDoubleColon : SpecifiersAsNodesAndDoubleColons) {
    Children.push_back(
        {llvm::cast<syntax::NameSpecifier>(SpecifierAndDoubleColon.element),
         SpecifierAndDoubleColon.delimiter});
  }
  return Children;
}

std::vector<syntax::Expression *> syntax::CallArguments::getArguments() {
  auto ArgumentsAsNodes = getElementsAsNodes();
  std::vector<syntax::Expression *> Children;
  for (const auto &ArgumentAsNode : ArgumentsAsNodes) {
    Children.push_back(llvm::cast<syntax::Expression>(ArgumentAsNode));
  }
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::Expression>>
syntax::CallArguments::getArgumentsAndCommas() {
  auto ArgumentsAsNodesAndCommas = getElementsAsNodesAndDelimiters();
  std::vector<syntax::List::ElementAndDelimiter<syntax::Expression>> Children;
  for (const auto &ArgumentAsNodeAndComma : ArgumentsAsNodesAndCommas) {
    Children.push_back(
        {llvm::cast<syntax::Expression>(ArgumentAsNodeAndComma.element),
         ArgumentAsNodeAndComma.delimiter});
  }
  return Children;
}

std::vector<syntax::SimpleDeclaration *>
syntax::ParameterDeclarationList::getParameterDeclarations() {
  auto ParametersAsNodes = getElementsAsNodes();
  std::vector<syntax::SimpleDeclaration *> Children;
  for (const auto &ParameterAsNode : ParametersAsNodes) {
    Children.push_back(llvm::cast<syntax::SimpleDeclaration>(ParameterAsNode));
  }
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::SimpleDeclaration>>
syntax::ParameterDeclarationList::getParametersAndCommas() {
  auto ParametersAsNodesAndCommas = getElementsAsNodesAndDelimiters();
  std::vector<syntax::List::ElementAndDelimiter<syntax::SimpleDeclaration>>
      Children;
  for (const auto &ParameterAsNodeAndComma : ParametersAsNodesAndCommas) {
    Children.push_back(
        {llvm::cast<syntax::SimpleDeclaration>(ParameterAsNodeAndComma.element),
         ParameterAsNodeAndComma.delimiter});
  }
  return Children;
}

std::vector<syntax::SimpleDeclarator *>
syntax::DeclaratorList::getDeclarators() {
  auto DeclaratorsAsNodes = getElementsAsNodes();
  std::vector<syntax::SimpleDeclarator *> Children;
  for (const auto &DeclaratorAsNode : DeclaratorsAsNodes) {
    Children.push_back(llvm::cast<syntax::SimpleDeclarator>(DeclaratorAsNode));
  }
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::SimpleDeclarator>>
syntax::DeclaratorList::getDeclaratorsAndCommas() {
  auto DeclaratorsAsNodesAndCommas = getElementsAsNodesAndDelimiters();
  std::vector<syntax::List::ElementAndDelimiter<syntax::SimpleDeclarator>>
      Children;
  for (const auto &DeclaratorAsNodeAndComma : DeclaratorsAsNodesAndCommas) {
    Children.push_back(
        {llvm::cast<syntax::SimpleDeclarator>(DeclaratorAsNodeAndComma.element),
         DeclaratorAsNodeAndComma.delimiter});
  }
  return Children;
}

syntax::Expression *syntax::BinaryOperatorExpression::getLhs() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::LeftHandSide));
}

syntax::Leaf *syntax::UnaryOperatorExpression::getOperatorToken() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OperatorToken));
}

syntax::Expression *syntax::UnaryOperatorExpression::getOperand() {
  return cast_or_null<syntax::Expression>(findChild(syntax::NodeRole::Operand));
}

syntax::Leaf *syntax::BinaryOperatorExpression::getOperatorToken() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OperatorToken));
}

syntax::Expression *syntax::BinaryOperatorExpression::getRhs() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::RightHandSide));
}

syntax::Leaf *syntax::SwitchStatement::getSwitchKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Statement *syntax::SwitchStatement::getBody() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::BodyStatement));
}

syntax::Leaf *syntax::CaseStatement::getCaseKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Expression *syntax::CaseStatement::getCaseValue() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::CaseValue));
}

syntax::Statement *syntax::CaseStatement::getBody() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::BodyStatement));
}

syntax::Leaf *syntax::DefaultStatement::getDefaultKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Statement *syntax::DefaultStatement::getBody() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::BodyStatement));
}

syntax::Leaf *syntax::IfStatement::getIfKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Statement *syntax::IfStatement::getThenStatement() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::ThenStatement));
}

syntax::Leaf *syntax::IfStatement::getElseKeyword() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::ElseKeyword));
}

syntax::Statement *syntax::IfStatement::getElseStatement() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::ElseStatement));
}

syntax::Leaf *syntax::ForStatement::getForKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Statement *syntax::ForStatement::getBody() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::BodyStatement));
}

syntax::Leaf *syntax::WhileStatement::getWhileKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Statement *syntax::WhileStatement::getBody() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::BodyStatement));
}

syntax::Leaf *syntax::ContinueStatement::getContinueKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Leaf *syntax::BreakStatement::getBreakKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Leaf *syntax::ReturnStatement::getReturnKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Expression *syntax::ReturnStatement::getReturnValue() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::ReturnValue));
}

syntax::Leaf *syntax::ContractAssertStatement::getContractAssertKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Leaf *syntax::ContractAssertStatement::getOpenAngle() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenAngle));
}

syntax::Expression *syntax::ContractAssertStatement::getAssertionControl() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::AssertionControl));
}

syntax::Leaf *syntax::ContractAssertStatement::getCloseAngle() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseAngle));
}

syntax::Leaf *syntax::ContractAssertStatement::getOpenParen() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

syntax::Expression *syntax::ContractAssertStatement::getCondition() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::Condition));
}

syntax::Leaf *syntax::ContractAssertStatement::getCloseParen() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

syntax::Leaf *syntax::DoReturnStatement::getDoReturnKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Expression *syntax::DoReturnStatement::getReturnValue() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::ReturnValue));
}

std::vector<syntax::Pattern *> syntax::PatternAlternatives::getAlternatives() {
  std::vector<syntax::Pattern *> Children;
  for (Node *N : getElementsAsNodes())
    Children.push_back(llvm::cast<syntax::Pattern>(N));
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::Pattern>>
syntax::PatternAlternatives::getAlternativesAndOperators() {
  std::vector<syntax::List::ElementAndDelimiter<syntax::Pattern>> Children;
  for (const auto &E : getElementsAsNodesAndDelimiters())
    Children.push_back({llvm::cast<syntax::Pattern>(E.element), E.delimiter});
  return Children;
}

std::vector<syntax::Pattern *> syntax::PatternElements::getElements() {
  std::vector<syntax::Pattern *> Children;
  for (Node *N : getElementsAsNodes())
    Children.push_back(llvm::cast<syntax::Pattern>(N));
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::Pattern>>
syntax::PatternElements::getElementsAndCommas() {
  std::vector<syntax::List::ElementAndDelimiter<syntax::Pattern>> Children;
  for (const auto &E : getElementsAsNodesAndDelimiters())
    Children.push_back({llvm::cast<syntax::Pattern>(E.element), E.delimiter});
  return Children;
}

syntax::Leaf *syntax::AlternativePattern::getOpenBrace() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

syntax::Pattern *syntax::AlternativePattern::getPattern() {
  return cast_or_null<syntax::Pattern>(findChild(syntax::NodeRole::Pattern));
}

syntax::Leaf *syntax::AlternativePattern::getCloseBrace() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

syntax::Leaf *syntax::MatchGuard::getIfKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Leaf *syntax::MatchCase::getCaseKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Pattern *syntax::MatchCase::getPattern() {
  return cast_or_null<syntax::Pattern>(findChild(syntax::NodeRole::Pattern));
}

syntax::MatchGuard *syntax::MatchCase::getGuard() {
  return cast_or_null<syntax::MatchGuard>(findChild(syntax::NodeRole::Guard));
}

syntax::Leaf *syntax::MatchCase::getArrow() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::ArrowToken));
}

syntax::Statement *syntax::MatchCase::getHandler() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::Statement));
}

static syntax::MatchSubjects *matchSubjectList(syntax::Tree *T) {
  return llvm::cast_or_null<syntax::MatchSubjects>(
      T->findChild(syntax::NodeRole::Subjects));
}

static std::vector<syntax::Expression *> matchSubjects(syntax::Tree *T) {
  if (syntax::MatchSubjects *List = matchSubjectList(T))
    return List->getSubjects();
  return {};
}

std::vector<syntax::Expression *> syntax::MatchSubjects::getSubjects() {
  std::vector<syntax::Expression *> Children;
  for (Node *N : getElementsAsNodes())
    Children.push_back(llvm::cast<syntax::Expression>(N));
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::Expression>>
syntax::MatchSubjects::getSubjectsAndCommas() {
  std::vector<syntax::List::ElementAndDelimiter<syntax::Expression>> Children;
  for (const auto &E : getElementsAsNodesAndDelimiters())
    Children.push_back({llvm::cast<syntax::Expression>(E.element), E.delimiter});
  return Children;
}

static std::vector<syntax::MatchCase *> matchCases(syntax::Tree *T) {
  std::vector<syntax::MatchCase *> Cases;
  for (syntax::Node &C : T->getChildren())
    if (C.getRole() == syntax::NodeRole::Case)
      Cases.push_back(llvm::cast<syntax::MatchCase>(&C));
  return Cases;
}

syntax::Leaf *syntax::MatchSelectionExpression::getMatchKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::MatchSubjects *syntax::MatchSelectionExpression::getSubjectList() {
  return matchSubjectList(this);
}

std::vector<syntax::Expression *>
syntax::MatchSelectionExpression::getSubjects() {
  return matchSubjects(this);
}

std::vector<syntax::MatchCase *> syntax::MatchSelectionExpression::getCases() {
  return matchCases(this);
}

syntax::Leaf *syntax::MatchSelectionStatement::getMatchKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::MatchSubjects *syntax::MatchSelectionStatement::getSubjectList() {
  return matchSubjectList(this);
}

std::vector<syntax::Expression *>
syntax::MatchSelectionStatement::getSubjects() {
  return matchSubjects(this);
}

std::vector<syntax::MatchCase *> syntax::MatchSelectionStatement::getCases() {
  return matchCases(this);
}

syntax::Leaf *syntax::MatchTestExpression::getMatchKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::MatchSubjects *syntax::MatchTestExpression::getSubjectList() {
  return matchSubjectList(this);
}

std::vector<syntax::Expression *> syntax::MatchTestExpression::getSubjects() {
  return matchSubjects(this);
}

syntax::Pattern *syntax::MatchTestExpression::getPattern() {
  return cast_or_null<syntax::Pattern>(findChild(syntax::NodeRole::Pattern));
}

syntax::Leaf *syntax::PatternCondition::getCaseKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Pattern *syntax::PatternCondition::getPattern() {
  return cast_or_null<syntax::Pattern>(findChild(syntax::NodeRole::Pattern));
}

syntax::Expression *syntax::PatternCondition::getSubject() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::Subject));
}

syntax::Leaf *syntax::RangeBasedForStatement::getForKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Statement *syntax::RangeBasedForStatement::getBody() {
  return cast_or_null<syntax::Statement>(
      findChild(syntax::NodeRole::BodyStatement));
}

syntax::Expression *syntax::ExpressionStatement::getExpression() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::Expression));
}

syntax::Leaf *syntax::CompoundStatement::getLbrace() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

std::vector<syntax::Statement *> syntax::CompoundStatement::getStatements() {
  std::vector<syntax::Statement *> Children;
  for (auto *C = getFirstChild(); C; C = C->getNextSibling()) {
    assert(C->getRole() == syntax::NodeRole::Statement);
    Children.push_back(cast<syntax::Statement>(C));
  }
  return Children;
}

syntax::Leaf *syntax::CompoundStatement::getRbrace() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

syntax::Expression *syntax::StaticAssertDeclaration::getCondition() {
  return cast_or_null<syntax::Expression>(
      findChild(syntax::NodeRole::Condition));
}

syntax::Expression *syntax::StaticAssertDeclaration::getMessage() {
  return cast_or_null<syntax::Expression>(findChild(syntax::NodeRole::Message));
}

std::vector<syntax::SimpleDeclarator *>
syntax::SimpleDeclaration::getDeclarators() {
  std::vector<syntax::SimpleDeclarator *> Children;
  for (auto *C = getFirstChild(); C; C = C->getNextSibling()) {
    if (C->getRole() == syntax::NodeRole::Declarator)
      Children.push_back(cast<syntax::SimpleDeclarator>(C));
  }
  return Children;
}

syntax::Leaf *syntax::TemplateDeclaration::getTemplateKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Declaration *syntax::TemplateDeclaration::getDeclaration() {
  return cast_or_null<syntax::Declaration>(
      findChild(syntax::NodeRole::Declaration));
}

syntax::Leaf *syntax::ExplicitTemplateInstantiation::getTemplateKeyword() {
  return cast_or_null<syntax::Leaf>(
      findChild(syntax::NodeRole::IntroducerKeyword));
}

syntax::Leaf *syntax::ExplicitTemplateInstantiation::getExternKeyword() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::ExternKeyword));
}

syntax::Declaration *syntax::ExplicitTemplateInstantiation::getDeclaration() {
  return cast_or_null<syntax::Declaration>(
      findChild(syntax::NodeRole::Declaration));
}

syntax::StructuredBindingGroup *
syntax::StructuredBindingDeclarator::getBindings() {
  return cast_or_null<syntax::StructuredBindingGroup>(
      findChild(syntax::NodeRole::Bindings));
}

syntax::Leaf *syntax::StructuredBindingGroup::getOpenSquare() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

syntax::StructuredBindingList *syntax::StructuredBindingGroup::getBindingList() {
  return cast_or_null<syntax::StructuredBindingList>(
      findChild(syntax::NodeRole::Elements));
}

syntax::Leaf *syntax::StructuredBindingGroup::getCloseSquare() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

std::vector<syntax::Tree *> syntax::StructuredBindingList::getBindings() {
  std::vector<syntax::Tree *> Children;
  for (Node *N : getElementsAsNodes())
    Children.push_back(llvm::cast<syntax::Tree>(N));
  return Children;
}

std::vector<syntax::List::ElementAndDelimiter<syntax::Tree>>
syntax::StructuredBindingList::getBindingsAndCommas() {
  std::vector<syntax::List::ElementAndDelimiter<syntax::Tree>> Children;
  for (const auto &E : getElementsAsNodesAndDelimiters())
    Children.push_back({llvm::cast<syntax::Tree>(E.element), E.delimiter});
  return Children;
}

syntax::Leaf *syntax::StructuredBinding::getName() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::BindingName));
}

syntax::Leaf *syntax::ParenDeclarator::getLparen() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

syntax::Leaf *syntax::ParenDeclarator::getRparen() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

syntax::Leaf *syntax::ArraySubscript::getLbracket() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

syntax::Expression *syntax::ArraySubscript::getSize() {
  return cast_or_null<syntax::Expression>(findChild(syntax::NodeRole::Size));
}

syntax::Leaf *syntax::ArraySubscript::getRbracket() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

syntax::Leaf *syntax::TrailingReturnType::getArrowToken() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::ArrowToken));
}

syntax::SimpleDeclarator *syntax::TrailingReturnType::getDeclarator() {
  return cast_or_null<syntax::SimpleDeclarator>(
      findChild(syntax::NodeRole::Declarator));
}

syntax::Leaf *syntax::ParametersAndQualifiers::getLparen() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::OpenParen));
}

syntax::ParameterDeclarationList *
syntax::ParametersAndQualifiers::getParameters() {
  return cast_or_null<syntax::ParameterDeclarationList>(
      findChild(syntax::NodeRole::Parameters));
}

syntax::Leaf *syntax::ParametersAndQualifiers::getRparen() {
  return cast_or_null<syntax::Leaf>(findChild(syntax::NodeRole::CloseParen));
}

syntax::TrailingReturnType *
syntax::ParametersAndQualifiers::getTrailingReturn() {
  return cast_or_null<syntax::TrailingReturnType>(
      findChild(syntax::NodeRole::TrailingReturn));
}

#define NODE(Kind, Parent)                                                     \
  static_assert(sizeof(syntax::Kind) > 0, "Missing Node subclass definition");
#include "clang/Tooling/Syntax/Nodes.inc"
