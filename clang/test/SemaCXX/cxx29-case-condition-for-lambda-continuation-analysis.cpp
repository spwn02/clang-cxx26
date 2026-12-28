// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wsometimes-uninitialized -Wconditional-uninitialized \
// RUN:   -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wsometimes-uninitialized -Wconditional-uninitialized \
// RUN:   -Wunreachable-code -Wunreachable-code-aggressive -Wreturn-type \
// RUN:   -Wimplicit-fallthrough -Wthread-safety -Wconsumed -Wloop-analysis \
// RUN:   -verify=expected,loop %s

// P2688R6 [stmt.pre]: the condition of a for statement whose pattern selects
// between alternatives is expanded into one instantiation per candidate, with
// the terms that follow the pattern, the handler and the increment. The
// condition of a for statement that has an increment is wrapped in the cleanups
// of its temporaries (a lambda, an object that has a destructor): the expansion
// has to look through them for the chain of case conditions, as it does for the
// condition of the other statements. It did not, and a term that follows the
// pattern (the lambda) stayed in the condition of the statement as it was
// parsed, with the interface declarations of the or-pattern that no declaration
// statement declares, which -Wuninitialized asserted on. The analyses that
// build the control flow of the statement have to look through the cleanups
// too: they left out the terms that follow the pattern, and with them the
// warnings that those terms have.

struct P { int a, b; };
struct T {
  int x;
  ~T();
  bool ok() const;
};

int for_lambda_and_increment(P p) {
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i++) {}
  return i;
}

int for_init_lambda_and_increment(P p) {
  for (int i = 0; case [0, int v] or [int v, 0] = p and [&] { return v > i; }(); i++) {}
  return 0;
}

// (Nothing in the loop changes what its condition reads: this is told for a
// pattern of several alternatives as it is for one of a single alternative.)
int for_lambda_in_increment(P p) {
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and v > 0; [&] { i += v; }()) {} // loop-warning {{variable 'p' used in loop condition not modified in loop body}}
  for (; case [0, int v] = p and v > 0; [&] { i += v; }()) {} // loop-warning {{variable 'p' used in loop condition not modified in loop body}}
  for (; case [0, int v] or [int v, 0] = p and v > 0; [&] { i += v; --p.b; }()) {}
  return i;
}

int for_lambdas_everywhere(P p) {
  int i = 0;
  for (int j = 0; case [0, int v] or [int v, 0] = p and [&] { return v > j; }();
       [&] { i += v; ++j; }())
    [&] { i += v; }();
  return i;
}

int for_two_case_conditions(P p, P q) {
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }() and
         case [1, int w] or [int w, 1] = q and [&] { return v + w > 0; }();
       i++) {}
  return i;
}

int for_temporary_with_a_destructor(P p) {
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and T{v}.ok(); i++) {}
  return i;
}

int for_nested(P p, P q) {
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i++) {
    for (int j = 0; case [1, int w] or [int w, 1] = q and [&] { return w > j; }(); j++)
      i += v;
  }
  return i;
}

int while_and_if(P p) {
  int i = 0;
  while (case [0, int v] or [int v, 0] = p and [&] { return v > 0; }())
    i++;
  if (case [0, int v] or [int v, 0] = p and [&] { return v > 0; }())
    i++;
  return i;
}

// The terms that follow the pattern, the handler and the increment are
// analyzed once for every candidate, as they are where the statement is
// written for each of them.
int uninitialized_in_the_lambda_that_follows(P p) {
  int u1; // expected-note {{initialize the variable 'u1' to silence this warning}}
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [=] { return v > u1; }(); i++) {} // expected-warning {{variable 'u1' is uninitialized when used here}}
  return i;
}

int uninitialized_in_the_increment(P p) {
  int u2; // expected-note {{initialize the variable 'u2' to silence this warning}}
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i += u2) {} // expected-warning {{variable 'u2' is uninitialized when used here}}
  return i;
}

int uninitialized_in_the_handler(P p) {
  int u3; // expected-note {{initialize the variable 'u3' to silence this warning}}
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i++) { i += u3; } // expected-warning {{variable 'u3' is uninitialized when used here}}
  return i;
}

int uninitialized_in_a_lambda_in_the_increment(P p) {
  int u4; // expected-note {{initialize the variable 'u4' to silence this warning}}
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); [=] { return u4; }()) {} // expected-warning {{variable 'u4' is uninitialized when used here}}
  return i;
}

int uninitialized_in_a_lambda_in_the_handler(P p) {
  int u5; // expected-note {{initialize the variable 'u5' to silence this warning}}
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i++) { [=] { return u5; }(); } // expected-warning {{variable 'u5' is uninitialized when used here}}
  return i;
}

int uninitialized_in_the_lambda_that_follows_an_if(P p) {
  int u6; // expected-note {{initialize the variable 'u6' to silence this warning}}
  if (case [0, int v] or [int v, 0] = p and [=] { return v > u6; }()) // expected-warning {{variable 'u6' is uninitialized when used here}}
    return 1;
  return 0;
}

int sometimes_uninitialized_in_the_increment(P p, bool c) {
  int u7; // expected-note {{initialize the variable 'u7' to silence this warning}}
  if (c)
    u7 = 1;
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i += u7) {} // expected-warning {{variable 'u7' may be uninitialized when used here}}
  return i;
}
