// RUN: %clang_analyze_cc1 -analyzer-checker=core,debug.ExprInspection -verify %s

// The value of a logical operator that is not a condition is found out when
// the block that holds the operator is entered, and is kept in the state until
// the operator is visited. What it is made of (the symbol of `n != 0` below)
// has to be kept alive with it: when nothing else refers to the symbol, its
// constraint is dropped at the start of the block, and paths that cannot
// happen are explored.

void clang_analyzer_warnIfReached();

// `isnull` is 1 or 0 as `n` is null or is not, and `true && n` is 1 only when
// `n` is not, so the condition is false for no `n`, and `*r` (where `r` is
// null) is not reached.
int f(int p, int *n, int *r) {
  if (r)
    return 0;
  int isnull = !(n != 0);
  if (((p || isnull) || (true && n)))
    return 0;
  return *r; // no-warning
}

// The same with `n` used after the condition.
int g(int p, int *n, int *r) {
  if (r)
    return 0;
  int isnull = !(n != 0);
  if (((p || isnull) || (true && n)))
    return n ? 0 : 1;
  return *r + *n; // no-warning
}

// The same as a plain reachability question.
void unreachable(int p, int *n) {
  int isnull = !(n != 0);
  if (!((p || isnull) || (true && n)))
    clang_analyzer_warnIfReached(); // no-warning
}

// The paths that are possible are still found.
void reachable_true(int p, int *n) {
  int isnull = !(n != 0);
  if ((p || isnull) || (true && n))
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

void reachable_false(int p, int *n) {
  if (!(p || (true && n)))
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
}

void reachable_both_parts(int p, int *n) {
  int isnull = !(n != 0);
  if (!(p || isnull)) {
    clang_analyzer_warnIfReached(); // expected-warning {{REACHABLE}}
    if (!n)
      clang_analyzer_warnIfReached(); // no-warning
  }
}

// A value that is used by an assignment, not a condition.
int stored(int p, int *n, int *r) {
  if (r)
    return 0;
  int isnull = !(n != 0);
  int v = (p || isnull) || (true && n);
  if (!v)
    return *r; // no-warning
  return 0;
}
