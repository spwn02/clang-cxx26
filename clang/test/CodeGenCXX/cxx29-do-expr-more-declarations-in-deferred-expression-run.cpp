// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// The same as cxx29-do-expr-declarations-in-deferred-expression-run.cpp, for
// the declarations that a function body can have and that it does not have:
// a variable with static storage duration, a label, a switch with a declaration
// in its condition, a lambda in the default argument of a member of the local
// class (with a structured binding in it), a union, a constexpr if, a try block,
// a member function with a deduced return type, a conversion function, a lambda
// that captures this, a static or constexpr structured binding, a virtual
// function, a match that names a binding. Each body
// gives 14 in each of the owners (a default member initializer, a default
// argument of a function, of a member function, of a function template and
// of a member function of a class template, the initializers of inline variables
// and of variable templates), and the same body runs in each of them.

// CHECK-NOT: BAD
// CHECK: done

extern "C" int printf(const char *, ...);
struct A { int a, b; };
struct R { int d[2] = {4, 10}; int *begin() { return d; } int *end() { return d + 2; } };
// A class with a tuple-like protocol.
struct Tup { int x, y; };
namespace std {
template <class T> struct tuple_size;
template <unsigned long I, class T> struct tuple_element;
template <> struct tuple_size<Tup> { static constexpr unsigned long value = 2; };
template <unsigned long I> struct tuple_element<I, Tup> { using type = int; };
} // namespace std
template <unsigned long I> int get(const Tup &t) { return I == 0 ? t.x : t.y; }
template <class T> int ht(T t) { return t; }

static int bad;
static void check(const char *what, int got) {
  if (got != 14) {
    printf("BAD %s %d\n", what, got);
    bad = 1;
  }
}
static int count;

#define LOCAL(...) do { struct L { int k = 14; int g() { __VA_ARGS__ } }; do_return L{}.g(); }
#define DIRECT(...) do { __VA_ARGS__ }

#define OWNERS(N, ...) \
  struct N##_nsdmi { int m = __VA_ARGS__; }; \
  inline int N##_daf(int x = __VA_ARGS__) { return x; } \
  struct N##_dam { int f(int x = __VA_ARGS__) { return x; } }; \
  template <class T> int N##_daft(T, int x = __VA_ARGS__) { return x; } \
  template <class T> struct N##_nsdmit { int m = __VA_ARGS__; }; \
  template <class T> struct N##_damt { int f(int x = __VA_ARGS__) { return x; } }; \
  inline int N##_ivar = __VA_ARGS__; \
  template <class T> int N##_vt = __VA_ARGS__; \
  inline int N##_lnsdmi() { struct Q { int m = __VA_ARGS__; }; return Q{}.m; }

#define USE(N) \
  check(#N "/nsdmi", N##_nsdmi{}.m); \
  check(#N "/daf", N##_daf()); \
  check(#N "/dam", N##_dam{}.f()); \
  check(#N "/daft", N##_daft(1)); \
  check(#N "/nsdmit", N##_nsdmit<int>{}.m); \
  check(#N "/damt", N##_damt<int>{}.f()); \
  check(#N "/ivar", N##_ivar); \
  check(#N "/vt", N##_vt<int>); \
  check(#N "/lnsdmi", N##_lnsdmi()); \
  ++count;

OWNERS(stat, LOCAL(static int s = 14; return s;))
OWNERS(lab, LOCAL(int r = 0; goto L1; r = 1; L1: return 14 + r;))
OWNERS(sw, LOCAL(switch (int v = 14) { case 14: return v; default: return 0; }))
OWNERS(lamdef, do { struct L { int g(int x = [] { return 14; }()) { return x; } }; do_return L{}.g(); })
OWNERS(lamdefbind, do { struct L { int g(int x = [] { auto [p, q] = A{14, 2}; return p; }()) { return x; } }; do_return L{}.g(); })
OWNERS(uni, LOCAL(union U { int i; float f; } u; u.i = 14; return u.i;))
OWNERS(cexif, LOCAL(if constexpr (sizeof(int) == 4) return 14; else return 0;))
OWNERS(try, LOCAL(try { return 14; } catch (...) { return 0; }))
OWNERS(autoret, do { struct L { auto g() { auto [p, q] = A{14, 2}; return p; } }; do_return L{}.g(); })
OWNERS(conv, LOCAL(struct W { operator int() const { return 14; } }; return (int)W{};))
OWNERS(thislam, do { struct L { int v = 14; int g() { return [this] { return v; }(); } }; do_return L{}.g(); })
OWNERS(sbstat, LOCAL(static auto [p, q] = A{14, 2}; return p;))
OWNERS(sbconstexpr, LOCAL(constexpr auto [p, q] = A{14, 2}; return p;))
OWNERS(sbmatch, LOCAL(auto [p, q] = A{14, 2}; return match (p) -> int { case 14 => p; case _ => 0; };))
OWNERS(matchsb, LOCAL(return match (A{14, 2}) -> int { case [int a, int b] => [&] { auto [x, y] = A{a, b}; return x; }(); };))
OWNERS(virt, LOCAL(struct B { virtual int h() { return 0; } }; struct D : B { int h() override { auto [p, q] = A{14, 2}; return p; } }; D d; B &b = d; return b.h();))
OWNERS(nsdmibind, do { struct L { A a{14, 2}; int g() { auto &[p, q] = a; return p; } }; do_return L{}.g(); })

int main() {
  USE(stat)
  USE(lab)
  USE(sw)
  USE(lamdef)
  USE(lamdefbind)
  USE(uni)
  USE(cexif)
  USE(try)
  USE(autoret)
  USE(conv)
  USE(thislam)
  USE(sbstat)
  USE(sbconstexpr)
  USE(sbmatch)
  USE(matchsb)
  USE(virt)
  USE(nsdmibind)
  printf("done %d %s\n", count, bad ? "BAD" : "ok");
  return bad;
}
