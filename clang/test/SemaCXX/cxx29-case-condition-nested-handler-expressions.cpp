// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// The expressions of a handler that an expanded case condition transforms once
// per candidate (see cxx29-case-condition-nested-handler.cpp): a lambda in the
// handler, whose body has a statement with a case condition that needs an
// expansion, and a test (an expression) that needs one. The lambda used to
// reach the constant evaluator without the handler of the statement in its
// body, and the test was transformed after it had been expanded.

struct P { int a, b; };

// A lambda in the handler.
constexpr int in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto f = [&] {
      if (case [1, int w] or [int w, 1] = q)
        return 1900 + v * 10 + w;
      return -2;
    };
    return f();
  }
  return -1;
}
static_assert(in_lambda({0, 3}, {1, 4}) == 1934);
static_assert(in_lambda({3, 0}, {4, 1}) == 1934);
static_assert(in_lambda({0, 3}, {5, 5}) == -2);
static_assert(in_lambda({5, 5}, {1, 4}) == -1);

// A test (an expression) in the handler.
constexpr int test_expression(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (match(q, case [1, int w] or [int w, 1] if (w > v)))
      return 2000 + v;
  }
  return -1;
}
static_assert(test_expression({0, 3}, {1, 4}) == 2003);
static_assert(test_expression({3, 0}, {4, 1}) == 2003);
static_assert(test_expression({3, 0}, {1, 2}) == -1);
static_assert(test_expression({5, 5}, {1, 4}) == -1);
