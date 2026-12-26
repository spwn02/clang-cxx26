// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A lambda in the handler of a match, or in the body of a do-expression, that
// captures a variable of the match or of the body, where the match or the
// do-expression is in a declarator, a requires-clause, a noexcept-specifier or
// the definition of an alias template: the body is not in a function that the
// lambda is in, and the lambda is not a lambda of the template.

// A function template, where the match is in the trailing return type.
template <class T> auto trailing_amp(T t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [&]() { return x + 1; }();
  case _ => 0;
}) { return 1; }
template <class T> auto trailing_eq(T t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [=]() { return x + 1; }();
  case _ => 0;
}) { return 1; }
template <class T> auto trailing_value(T t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [x]() { return x + 1; }();
  case _ => 0;
}) { return 1; }
template <class T> auto trailing_reference(T t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [&x]() { return x + 1; }();
  case _ => 0;
}) { return 1; }
template <class T> auto trailing_none(T t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [] { return 3; }();
  case _ => 0;
}) { return 1; }
template <class T> auto trailing_do_amp(T t) -> decltype(do {
  int x = 1;
  do_return [&]() { return x + 1; }();
}) { return 1; }
template <class T> auto trailing_do_value(T t) -> decltype(do {
  int x = 1;
  do_return [x]() { return x + 1; }();
}) { return 1; }
int use_trailing() {
  return trailing_amp(1) + trailing_eq(1) + trailing_value(1) + trailing_reference(1) +
         trailing_none(1) + trailing_do_amp(1) + trailing_do_value(1);
}

// A function that is not a template.
auto plain_trailing(int t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [&]() { return x + 1; }();
}) { return 1; }

// The type of a variable template.
template <class T> decltype(match (T()) {
  case 0 => 0;
  case int x => [&]() { return x + 1; }();
}) variable_amp = 1;
template <class T> decltype(match (T()) {
  case 0 => 0;
  case int x => [x]() { return x + 1; }();
}) variable_value = 1;
template <class T> decltype(do {
  int x = 1;
  do_return [&]() { return x + 1; }();
}) variable_do = 1;
int use_variables() { return variable_amp<int> + variable_value<int> + variable_do<int>; }

// An alias template.
template <class T> using AliasAmp = decltype(match (T()) {
  case 0 => 0;
  case int x => [&]() { return x + 1; }();
});
template <class T> using AliasValue = decltype(match (T()) {
  case 0 => 0;
  case int x => [x]() { return x + 1; }();
});
template <class T> using AliasDo = decltype(do {
  int x = 1;
  do_return [&]() { return x + 1; }();
});
AliasAmp<int> alias_amp = 1;
AliasValue<int> alias_value = 1;
AliasDo<int> alias_do = 1;

// A requires-clause, a requires-expression and a concept.
template <class T>
  requires (match (T()) {
    case 0 => true;
    case int x => [&]() { return x == 0; }();
  })
int clause_amp(T) { return 1; }
template <class T>
  requires (match (T()) {
    case 0 => true;
    case int x => [x]() { return x == 0; }();
  })
int clause_value(T) { return 1; }
template <class T>
  requires (do { int x = 0; do_return [&]() { return x == 0; }(); })
int clause_do(T) { return 1; }
template <class T> concept ConceptAmp = requires {
  requires match (T()) {
    case 0 => true;
    case int x => [&]() { return x == 0; }();
  };
};
static_assert(ConceptAmp<int>);
int use_clauses() { return clause_amp(0) + clause_value(0) + clause_do(0); }

// A noexcept-specifier.
template <class T> int noexcept_amp(T) noexcept(match (T()) {
  case 0 => true;
  case int x => [&]() { return x == 0; }();
}) { return 1; }
template <class T> int noexcept_value(T) noexcept(match (T()) {
  case 0 => true;
  case int x => [x]() { return x == 0; }();
}) { return 1; }
template <class T> int noexcept_do(T) noexcept(do { int x = 0; do_return [&]() { return x == 0; }(); }) {
  return 1;
}
int use_noexcept() { return noexcept_amp(0) + noexcept_value(0) + noexcept_do(0); }

// A lambda that does not capture what it refers to is wrong in these places as
// it is in a function.
template <class T> auto trailing_none_refers(T t) -> decltype(match (t) {
  case 0 => 0;
  case int x => [] { return x; }(); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note {{'x' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 'x' by}} expected-note 2 {{default capture by}}
  case _ => 0;
}) { return 1; }
template <class T> auto trailing_do_none_refers(T t) -> decltype(do {
  int x = 1;
  do_return [] { return x; }(); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} expected-note@-1 {{'x' declared here}} expected-note {{lambda expression begins here}} expected-note 2 {{capture 'x' by}} expected-note 2 {{default capture by}}
}) { return 1; }

// A lambda that is not in a match or a do-expression is as it was: it is not a
// local lambda, and has no capture-default.
template <class T> auto not_local(T) -> decltype([&] { return 1; }()) { return 1; } // expected-error {{non-local lambda expression cannot have a capture-default}}
