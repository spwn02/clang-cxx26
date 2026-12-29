// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify -pedantic-errors %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -pedantic-errors %s
// expected-no-diagnostics

// The bound of an array is a full-expression, which destroys its temporaries: it
// is a constant expression. It was one of a variable length array, that was
// folded to a constant.
struct G {
  int v;
  constexpr G(int v) : v(v) {}
  constexpr ~G() {}
  constexpr int value() const { return v; }
};
int a[G(3).value()];
static_assert(sizeof(a) == 3 * sizeof(int));
struct M { char b[G(4).value()]; };
static_assert(sizeof(M) == 4);
template <int K> struct Q { char a[G(K).value()]; };
static_assert(sizeof(Q<5>) == 5);
template <class T> int f() {
  T l[T(3).value()] = {1, 2, 3};
  static T s[T(2).value()] = {1, 2};
  return sizeof(s) / sizeof(T) * 10 + sizeof(l) / sizeof(T);
}
int g() { return f<G>(); }
using T = int[G(7).value()];
static_assert(sizeof(T) == 7 * sizeof(int) && sizeof(char[G(8).value()]) == 8);
int *h() { return new int[G(2).value()]{1, 2}; }
