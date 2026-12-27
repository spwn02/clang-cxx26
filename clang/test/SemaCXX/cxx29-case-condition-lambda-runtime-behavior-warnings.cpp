// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wdivision-by-zero -Wshift-count-overflow -Wshift-count-negative -Wunreachable-code -verify %s

// The warnings about what an operation does when it is run (the division by a
// zero that is written, the shift by a count that is out of range) are queued
// as the expression is parsed, and told when the function that has it is
// analyzed. A lambda in the handler of an expanded case condition is analyzed
// for each candidate, and not as it is parsed; the transformation keeps the
// operands that no candidate changes (a literal is one), and they do not queue
// again what they queued: the lambda that is built for a candidate tells it.

struct P { int a, b; };
void sink(long);

void f(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
      sink(1 / 0);   // expected-warning {{division by zero is undefined}}
      sink(1 % 0);   // expected-warning {{remainder by zero is undefined}}
      sink(1 << 40); // expected-warning {{shift count >= width of type}}
      sink(0 << -1); // expected-warning {{shift count is negative}}
      sink(1u << 40); // expected-warning {{shift count >= width of type}}
      (void)v;
    }();
  }
}

// A binding that is `auto`: the lambda depends on its type as it is parsed.
void g(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    [&] {
      sink(1 / 0); // expected-warning {{division by zero is undefined}}
      (void)v;
    }();
  }
}

// Not told for what is unreachable in the lambda.
void h(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
      return;
      sink(1 / 0); // expected-warning {{code will never be executed}}
      (void)v;
    }();
  }
}

// The statement of the handler outside the lambda was told once.
void k(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    sink(1 / 0); // expected-warning {{division by zero is undefined}}
    (void)v;
  }
}

// An operand that is what the candidate gives (the variable that the pattern
// binds) is rebuilt by the copy, and the copy tells.
void m(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    [&] {
      sink(v / 0); // expected-warning {{division by zero is undefined}}
    }();
  }
}
