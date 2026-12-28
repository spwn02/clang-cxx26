// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// The two predicates of a redeclared function are compared by profiling what
// they hold, and a type that is made of a type twice ('W<A, A>', and the same
// again on that) has the type twice as the argument, at each level: it was
// profiled once for each way that leads to it, and the work doubled with each
// level of such a type. A type of twenty-four levels is no more work than a
// type of one: each type is profiled once for a comparison. (Without that, each
// of these takes seconds, and each level that is added doubles it.)

template <class A, class B> struct W {
  int m() const;
  static constexpr int k = 1;
};
struct D0 {};
using D1 = W<D0, D0>;
using D2 = W<D1, D1>;
using D3 = W<D2, D2>;
using D4 = W<D3, D3>;
using D5 = W<D4, D4>;
using D6 = W<D5, D5>;
using D7 = W<D6, D6>;
using D8 = W<D7, D7>;
using D9 = W<D8, D8>;
using D10 = W<D9, D9>;
using D11 = W<D10, D10>;
using D12 = W<D11, D11>;
using D13 = W<D12, D12>;
using D14 = W<D13, D13>;
using D15 = W<D14, D14>;
using D16 = W<D15, D15>;
using D17 = W<D16, D16>;
using D18 = W<D17, D17>;
using D19 = W<D18, D18>;
using D20 = W<D19, D19>;
using D21 = W<D20, D20>;
using D22 = W<D21, D21>;
using D23 = W<D22, D22>;
using D24 = W<D23, D23>;

// A type of the program: the same type in both predicates.
int f1(const int q) pre(sizeof(D24) > 0);
int f1(const int q) pre(sizeof(D24) > 0) { return q; }

// ... the type of an object.
int f2(const int q) pre([&] { D24 d; return d.m() > 0; }());
int f2(const int q) pre([&] { D24 d; return d.m() > 0; }()) { return q; }

// ... a member of it that is looked up.
int f3(const int q) pre(D24::k == 1);
int f3(const int q) pre(D24::k == 1) { return q; }

// A type of the same depth that is made of a class that the predicate declares:
// each declaration of the predicate declares a class of its own, so the type is
// told by what it is made of, at each of its levels.
#define LOCAL_NEST(MEMBER) \
  struct L { MEMBER x; }; \
  using E0 = L; \
  using E1 = W<E0, E0>; \
  using E2 = W<E1, E1>; \
  using E3 = W<E2, E2>; \
  using E4 = W<E3, E3>; \
  using E5 = W<E4, E4>; \
  using E6 = W<E5, E5>; \
  using E7 = W<E6, E6>; \
  using E8 = W<E7, E7>; \
  using E9 = W<E8, E8>; \
  using E10 = W<E9, E9>; \
  using E11 = W<E10, E10>; \
  using E12 = W<E11, E11>; \
  using E13 = W<E12, E12>; \
  using E14 = W<E13, E13>; \
  using E15 = W<E14, E14>; \
  using E16 = W<E15, E15>; \
  using E17 = W<E16, E16>; \
  using E18 = W<E17, E17>; \
  using E19 = W<E18, E18>; \
  using E20 = W<E19, E19>; \
  using E21 = W<E20, E20>; \
  using E22 = W<E21, E21>; \
  E22 e;

int g1(const int q) pre([&] { LOCAL_NEST(int) return e.m() > 0; }());
int g1(const int q) pre([&] { LOCAL_NEST(int) return e.m() > 0; }()) { return q; }

// ... in a function that is a template.
template <class T> int g2(const T q) pre([&] { LOCAL_NEST(int) return e.m() > 0 && q > 0; }());
template <class T> int g2(const T q) pre([&] { LOCAL_NEST(int) return e.m() > 0 && q > 0; }()) { return q; }

// What the class at the bottom is made of tells the types of this depth apart:
// a class with another member is another class.
int h1(const int q) pre([&] { LOCAL_NEST(int) return e.m() > 0; }());
int h1(const int q) pre([&] { LOCAL_NEST(long) return e.m() > 0; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

// ... and so do the classes that a type is made of: 'W<L, L>' is not 'W<L, M>'.
int h2(const int q) pre([&] { struct L { int x; }; struct M { int x; }; return sizeof(W<L, L>) > 0 && W<L, L>::k == 1; }());
int h2(const int q) pre([&] { struct L { int x; }; struct M { int x; }; return sizeof(W<L, M>) > 0 && W<L, M>::k == 1; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}
