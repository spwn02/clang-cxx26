// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The arguments of a partial specialization are substituted in the context of
// the partial specialization, a dependent one: the case conditions in them stayed
// as they are in a template, the argument had no value, and the partial
// specialization never matched.
struct P { int a, b; };
#define DO(x) do { if (case [0, int a] or [int a, 0] = P{0, x}) { do_return a; } do_return 0; }
template <class T, int N> struct A { static constexpr int v = 0; };
template <class T> struct A<T, DO(2)> { static constexpr int v = 1; };
template <class T> struct A<T, DO((int)sizeof(T) + 10)> { static constexpr int v = 2; };
template <class T, int N> struct M { static constexpr int v = 0; };
template <class T> struct M<T, match (P{0, 2}) { case [0, int a] or [int a, 0] => a; case _ => 0; }> { static constexpr int v = 1; };
template <class T, int N> struct L { static constexpr int v = 0; };
template <class T> struct L<T, do { do_return [] { if (case [0, int a] or [int a, 0] = P{0, 2}) { return a; } return 0; }(); }> { static constexpr int v = 1; };
template <class T, int N> struct G { static constexpr int v = 0; };
template <class T> struct G<T, do { do_return [](auto x) { if (case [0, int a] or [int a, 0] = P{0, x}) { return a; } return 0; }(3); }> { static constexpr int v = 1; };
template <class T, int N> struct X { static constexpr int v = 0; };
template <class T> struct X<T, do { int s = 0; template for (constexpr int i : {1, 2}) { if (case [0, int a] or [int a, 0] = P{0, i}) { s += a; } } do_return s; }> { static constexpr int v = 1; };
template <class T, class U> struct R { static constexpr int v = 0; };
template <class T> requires (DO((int)sizeof(T)) == 4) struct R<T, T> { static constexpr int v = 1; };
template <class O> struct Out { template <class T, int N> struct I { static constexpr int v = 0; }; template <class T> struct I<T, DO((int)sizeof(O))> { static constexpr int v = 1; }; 
  template <class T> struct I<T, DO((int)(sizeof(O) + sizeof(T)) + 20)> { static constexpr int v = 2; }; };
template <class T, int N> struct C { static constexpr int v = 0; };
template <class T> struct C<T, do { if constexpr (case [0, int a] or [int a, 0] = P{0, 2}) { do_return 7; } else do_return 8; }> { static constexpr int v = 1; };
template <class T, int N> struct W { static constexpr int v = 0; };
template <class T> struct W<T, do { int n = 0; P p{0, 2}; while (case [0, int a] or [int a, 0] = p and n < 3) { n += a; } do_return n; }> { static constexpr int v = 1; };
template <class T, int (*F)()> struct Q { static constexpr int v = 0; };
template <class T, int N> struct D { static constexpr int v = 0; };
template <class T, int N> struct D<T *, N> { static constexpr int v = D<T, DO(2)>::v + 10; };
template <> struct D<int, DO(2)> { static constexpr int v = 5; };
template <class T> constexpr int use() { return A<T, 2>::v + D<T *, 0>::v; }
static_assert(A<char, 2>::v == 1);
static_assert(A<char, 11>::v == 2);
static_assert(A<int, 14>::v == 2);
static_assert(A<int, 0>::v == 0);
static_assert(M<char, 2>::v == 1);
static_assert(M<char, 0>::v == 0);
static_assert(L<char, 2>::v == 1);
static_assert(G<char, 3>::v == 1);
static_assert(X<char, 3>::v == 1);
static_assert(X<char, 0>::v == 0);
static_assert(R<int, int>::v == 1);
static_assert(R<char, char>::v == 0);
static_assert(Out<int>::I<char, 4>::v == 1);
static_assert(Out<int>::I<char, 25>::v == 2);
static_assert(Out<short>::I<char, 4>::v == 0);
static_assert(C<int, 7>::v == 1);
static_assert(C<int, 8>::v == 0);
static_assert(W<int, 4>::v == 1);
static_assert(D<int *, 9>::v == 15);
static_assert(use<int>() == 16);
