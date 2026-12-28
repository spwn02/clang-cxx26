// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match with an or-pattern in the initializer of a partial specialization of
// a variable template, and in the default argument of a function template:
// the initializer of the partial specialization is a template, and its match is
// made for each specialization (which is checked to be a constant expression);
// the default argument is parsed where the function template is not made yet.

struct P { int a, b; };

template <class T> constexpr int v = 0;
template <class T> constexpr int v<T *> = match constexpr (P{2, 1}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; };
static_assert(v<int *> == 4);
static_assert(v<int> == 0);

// The alternatives that are chosen differ for each specialization.
template <class T> constexpr int w = 0;
template <class T> constexpr int w<T *> = match constexpr (P{0, sizeof(T)}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; };
static_assert(w<char *> == 1);
static_assert(w<long *> == 8);

// Not the first alternative.
template <class T> constexpr int u = 0;
template <class T> constexpr int u<T &> = match constexpr (P{3, 0}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; };
static_assert(u<int &> == 3);

template <class T> constexpr int f(int x = match (P{0, 1}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; }) { return x; }
static_assert(f<int>() == 1);
static_assert(f<int>(7) == 7);
