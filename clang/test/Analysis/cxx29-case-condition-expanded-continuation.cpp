// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core -verify %s

// P2688R6 [stmt.pre]: when the pattern of a case condition selects between
// alternatives (an or-pattern), the rest of the condition after the `and` is
// not an operand of a logical operator of the statement: the statement holds
// the case condition alone, and the rest of the condition is evaluated in the
// block of each alternative. The analyzer branched on the value of the case
// condition at the end of that block, a value nothing computed, and followed
// both successors with the state of the rest of the condition unassumed: the
// handler of `q != nullptr` was entered with a null `q`.

struct P { int a, b; };

int if_rest_of_the_condition_expanded(P p, int *q) {
  if (case [0, int v] or [int v, 0] = p and q != nullptr)
    return *q + v;
  return 0;
}

int if_rest_of_the_condition_plain(P p, int *q) {
  if (case [0, int v] = p and q != nullptr)
    return *q + v;
  return 0;
}

int while_rest_of_the_condition_expanded(P p, int *q) {
  while (case [0, int v] or [int v, 0] = p and q != nullptr)
    return *q + v;
  return 0;
}

int for_rest_of_the_condition_expanded(P p, int *q) {
  for (; case [0, int v] or [int v, 0] = p and q != nullptr;)
    return *q + v;
  return 0;
}

int pointer_as_the_rest_of_the_condition_expanded(P p, int *q) {
  if (case [0, int v] or [int v, 0] = p and q)
    return *q + v;
  return 0;
}

int two_terms_in_the_rest_of_the_condition_expanded(P p, int *q) {
  if (case [0, int v] or [int v, 0] = p and q != nullptr and v > 0)
    return *q;
  return 0;
}

int term_before_the_case_condition_expanded(P p, int *q) {
  if (q != nullptr and case [0, int v] or [int v, 0] = p)
    return *q + v;
  return 0;
}

// The rest of the condition decides the handler both ways: when it is false
// the pointer is null, and the analyzer reports the dereference of the null
// pointer where the path leads to it.

int null_in_the_handler_expanded(P p, int *q) {
  if (case [0, int v] or [int v, 0] = p and q == nullptr)
    return *q + v; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int null_in_the_handler_plain(P p, int *q) {
  if (case [0, int v] = p and q == nullptr)
    return *q + v; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int null_after_the_statement_expanded(P p, int *q) {
  if (case [0, int v] or [int v, 0] = p and q != nullptr) {
  }
  return *q; // expected-warning {{Dereference of null pointer}}
}

int null_after_the_statement_plain(P p, int *q) {
  if (case [0, int v] = p and q != nullptr) {
  }
  return *q; // expected-warning {{Dereference of null pointer}}
}

int null_in_the_else_expanded(P p, int *q) {
  if (case [0, int v] or [int v, 0] = p and q != nullptr)
    return v;
  else
    return *q; // expected-warning {{Dereference of null pointer}}
}
