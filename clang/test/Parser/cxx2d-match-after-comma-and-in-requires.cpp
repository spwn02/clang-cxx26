// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A match selection is an expression wherever one is: as an argument after a
// comma, and as the operand of a requires-expression's nested requirement, with
// or without parentheses. The name `match` is not looked up before the
// selection is recognized (see cxx2d-match-selection-expression-contexts.cpp).

// expected-no-diagnostics

int g(int, int);
int call_argument(int v) { return g(1, match (v) { case _ => 1; }); }
int call_second_argument(int v) {
  return g(match (v) { case int x => x; }, match (v) { case _ => 1; });
}

template <class T>
concept InParentheses = requires {
  requires (match (T{}) { case _ => true; });
};
template <class T>
concept WithoutParentheses = requires {
  requires match (T{}) { case _ => true; };
};
template <class T>
concept InSimpleRequirement = requires(T t) {
  match (t) { case _ => t; };
};

static_assert(InParentheses<int>);
static_assert(WithoutParentheses<int>);
static_assert(InSimpleRequirement<int>);
