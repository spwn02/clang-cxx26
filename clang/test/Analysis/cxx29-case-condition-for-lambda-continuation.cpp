// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core,deadcode -verify %s

// P2688R6 [stmt.pre]: the condition of a for statement that has an increment is
// wrapped in the cleanups of its temporaries (a lambda, say), and the control
// flow of the statement has to look through them for the chain of case
// conditions that the statement was expanded into. It did not: the terms that
// follow the pattern were left out of the graph, the analyzer never reached the
// lambda, and the variable that the pattern declares and the lambda reads was
// reported as stored and never read.

struct P { int a, b; };

int null_in_the_term_that_follows(P p) {
  int *np = nullptr;
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and *np > v; i++) {} // expected-warning {{Dereference of null pointer}}
  return i;
}

int null_in_the_lambda_that_follows(P p) {
  int *np = nullptr;
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return *np > v; }(); i++) {} // expected-warning {{Dereference of null pointer}}
  return i;
}

int null_in_the_increment(P p) {
  int *np = nullptr;
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i += *np) {} // expected-warning {{Dereference of null pointer}}
  return i;
}

int null_in_the_handler(P p) {
  int *np = nullptr;
  int i = 0;
  for (; case [0, int v] or [int v, 0] = p and [&] { return v > 0; }(); i++) { i += *np; } // expected-warning {{Dereference of null pointer}}
  return i;
}
