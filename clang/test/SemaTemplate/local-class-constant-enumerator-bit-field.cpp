// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s

// expected-no-diagnostics

// The value of an enumerator and the width of a bit-field are constant
// expressions: a constant of the function around a local class is not odr-used
// there, also when the class is instantiated.
template <class T> constexpr int f(T) {
  const int n = 3;
  constexpr T k = 2;
  struct A {
    enum E { e = n };
    enum class F : int { f = k };
    unsigned bits : n;
  };
  A a{};
  a.bits = 7;
  return A::e * 100 + (int)A::F::f * 10 + a.bits;
}
static_assert(f(1) == 327);
static_assert([](auto x) { return f(x); }(1L) == 327);
