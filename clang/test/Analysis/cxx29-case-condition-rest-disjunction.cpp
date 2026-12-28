// RUN: %clang_analyze_cc1 -std=c++29 -analyzer-checker=core,debug.ExprInspection -verify %s

// What follows an expanded pattern in a condition, `q || r`, is known in the
// controlled statement as it is in an `if` of its own: only the outcome of its
// last operand was, and `*q` was reported as a null pointer dereference.

struct P {
  int a, b;
};
bool unknown();
void clang_analyzer_warnIfReached();

int disjunction(P p, int *q, int *r) {
  if (case [0, int e] or [int e, 0] = p and (q || r)) {
    if (!r)
      return *q; // no-warning
  }
  return 0;
}

int comparisons(P p, int *q, int *r) {
  if (case [0, int e] or [int e, 0] = p and (q != nullptr || r != nullptr)) {
    if (r == nullptr)
      return *q; // no-warning
  }
  return 0;
}

int behind(P p, int *q, int *r) {
  if (case [0, int e] or [int e, 0] = p and unknown() and (q || r)) {
    if (!r)
      return *q; // no-warning
  }
  return 0;
}

int in_front(P p, int *q, int *r) {
  if (case [0, int e] or [int e, 0] = p and (q || r) and unknown()) {
    if (!r)
      return *q; // no-warning
  }
  return 0;
}

int loop(P p, int *q, int *r) {
  for (; case [0, int e] or [int e, 0] = p and (q || r);) {
    if (!r)
      return *q; // no-warning
  }
  return 0;
}

int both_outcomes(P p, int *q, int *r) {
  if (case [0, int e] or [int e, 0] = p and (q || r)) {
    if (q)
      clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
    else
      return *q; // expected-warning {{Dereference of null pointer}}
  }
  return 0;
}
