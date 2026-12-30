// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The guard that selects an arm of a constexpr match is a constant expression
// (P2688R6), as the condition of a constexpr if is: it can name the variables of
// the pattern and its own ones, and read them if they are constexpr. Their value
// is the one that the handler has, then.

struct P { int a, b; };
constexpr bool ce() { if consteval { return true; } return false; }

constexpr int a() { return match constexpr (3) -> int { case constexpr int m if (m > 2) => m; case _ => 0; }; }
template <int N> constexpr int b() { return match constexpr (N) -> int { case constexpr int m if (m > 2) => m; case _ => 0; }; }
template <int N> constexpr int c() { return [](auto z) { return match constexpr (N) -> int { case constexpr auto m if (m > int(sizeof(z))) => m; case _ => 0; }; }('a'); }
constexpr int d() { return match constexpr (3) -> int { case constexpr int m if (constexpr int q = m * (ce() ? 2 : 0); q == 6) => q; case _ => 0; }; }
template <int N> constexpr int fact() {
  return match constexpr (N) -> int { case constexpr int m if (constexpr int q = m - 1; q > 0) => m * fact<N - 1>(); case int m => m; };
}
static_assert(a() == 3 && b<3>() == 3 && b<1>() == 0 && c<3>() == 3 && c<1>() == 0 && d() == 6 && fact<5>() == 120);

// The arms that are not selected are discarded.
template <class T, int N> constexpr int e() {
  return match constexpr (N) -> int { case constexpr int m if (m > 2) => T::missing; case _ => 0; };
}
static_assert(e<int, 1>() == 0);

// A guard that is a constant does not need a constant subject where the pattern
// tests nothing.
template <class T> constexpr int f(T v) {
  return match constexpr (v) -> int { case auto m if (sizeof(m) == 4) => m; case auto m => m + 1; };
}
constexpr int g(P p) { return match constexpr (p) -> int { case [int x, int y] if (sizeof(x) == 4) => x + y; case _ => 0; }; }
constexpr int h(int v) { return match constexpr (v) -> int { case int m if (constexpr int q = 3; q == 4) => 0; case int m if (true) => m; case _ => 0; }; }
template <class... T> constexpr int i(T... v) { return (0 + ... + (match constexpr (v) -> int { case auto m if (sizeof(T) == 4) => m; case _ => 100; })); }
static_assert(f(1) == 1 && f('a') == 'a' + 1 && g({1, 2}) == 3 && h(6) == 6 && i(1, 'a', 2) == 103);

// A variable that is not constexpr is not a constant, in `if constexpr` either.
int bad1() { return match constexpr (3) -> int { case int m if (m > 2) => m; case _ => 0; }; } // expected-error {{not a constant expression}} expected-note {{read of non-const variable 'm'}} expected-note {{declared here}}
int bad2() { return match constexpr (3) -> int { case _ if (int q = 3; q == 3) => q; case _ => 0; }; } // expected-error {{not a constant expression}} expected-note {{read of non-const variable 'q'}} expected-note {{declared here}}
int bad3() { if constexpr (int q = 3; q == 3) return q; return 0; } // expected-error {{not a constant expression}} expected-note {{read of non-const variable 'q'}} expected-note {{declared here}}
int bad4() { return match constexpr (3) -> int { case int m if (++m == 4) => m; case _ => 0; }; } // expected-error {{not a constant expression}} expected-note {{cannot modify an object that is visible outside}}

// The guard of a match that is no constexpr match, or of a test, is executed.
constexpr int u() { return match (3) -> int { case int m if (++m == 4) => m; case _ => 0; }; }
constexpr int v() { int n = 0; return match (3, case int m if (int k = ++m; k == 4 && ++n)) ? n : -1; }
static_assert(u() == 4 && v() == 1);
