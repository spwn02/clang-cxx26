// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A pattern range-for builds a filter around its body from the condition that
// the range-for statement provides. A range that fails to parse or to analyse
// leaves no range-for statement and so no condition, and the filter used to be
// built anyway and asserted in ActOnIfStmt ("If statement: missing condition").
// The assertion names no function, so each form is in its own function: comment
// out the others to find the one that regresses.
//
// The binding of such a loop is never deduced, because the check of the pattern
// needs the range-for statement. It has to stay registered as being initialized
// while the body is parsed, so that a use of it in the body is diagnosed and
// does not reach code that needs its type (a capture, sizeof, ...).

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

void body_uses_binding_in_default_capture() {
  for (case auto t : nope) { // expected-error {{use of undeclared identifier 'nope'}}
    auto l = [=] { return t; }; // expected-error {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

void body_captures_binding() {
  for (case auto t : nope) { // expected-error {{use of undeclared identifier 'nope'}}
    auto l = [t] { return t; }; // expected-error 2 {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

void body_takes_sizeof_binding() {
  for (case auto t : nope) { // expected-error {{use of undeclared identifier 'nope'}}
    auto n = sizeof(t); // expected-error {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

void body_uses_binding_of_non_range() {
  for (case auto t : 5) { // expected-error {{invalid range expression of type 'int'; no viable 'begin' function available}}
    auto l = [=] { return t; }; // expected-error {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

void body_uses_binding_of_missing_range() {
  for (case auto t : ) { // expected-error {{expected expression}}
    auto l = [t = t] { return 1; }; // expected-error {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

void body_captures_structured_binding() {
  for (case [auto a, auto b] : nope) { // expected-error {{use of undeclared identifier 'nope'}}
    auto l = [a] { return a; }; // expected-error 2 {{variable 'a' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

template <class T> void body_uses_binding_in_template() {
  for (case auto t : nope) { // expected-error {{use of undeclared identifier 'nope'}}
    auto l = [=] { return t; }; // expected-error {{variable 't' declared with deduced type 'auto' cannot appear in its own initializer}}
  }
}

// The finished forms still work: the variables are registered until the check
// of the pattern, which has to find them, and they are not forgotten twice.
struct Pair {
  int x;
  int y;
};

struct PairRange {
  Pair *begin();
  Pair *end();
};

void finished(Range r) {
  for (case auto t : r) {
    (void)t;
  }
  for (case 1 : r) {
  }
}

int finished_structured(PairRange r) {
  int sum = 0;
  for (case [auto a, auto b] : r) {
    sum += a + b + sizeof(a);
    auto l = [a, &b] { return a + b; };
    sum += l();
  }
  return sum;
}
