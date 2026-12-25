// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A pattern is `[ decomposition-pattern-list ]` or a declaration pattern
// (P2688R6 5.1); a declaration pattern admits a structured binding
// declaration, which names its bindings and has `auto` as its type (P2688R6
// 6.3, [dcl.pre]: each decl-specifier of a structured binding declaration is
// auto, constexpr, constinit, static, thread_local or a cv-qualifier). A type
// before a bracketed list is neither: `case P [auto a, auto b]` is ill-formed.
// It is the state an editor passes through while a structured pattern is
// typed, and it used to abort the compiler: the declarator of a declaration
// pattern may omit its identifier, and the recovery for brackets that are not
// a binding list assumes a declarator-id follows them ("Declarator cannot omit
// identifier"). The brackets are an array declarator there, as in a type-id.
// Each form is in its own function so that a regression names the form that
// broke.

struct P { int x; int y; };
struct Q { P inner; int other; };

void in_a_condition(P p) {
  if (case P [auto a, auto b] = p) {} // expected-error 1+ {{}} expected-note 0+ {{}}
}

int in_a_match_arm(P p) {
  return match (p) {
    case P [auto a, auto b] => 1; // expected-error 1+ {{}} expected-note 0+ {{}}
    case _ => 0;
  };
}

void with_literals(P p) {
  if (case P [1, 2] = p) {} // expected-error 1+ {{}} expected-note 0+ {{}}
}

void auto_with_declaration_patterns(P p) {
  if (case auto [auto a, auto b] = p) {} // expected-error 1+ {{}} expected-note 0+ {{}}
}

void reference_type(P p) {
  if (case P& [auto a, auto b] = p) {} // expected-error 1+ {{}} expected-note 0+ {{}}
}

void const_type(P p) {
  if (case const P [1] = p) {} // expected-error 1+ {{}} expected-note 0+ {{}}
}

int nested_in_a_decomposition(Q q) {
  return match (q) {
    case [P [auto a, auto b], _] => 1; // expected-error 1+ {{}} expected-note 0+ {{}}
    case _ => 0;
  };
}

// The forms that are valid, and that must stay so.
int valid_forms(P p) {
  if (case auto [a, b] = p)
    return a + b;
  if (case [auto a, auto b] = p)
    return a + b;
  if (case P q = p)
    return q.x;
  return match (p) {
    case auto [a, b] => a + b;
  };
}
