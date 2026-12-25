// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A condition that declares a variable through a case pattern registers it as
// having its initializer parsed. A condition that is left unfinished, as it is
// while it is being typed, used to leave it registered, and the end of the
// translation unit asserted ("Didn't unmark var as having its initializer
// parsed"). Each form is in its own function so that a leak points at the form
// that leaks.

struct P { int x; };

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

// The finished forms still work, and a binding of the same name from an
// earlier unfinished condition does not interfere.
void finished(int x) {
  if (case auto t = x) {
    (void)t;
  }
  while (case auto t = x) {
    (void)t;
    break;
  }
}
