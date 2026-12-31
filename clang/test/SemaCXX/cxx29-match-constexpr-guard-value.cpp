// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The guard and the handler of an arm of a match constexpr read a constexpr
// variable of the pattern, in a consteval call or in a lambda, also in a
// function that is not a template.

consteval int next(int i) { return i + 1; }
consteval int bad(int i) {
  if (i)
    throw 1; // expected-note {{exception thrown here was not caught within the constant expression}}
  return 0;
}
struct S {
  int v;
  consteval S(int i) : v(i * 2) {}
};
struct A {
  int x, y;
};
constexpr A a{1, 2};

constexpr int calls() {
  return match constexpr (3) -> int {
    case constexpr int m if (next(m) == 4) => next(m) + S(m).v;
    case _ => 0;
  };
}
static_assert(calls() == 10);

constexpr int lambdas() {
  int r = match constexpr (3) -> int {
    case constexpr int m if ([&] { return m == 3; }()) => [=] { return m; }();
    case _ => 0;
  };
  r += match constexpr (next(2)) -> int {
    case const int m if ([] { constexpr int k = m; return next(k) == 4; }()) => 10;
    case _ => 0;
  };
  r += match constexpr (a) -> int {
    case constexpr A b if ([&] { return b.y == 2; }()) => 100;
    case _ => 0;
  };
  return r;
}
static_assert(lambdas() == 113);

template <class T> constexpr int in_template() {
  return match constexpr (T(3)) -> int {
    case constexpr T m if (next(m) == 4 && [&] { return m == 3; }()) => next(m);
    case _ => 0;
  };
}
static_assert(in_template<int>() == 4);

// The calls in an arm that is not selected are not evaluated.
constexpr int discarded() {
  return match constexpr (3) -> int {
    case 4 => bad(1);
    case _ => 9;
  };
}
static_assert(discarded() == 9);

int selected() {
  return match constexpr (3) -> int {
    case 3 => bad(1); // expected-error {{call to consteval function 'bad' is not a constant expression}} expected-note {{in call to 'bad(1)'}}
    case _ => 9;
  };
}
