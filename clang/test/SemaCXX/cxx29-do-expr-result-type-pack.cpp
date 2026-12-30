// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A pack that only the result type of a do-expression names is expanded by the
// expansion that holds the do-expression.

struct X { int v; };
struct Y { int v; };
template <class... T> constexpr int a() { return (0 + ... + (do -> T { do_return {2}; }).v); }
template <class... T> constexpr int b() { return (0 + ... + do -> T { do_return {3}; }.v); }
template <class... T> constexpr int c() { int n = 0; ((n += [&] { return do -> T { do_return {4}; }; }().v), ...); return n; }
template <int... N> constexpr int d() { return (0 + ... + sizeof(*do -> int (*)[N] { do_return nullptr; })); }
template <class... T> constexpr int e() { return [](auto... y) { return (0 + ... + (do -> decltype(y) { do_return {5}; }).v); }(T{}...); }
template <class... T> constexpr int f() { return (0 + ... + (do -> T { do_return match (0) -> T { case _ => {6}; }; }).v); }
static_assert(a<X, Y>() == 4 && b<X, Y>() == 6 && c<X, Y>() == 8 && d<1, 2>() == 3 * sizeof(int) && e<X, Y>() == 10 && f<X, Y>() == 12);
static_assert(a<>() == 0);

template <class... T> void bad1() { (void)do -> T { do_return {2}; }; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> int bad2() { return (do -> T { do_return {2}; }).v; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> auto bad3() { return [] { return do -> T { do_return {2}; }; }; } // expected-error {{unexpanded parameter pack 'T'}}
