// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The first use of a default argument or a default member initializer of a
// template instantiates it. A reflection, a consteval function or an invocation
// that is no constant expression by itself can be in it if each use is in an
// immediate function context, as where the initializer is not one of a template.
using info = decltype(^^int);
consteval int id(int x) { return x; }
struct Str {
  int *p; int n;
  constexpr Str(int k) : p(new int[k]), n(k) {}
  constexpr ~Str() { delete[] p; }
};
consteval Str make(int k) { return Str(k); }

template <class T> struct A { info r = ^^T; info q{^^int}; info s = [] { return ^^T; }(); consteval A() {} };
constexpr bool a = A<int>().r == A<int>().q && A<int>().s == ^^int;
template <class T> struct B { info r = ^^T; };
constexpr B<int> b;
template <class T> consteval bool f(info r = ^^T) { return r == ^^int; }
bool f1 = f<int>();
template <class T> constexpr bool g(info r = ^^T) { return r == ^^int; }
constexpr bool g1 = g<int>();
bool g2() { return g<int>(); }

template <class T> struct C { int (*p)(int) = id; Str s = make(4); int n = s.n; consteval C() {} };
constexpr int c = C<int>().n + C<int>().p(1);
template <class T> consteval int h(int (*p)(int) = id, Str s = make(4)) { return p(1) + s.n; }
int h1 = h<int>();
static_assert(a && (b.r == ^^int) && g1 && c == 5);
