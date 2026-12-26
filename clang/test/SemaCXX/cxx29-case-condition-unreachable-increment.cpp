// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wunreachable-code -Wunreachable-code-loop-increment -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wsometimes-uninitialized -Wunreachable-code \
// RUN:   -Wunreachable-code-aggressive -Wreturn-type -Wimplicit-fallthrough \
// RUN:   -Wthread-safety -Wconsumed -Wloop-analysis -verify %s

// P2688R6 [stmt.pre]: a case condition whose pattern selects between
// alternatives is expanded into one instantiation per candidate. The increment
// of a for statement and the handler of the statement belong to the
// instantiations, and the statement keeps a placeholder, so the analyses that
// run on the statement have to look for them there. -Wunreachable-code
// reported a loop whose body never reaches the increment through the
// increment of the statement, which the statement does not have, and crashed
// (a for statement whose body returns or only breaks).

struct P { int a, b; };

// -Wunreachable-code: the increment is never executed.
int increment_after_return(P p) {
  for (int k = 0; case [0, int v] or [int v, 0] = p; ++k) { // expected-warning 2 {{loop will run at most once (loop increment never executed)}}
    return v;
  }
  return -1;
}

int increment_after_break(P p) {
  int n = 0;
  for (int k = 0; case [0, int v] or [int v, 0] = p; ++k) { // expected-warning 2 {{loop will run at most once (loop increment never executed)}}
    n += v;
    break;
  }
  return n;
}

int increment_without_init_statement(P p) {
  int k = 0;
  for (; case [0, int v] or [int v, 0] = p; ++k) { // expected-warning 2 {{loop will run at most once (loop increment never executed)}}
    return v;
  }
  return k;
}

int increment_with_comma(P p) {
  int k = 0, n = 0;
  for (; case [0, int v] or [int v, 0] = p; ++k, ++n) { // expected-warning 2 {{loop will run at most once (loop increment never executed)}}
    return v;
  }
  return k + n;
}

int increment_after_a_chain(P p) {
  for (int k = 0; case [0, int v] or [int v, 0] = p and k < 3; ++k) { // expected-warning 2 {{loop will run at most once (loop increment never executed)}}
    return v;
  }
  return -1;
}

// An increment that is executed is not reported.
int increment_reached(P p) {
  int n = 0;
  for (int k = 0; case [0, int v] or [int v, 0] = p and k < 3; ++k)
    n += v;
  return n;
}

int increment_reached_by_continue(P p) {
  int n = 0;
  for (int k = 0; case [0, int v] or [int v, 0] = p and k < 3; ++k) {
    if (n > 100)
      return n;
    n += v;
    continue;
  }
  return n;
}

// No increment, nothing to report.
int no_increment(P p) {
  for (int k = 0; case [0, int v] or [int v, 0] = p;) {
    return v + k;
  }
  return -1;
}

int while_returns(P p) {
  while (case [0, int v] or [int v, 0] = p)
    return v;
  return -1;
}

// A statement without an expansion keeps its increment.
int plain_condition(P p) {
  for (int k = 0; case [0, int v] = p; ++k) { // expected-warning {{loop will run at most once (loop increment never executed)}}
    return v;
  }
  return -1;
}
