// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A pack that is only named in the init-statement, in a declaration in front of
// the cases, or in the result type of a match is expanded by the expansion that
// holds the match.

struct X{int v;}; struct Y{int v;};
template <class... T> constexpr int a(T...x){ return (0+...+ (match (int z = x; z) { case int m => m; })); }
template <class... T> constexpr int b(T...x){ return (0+...+ (match (0) -> T { case _ => T{2}; }).v); }
template <class... T> constexpr int c(T...x){ return (0+...+ (do -> T { do_return T{2}; }).v); }
template <class... T> constexpr int d(T...x){ return (0+...+ (match (0) -> T { case _ => {2}; }).v); }
template <class... T> constexpr int e(T...x){ return (0+...+ (match (using U = T; 0) { case _ => U{2}.v; })); }
template <class... T> constexpr int f(T...x){ return (0+...+ (match (T z{3}; z.v) { case int m => m; })); }
template <class... T> constexpr int g(T...x){ return (0+...+ (match (0) { case int m if (int q = x; q > 0) => m; case _ => 1; })); }
template <class... T> constexpr int h(T...x){ return (0+...+ [&]{ return match (int z = x; z) { case int m => m; }; }()); }
template <class... T> constexpr int i(T...x){ return (0+...+ do { do_return match (int z = x; z) { case int m => m; }; }); }
template <class... T> constexpr int k(T... x) { return (0 + ... + (match (0) { using U = T; case _ => U{2}.v; })); }
template <class... T> constexpr int l(T... x) { return (0 + ... + (match (int z = x; 0) { case int m if (z > 1) => z; case _ => 0; })); }
template <class... T> constexpr int m(T... x) { return [](auto... y) { return (0 + ... + (match (int z = y; z) { case int n => n; })); }(x...); }
constexpr int calls(auto... x) { return (0 + ... + x); }
template <class... T> constexpr int n(T... x) { return calls(match (int z = x; z) -> T { case int q => T(q); }...); }
static_assert(a(1, 2) == 3 && b(X{}, Y{}) == 4 && c(X{}, Y{}) == 4 && d(X{}, Y{}) == 4 && e(X{}, Y{}) == 4 && f(X{}, Y{}) == 6);
static_assert(g(1, 2) == 0 && h(1, 2) == 3 && i(1, 2) == 3 && k(X{}, Y{}) == 4 && l(1, 2, 3) == 5 && m(1, 2) == 3 && n(1, 2L) == 3);
static_assert(a() == 0 && b() == 0);

// Nothing expands these.
template <class... T> int bad1(T... x) { return match (int z = x; z) { case int m => m; }; } // expected-error {{unexpanded parameter pack 'x'}}
template <class... T> void bad2(T... x) { match (int z = x; z) { case int m => void(m); } } // expected-error {{unexpanded parameter pack 'x'}}
template <class... T> int bad3(T... x) { return match (0) -> T { case int m => T{}; }; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> void bad4(T... x) { int q = match (T z{}; 1) { case int m => m; }; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> int bad5(T... x) { return match (0) { using U = T; case int m => m; }; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> int bad6(T... x) { return match (alignas(T) int z = 1; z) { case int m => m; }; } // expected-error {{unexpanded parameter pack 'T'}}
// The cases of a match whose subject is invalid are skipped.
template <class... T> void bad7(T... x) { match (int z = x; z) { case 1 => 1; case _ => 2; } } // expected-error {{unexpanded parameter pack 'x'}}
