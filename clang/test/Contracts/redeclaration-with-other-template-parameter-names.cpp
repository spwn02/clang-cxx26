// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [dcl.contract.func]p7: the contracts of two declarations of a function are the
// same except for the names of the function parameters, of the template
// parameters and of the result. The names of the template parameters were
// compared in the signature of a lambda, and in a class, of the predicate.

#define TWICE(N, HEAD1, PARAMS1, HEAD2, PARAMS2)                               \
  template <HEAD1> int f##N PARAMS1;                                           \
  template <HEAD2> int f##N PARAMS2 { return 1; }

TWICE(1, class T, (const T a) pre([](T k) { return k > 0; }(a)),
      class U, (const U b) pre([](U k) { return k > 0; }(b)))
TWICE(2, class T, (const T a) pre([](int k) { T z = 0; return k > z; }(1)),
      class U, (const U a) pre([](int k) { U z = 0; return k > z; }(1)))
TWICE(3, class T, (const T a) pre([](auto k) -> T { return k; }(1)),
      class U, (const U a) pre([](auto k) -> U { return k; }(1)))
TWICE(4, class T, (const T a) pre([](T *k) { return !k; }(nullptr)),
      class U, (const U a) pre([](U *k) { return !k; }(nullptr)))
TWICE(5, int N, (const int a) pre([](int (*k)[N]) { return !k; }(nullptr)),
      int M, (const int a) pre([](int (*k)[M]) { return !k; }(nullptr)))
TWICE(6, class T, (const T a) pre([] { struct S { T t; }; return sizeof(S) > 0; }()),
      class U, (const U a) pre([] { struct S { U t; }; return sizeof(S) > 0; }()))
TWICE(7, class T, (const T a) pre([]<class K>(K k, T t) { return k > t; }(1, a)),
      class U, (const U a) pre([]<class K>(K k, U t) { return k > t; }(1, a)))
TWICE(8, class... T, (const T... a) pre([](T... k) { return sizeof...(k) > 0; }(a...)),
      class... U, (const U... a) pre([](U... k) { return sizeof...(k) > 0; }(a...)))
template <class T> struct W { T t; };
TWICE(9, class T, (const T a) pre([](W<T> k) { return sizeof(k) > 0; }({a})),
      class U, (const U a) pre([](W<U> k) { return sizeof(k) > 0; }({a})))
TWICE(10, template <class> class X, (const X<int> a) pre([](X<int> *k) { return !k; }(nullptr)),
      template <class> class Y, (const Y<int> a) pre([](Y<int> *k) { return !k; }(nullptr)))

int use = f1(1) + f2(1) + f3(1) + f4(1) + f5<3>(1) + f6(1) + f7(1) + f8(1, 2) + f9(1) + f10(W<int>{});

// Another parameter is another predicate, and so is another name of what the
// predicate declares itself.
template <class T, class U> int g1(const T a, const U b)
    pre([](T k) { return k > 0; }(a)); // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T, class U> int g1(const T a, const U b)
    pre([](U k) { return k > 0; }(a)) { return 1; }
// expected-error@-2 {{function redeclaration differs in contract specifier sequence}}
// expected-note@-2 {{in contract specified here}}

template <class T> int g2(const T a)
    pre([]<class K>(K k) { return k > 0; }(a)); // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int g2(const T a)
    pre([]<class Q>(Q k) { return k > 0; }(a)) { return 1; }
// expected-error@-2 {{function redeclaration differs in contract specifier sequence}}
// expected-note@-2 {{in contract specified here}}
