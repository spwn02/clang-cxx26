// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A pattern range-for builds a filter around its body from the condition that
// the range-for statement provides. A range that fails to parse or to analyse
// leaves no range-for statement and so no condition, and the filter used to be
// built anyway and asserted in ActOnIfStmt ("If statement: missing condition").
// Each form is in its own function so that a crash points at the form that
// crashes.

struct Range {
  int *begin();
  int *end();
};

void undeclared_range() {
  for (case auto t : nope) { // expected-error {{use of undeclared identifier 'nope'}}
  }
}

void missing_range() {
  for (case auto t : ) { // expected-error {{expected expression}}
  }
}

void structured_missing_range() {
  for (case [auto a, auto b] : ) { // expected-error {{expected expression}}
  }
}

void not_a_range() {
  for (case auto t : 5) { // expected-error {{invalid range expression of type 'int'; no viable 'begin' function available}}
  }
}

void range_names_the_binding() {
  for (case auto t : t) { // expected-error {{use of undeclared identifier 't'}}
  }
}

void undeclared_range_in_expansion() {
  template for (case auto t : nope) { // expected-error {{use of undeclared identifier 'nope'}}
  }
}

// The finished forms still work.
void finished(Range r) {
  for (case auto t : r) {
    (void)t;
  }
  for (case 1 : r) {
  }
}
