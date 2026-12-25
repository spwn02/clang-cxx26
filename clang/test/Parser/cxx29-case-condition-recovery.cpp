// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A condition that declares a variable through a case pattern registers it as
// having its initializer parsed. A condition that is left unfinished, as it is
// while it is being typed, or whose pattern or subject is rejected, used to
// leave it registered, and the end of the translation unit asserted ("Didn't
// unmark var as having its initializer parsed"). The assertion names no
// function, so each form is in its own function to keep the test readable when
// a form regresses: comment out the others to find it.

struct P { int x; int y; };

void if_without_equal(int x) {
  if (case auto t) { // expected-error {{expected '=' after pattern}}
  }
}

void if_designator_without_equal(P p) {
  if (case {.x : auto t}) { // expected-error {{expected '=' after pattern}}
  }
}

void if_structured_without_equal(int x) {
  if (case [auto a, auto b]) { // expected-error {{expected '=' after pattern}}
  }
}

void while_without_equal(int x) {
  while (case auto t) { // expected-error {{expected '=' after pattern}}
  }
}

void for_without_equal(int x) {
  for (case auto t) { // expected-error {{expected '=' after pattern}}
  }
}

void switch_without_equal(int x) {
  switch (case auto t) { // expected-error {{expected '=' after pattern}}
  }
}

void if_without_subject(int x) {
  if (case auto t = ) { // expected-error {{expected expression}}
  }
}

void if_incomplete_subject(int x) {
  if (case auto t = x +) { // expected-error {{expected expression}}
  }
}

void if_undeclared_subject(int x) {
  if (case auto t = nope) { // expected-error {{use of undeclared identifier 'nope'}}
  }
}

void while_undeclared_subject(int x) {
  while (case auto t = nope) { // expected-error {{use of undeclared identifier 'nope'}}
  }
}

void if_subject_uses_the_binding(int x) {
  if (case auto t = t) { // expected-error {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

void if_non_constant_pattern(int x, int n) { // expected-note {{declared here}}
  if (case [auto a, n] = x) { // expected-error {{pattern is not a constant expression}} expected-note {{function parameter 'n' with unknown value cannot be used in a constant expression}}
  }
}

// A binding that is referenced in an unevaluated operand of its own pattern is
// rejected by the check of the completed pattern, which has to forget the
// declarations too.
void if_binding_in_sizeof(P p) {
  if (case [auto a, int first, sizeof(first)] = p) { // expected-error {{pattern binding 'first' cannot be used within the pattern that introduces it}}
  }
}

void if_binding_in_alignof(P p) {
  if (case [auto a, int first, alignof(first)] = p) { // expected-error {{pattern binding 'first' cannot be used within the pattern that introduces it}} expected-warning {{'alignof' applied to an expression is a GNU extension}}
  }
}

void if_nested_binding_in_sizeof(P p) {
  if (case [auto a, [int first, sizeof(first)]] = p) { // expected-error {{pattern binding 'first' cannot be used within the pattern that introduces it}}
  }
}

void while_binding_in_sizeof(P p) {
  while (case [auto a, int first, sizeof(first)] = p) { // expected-error {{pattern binding 'first' cannot be used within the pattern that introduces it}}
  }
}

void switch_binding_in_sizeof(P p) {
  switch (case [auto a, int first, sizeof(first)] = p) { // expected-error {{pattern binding 'first' cannot be used within the pattern that introduces it}}
  }
}

// match arms share the check of the completed pattern.
int match_arm_binding_in_sizeof(P p) {
  return match (p) {
    case [auto a, int first, sizeof(first)] => 1; // expected-error {{pattern binding 'first' cannot be used within the pattern that introduces it}}
    case _ => 0;
  };
}

// The other exits that precede the check of the completed pattern.
void if_pattern_as_init_statement(int x) {
  if (case auto t = x; x) { // expected-error {{a pattern condition cannot be used as an init-statement}}
  }
}

void if_pattern_in_own_subject(int b) {
  if (case [auto a, int b] = b) { // expected-error {{pattern binding 'b' cannot be used in its own subject initializer}}
  }
}

struct Abstract {
  virtual void f() = 0; // expected-note {{unimplemented pure virtual method 'f' in 'Abstract'}}
};
Abstract make();

void if_abstract_subject() {
  if (case auto t = make()) { // expected-error {{return type 'Abstract' is an abstract class}}
  }
}

// The finished forms still work.
void finished(int x) {
  if (case auto t = x) {
    (void)t;
  }
  while (case auto t = x) {
    (void)t;
    break;
  }
}
