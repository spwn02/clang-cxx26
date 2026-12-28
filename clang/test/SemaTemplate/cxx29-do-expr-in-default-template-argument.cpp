// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The default argument of a template parameter that is a do-expression is
// substituted with arguments that can be dependent themselves: the expression
// is still dependent then.

template <class T, int N = do { struct S { T t; }; do_return (int)sizeof(S); }> struct X { static constexpr int n = N; };
template <class T> struct Y { X<T> x; static constexpr int n = X<T>::n; };
static_assert(Y<int>::n == 4 && Y<char>::n == 1 && X<long>::n == 8);

template <class T, int N = do { enum { K = sizeof(T) }; do_return K + 0; }> struct Z { static constexpr int n = N; };
template <class T> constexpr int f() { return Z<T>::n + Z<T *>::n; }
static_assert(f<char>() == 1 + sizeof(void *));
