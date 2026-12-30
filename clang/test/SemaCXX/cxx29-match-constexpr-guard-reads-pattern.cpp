// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The guard of an arm of a constexpr match can read the variables that the
// pattern of the arm declares, and those of its own init-statement.

struct P { int a, b; };

constexpr int a() { return match constexpr (3) -> int { case int m if (m > 2) => m; case _ => 0; }; }
constexpr int b() { constexpr int k = 1; return match constexpr (k) -> int { case int m if (m > 2) => m; case _ => 7; }; }
template <int N> constexpr int c() { return match constexpr (N) -> int { case int m if (m > 2) => m; case _ => 0; }; }
template <int N> constexpr int d() { return match constexpr (N) -> int { case auto&& m if (m > 2) => m; case _ => 0; }; }
constexpr int e() { constexpr P p{1, 5}; return match constexpr (p) -> int { case [int x, int y] if (y > x) => y; case _ => 0; }; }
constexpr int f() { return match constexpr (3) -> int { case int m if (int q = m; q > 2) => m; case _ => 0; }; }
constexpr int g() { return match constexpr (3) -> int { case int m if (int q = m - 3) => q; case _ => 8; }; }
template <int N> constexpr int h() { return [](auto z) { return match constexpr (N) -> int { case int m if (m > int(sizeof(z))) => m; case _ => 0; }; }('a'); }
static_assert(a() == 3 && b() == 7 && c<3>() == 3 && c<2>() == 0 && d<3>() == 3 && d<1>() == 0);
static_assert(e() == 5 && f() == 3 && g() == 8 && h<3>() == 3 && h<1>() == 0);

// The arms that are not selected are discarded.
template <class T, int N> constexpr int i() {
  return match constexpr (N) -> int { case int m if (m > 2) => T::missing; case _ => 0; };
}
static_assert(i<int, 1>() == 0);

// A guard that is not constant is an error where the pattern applies.
constexpr int bad1(int v) { return match constexpr (v) -> int { case int m if (m > 2) => m; case _ => 0; }; } // expected-error {{not a constant expression}} expected-note 0+{{}}
constexpr int bad2(int v) { return match constexpr (3) -> int { case int m if (m > v) => m; case _ => 0; }; } // expected-error {{not a constant expression}} expected-note 0+{{}}

// Each call of a recursive function has the variables of its own guards.
template <int N> constexpr int fact() {
  return match constexpr (N) -> int { case int m if (int q = m - 1; q > 0) => m * fact<N - 1>(); case int m => m; };
}
static_assert(fact<5>() == 120);

// A guard that is a constant does not need a constant subject where the pattern
// tests nothing.
template <class T> constexpr int j(T v) {
  return match constexpr (v) -> int { case auto m if (sizeof(m) == 4) => m; case auto m => m + 1; };
}
constexpr int k(P p) { return match constexpr (p) -> int { case [int x, int y] if (sizeof(x) == 4) => x + y; case _ => 0; }; }
constexpr int l(int v) { return match constexpr (v) -> int { case int m if (constexpr int q = 3; q == 4) => 0; case int m if (true) => m; case _ => 0; }; }
constexpr int n(int v) { int r = 0; match constexpr (v) { case int m if (false) => r = 1; case int m if (true) => r = m; case _ => r = 2; } return r; }
constexpr int o(int v, int w) { return match constexpr (v, w) -> int { case [int x, int y] if (true) => x * y; case _ => 0; }; }
template <class... T> constexpr int p(T... v) { return (0 + ... + (match constexpr (v) -> int { case auto m if (sizeof(T) == 4) => m; case _ => 100; })); }
static_assert(j(1) == 1 && j('a') == 'a' + 1 && k({1, 2}) == 3 && l(6) == 6 && n(7) == 7 && o(2, 3) == 6 && p(1, 'a', 2) == 103);

// Each candidate of an or-pattern has the guard of its own.
constexpr int q() { return match constexpr (P{5, 5}) -> int { case [5, int w] or [int w, 5] if (w > 5) => 1; case _ => 2; }; }
template <int N> constexpr int r() { return match constexpr (P{1, N}) -> int { case [0, int w] or [1, int w] if (w > 5) => w; case _ => 2; }; }
static_assert(q() == 2 && r<7>() == 7 && r<3>() == 2);
