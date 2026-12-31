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

// A guard that fails does not try the next alternative of the pattern, as in a
// match that is not constexpr.
constexpr int alternatives() {
  int r = match constexpr (1, 2, 1) -> int {
    case [constexpr int m, _, 1] or [_, constexpr int m, _] if (m == 2) => m;
    case _ => 10;
  };
  return r + match constexpr (5, 2, 1) -> int {
    case [1, constexpr int m, _] or [_, constexpr int m, _] if (m == 2) => m;
    case _ => 100;
  };
}
static_assert(alternatives() == 12);
template <int A, int B> constexpr int alternatives_in_template() {
  return match constexpr (A, B, 1) -> int {
    case [constexpr int m, _, 1] or [_, constexpr int m, _]
        if ([&] { return m == 2; }()) => m;
    case _ => 10;
  };
}
static_assert(alternatives_in_template<1, 2>() == 10);
static_assert(alternatives_in_template<2, 1>() == 2);

// The guard is evaluated only if the pattern matches.
constexpr int failing(int i) {
  if (i)
    throw 1; // expected-note {{exception thrown here was not caught within the constant expression}}
  return 1;
}
constexpr int unmatched() {
  return match constexpr (3) -> int {
    case 6 if (failing(1)) => 1;
    case _ => 2;
  };
}
static_assert(unmatched() == 2);
int matched() {
  return match constexpr (3) -> int {
    case 3 if (failing(1)) => 1; // expected-error {{constexpr if condition is not a constant expression}} expected-note {{in call to 'failing(1)'}}
    case _ => 2;
  };
}

// A subject that points to a local object of the function, in a call of it.
constexpr bool evaluated() { if consteval { return true; } else { return false; } }
constexpr int local(int n) {
  int z = n;
  constexpr int *p = &z;
  match constexpr (evaluated() ? p : nullptr) {
    case int *q => *q += 7;
  }
  return z;
}
static_assert(local(1) == 8);
static_assert(local(2) == 9);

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
