// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -Wempty-body %s

// P2688R6: the body of an if statement whose condition is a case condition is
// an empty statement on the line of the condition: -Wempty-body warns for it.
// A case condition that selects between alternatives (an or-pattern) moves the
// handler into the instantiations of the condition and leaves an empty
// compound statement in the statement: the warning looked at the placeholder
// and never fired.

struct P { int a, b; };

void plain(P p) {
  if (case [0, int a] = p) ; // expected-warning {{if statement has empty body}} expected-note {{put the semicolon on a separate line to silence this warning}}
}

void expanded(P p) {
  if (case [0, int a] or [int a, 0] = p) ; // expected-warning {{if statement has empty body}} expected-note {{put the semicolon on a separate line to silence this warning}}
}

void expanded_with_a_rest(P p, bool b) {
  if (case [0, int a] or [int a, 0] = p and b) ; // expected-warning {{if statement has empty body}} expected-note {{put the semicolon on a separate line to silence this warning}}
}

void expanded_after_a_term(P p, bool b) {
  if (b and case [0, int a] or [int a, 0] = p) ; // expected-warning {{if statement has empty body}} expected-note {{put the semicolon on a separate line to silence this warning}}
}

void expanded_on_a_separate_line(P p) {
  if (case [0, int a] or [int a, 0] = p)
    ;
}

void expanded_with_an_else(P p) {
  if (case [0, int a] or [int a, 0] = p) ; else ;
}

void expanded_with_braces(P p) {
  if (case [0, int a] or [int a, 0] = p) {}
}

template <class T> void expanded_in_a_template(T p) {
  if (case [0, int a] or [int a, 0] = p) ; // expected-warning {{if statement has empty body}} expected-note {{put the semicolon on a separate line to silence this warning}}
}

template <class T> void plain_in_a_template(T p) {
  if (case [0, int a] = p) ; // expected-warning {{if statement has empty body}} expected-note {{put the semicolon on a separate line to silence this warning}}
}

void instantiate(P p) {
  expanded_in_a_template(p);
  plain_in_a_template(p);
}
