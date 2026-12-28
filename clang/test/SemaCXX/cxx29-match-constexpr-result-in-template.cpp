// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The arms of a 'match constexpr' in a template are checked by the
// instantiation, also if nothing in the match depends on the template: until
// then they are not converted to the type of the result, and the match has no
// value. (The value that was computed for the template was that of a constant
// expression that names the variable of the pattern as an lvalue.)

struct P { int a, b; };
struct W {
  long v;
  constexpr W(int x) : v(x + 100) {}
};

template <class T> int variable() {
  constexpr int x = match constexpr (2) -> int { case int v => v; };
  constexpr int y = match constexpr (P{3, 1}) -> int {
    case [7, _] => 7;
    case [int a, int b] => a + b;
  };
  static_assert(x == 2 && y == 4);
  char array[match constexpr (P{3, 1}) -> int { case [int a, _] => a; }];
  static_assert(sizeof(array) == 3);
  static_assert(match constexpr (P{3, 1}) -> bool { case [int a, _] => a; });
  constexpr W w = match constexpr (5) -> W { case int v => v; };
  static_assert(w.v == 105);
  return x + y;
}

template <class T> struct Member {
  static constexpr long value =
      match constexpr (P{3, 1}) -> long { case [int a, int b] => a - b; };
};

template <class T> constexpr int Var = 0;
template <class T>
constexpr int Var<T *> = match constexpr (P{3, 1}) -> int {
  case [int a, _] => a;
};

template <int N> struct Number { static constexpr int value = N; };
template <class T> constexpr int argument() {
  return Number<(match constexpr (P{3, 1}) -> int { case [_, int b] => b; })>::value;
}

// A generic lambda is instantiated twice.
template <class T> constexpr int nested() {
  return [](auto q) {
    constexpr int x = match constexpr (2) -> int { case int v => v; };
    return x + q;
  }(1);
}

int i = variable<int>();
static_assert(Member<int>::value == 2);
static_assert(Var<int *> == 3 && Var<int> == 0);
static_assert(argument<int>() == 1);
static_assert(nested<int>() == 3);
