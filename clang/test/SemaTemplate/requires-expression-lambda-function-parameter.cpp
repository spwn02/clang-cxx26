// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The constraint of a function template is checked before its declaration is
// instantiated (CWG2369), with the parameters of the function that the
// constraint names instantiated where they are first met. A lambda in a
// requires-expression of the constraint is substituted in a synthesis context
// of its own, which did not belong to the constraint substitution, and a
// parameter named in the body of the lambda was not found: the instantiation
// scope had it nowhere (an assertion).

// The parameter is named in an unevaluated operand of the lambda, which is no
// use of it, so that the lambda needs no capture.
template <class S> auto d(S &&s) -> int requires requires { [] { return sizeof(s); }; } { return 1; }
template <class S> auto d2(S &&s) -> int requires requires { [] { return sizeof(s); }(); } { return 1; }
template <class S> int d3(S &&s) requires requires { [] { return sizeof(decltype(s)); }; } { return 1; }
template <class S> int d4(S &&s) requires requires { [](auto u) { return sizeof(s) + sizeof(u); }; } { return 1; }
template <class S> int d5(S &&s) requires requires { [] { return [] { return sizeof(s); }; }; } { return 1; }
template <class S> int d6(S &&s) requires requires { [] { return sizeof(s); }; [] { return sizeof(s) + 1; }; } { return 1; }
template <class S, class T> int d7(S &&s, T &&t) requires requires { [] { return sizeof(s) + sizeof(t); }; } { return 1; }
template <class... Ts> int d8(Ts &&...ts) requires requires { [] { return sizeof...(ts); }; } { return 1; }
template <class S> int d9(S &&s) requires (requires { [] { return sizeof(s); }; } && sizeof(S) > 0) { return 1; }

struct M {
  template <class S> int f(S &&s) requires requires { [] { return sizeof(s); }; } { return 1; }
  template <class S> static int g(S &&s) requires requires { [] { return sizeof(s); }; } { return 1; }
#if __cplusplus >= 202302L
  template <class S> int h(this M &, S &&s) requires requires { [] { return sizeof(s); }; } { return 1; }
#endif
};

template <class T> struct A {
  template <class S> int f(S &&s) requires requires { [] { return sizeof(s) + sizeof(T); }; } { return 1; }
  int g(T t) requires requires { [] { return sizeof(t); }; } { return 1; }
};

int use() {
  int x = 0;
  M m;
  A<int> a;
  int r = d(x) + d2(x) + d3(x) + d4(x) + d5(x) + d6(x) + d7(x, x) + d8(x, x) + d9(x) + d(1) +
          m.f(x) + M::g(x) + a.f(x) + a.g(x);
#if __cplusplus >= 202302L
  r += m.h(x);
#endif
  return r;
}
