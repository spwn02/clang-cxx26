// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// What a do-expression declares in a default argument or in a default member
// initializer (it is not parsed in a function, and nothing evaluates it until
// the default argument or the initializer is used): the declarations of the
// member functions of a local class of the body, and the declarations of the
// body itself, are marked as used where the expression is used. Every kind of
// declaration that a function body can have, and every way to name one: a
// structured binding (of a class, of an array, of a tuple-like class, of
// a reference), the variable of a range-based for or of an expansion statement,
// a lambda that captures any of them, a nested class, an enumeration, a match
// that declares variables, a variable that a condition declares. Each body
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

OWNERS(sb, LOCAL(auto [p, q] = A{14, 2}; return p;))
OWNERS(sbref, LOCAL(A a{14, 1}; auto &[p, q] = a; p += q; return p - 1;))
OWNERS(sbarr, LOCAL(int a[3] = {1, 14, 2}; auto [x, y, z] = a; return y;))
OWNERS(sbtup, LOCAL(auto [p, q] = Tup{14, 2}; return p;))
OWNERS(sblam, LOCAL(auto [p, q] = A{14, 2}; return [&] { return p; }();))
OWNERS(sblamc, LOCAL(auto [p, q] = A{14, 2}; return [=] { return p + q - 2; }();))
OWNERS(sbinit, LOCAL(auto [p, q] = A{14, 2}; return [z = p] { return z; }();))
OWNERS(sbfor, LOCAL(A arr[2] = {{4, 0}, {10, 0}}; int r = 0; for (auto [p, q] : arr) r += p; return r;))
OWNERS(sbif, LOCAL(if (auto [p, q] = A{14, 1}; p) return p; return 0;))
OWNERS(sbnest, LOCAL(struct Q { int h() { auto [p, q] = A{14, 2}; return p; } }; return Q{}.h();))
OWNERS(sbdirect, DIRECT(auto [p, q] = A{14, 2}; do_return p;))
OWNERS(sbfordirect, DIRECT(A arr[2] = {{4, 0}, {10, 0}}; int r = 0; for (auto [p, q] : arr) r += p; do_return r;))
OWNERS(tfstruct, LOCAL(int r = 0; template for (auto x : A{4, 10}) { r += x; } return r;))
OWNERS(tfstructdirect, DIRECT(int r = 0; template for (auto x : A{4, 10}) { r += x; } do_return r;))
OWNERS(tflist, LOCAL(int r = 0; template for (auto x : {4, 10}) { r += [&] { return x; }(); } return r;))
OWNERS(rf, LOCAL(int r = 0; for (int x : R{}) r += [x] { return x; }(); return r;))
OWNERS(lamc, LOCAL(int z = 14; return [z] { return z; }();))
OWNERS(lamn, LOCAL(int z = 10; return [&] { return [&] { return z + 4; }(); }();))
OWNERS(glam, LOCAL(int z = 10; return [&](auto w) { return z + w; }(4);))
OWNERS(mp, LOCAL(return match (A{14, 1}) -> int { case [int a, int b] => a; };))
OWNERS(mpo, LOCAL(return match (A{14, 0}) -> int { case [0, int a] or [int a, 0] => a; case _ => 0; };))
OWNERS(ifc, LOCAL(if (case [int a, 0] = A{14, 0}) return a; return 0;))
OWNERS(ifco, LOCAL(if (case [0, int a] or [int a, 0] = A{14, 0}) return a; return 0;))
OWNERS(enum, LOCAL(enum E { e = 14 }; return e;))
OWNERS(cxl, LOCAL(constexpr int z = 14; return [] { return z; }();))
OWNERS(ctor, do { struct L { int v; L() : v(ht(14)) {} }; do_return L{}.v; })
OWNERS(ctorbind, do { struct L { int v; L() : v([] { auto [p, q] = A{14, 2}; return p; }()) {} }; do_return L{}.v; })
OWNERS(ctorparam, do { struct L { int v; L(int w = [] { auto [p, q] = A{14, 2}; return p; }()) : v(w) {} }; do_return L{}.v; })
OWNERS(nsdmil, do { struct L { int v = [] { auto [p, q] = A{14, 2}; return p; }(); }; do_return L{}.v; })

int main() {
  USE(sb)
  USE(sbref)
  USE(sbarr)
  USE(sbtup)
  USE(sblam)
  USE(sblamc)
  USE(sbinit)
  USE(sbfor)
  USE(sbif)
  USE(sbnest)
  USE(sbdirect)
  USE(sbfordirect)
  USE(tfstruct)
  USE(tfstructdirect)
  USE(tflist)
  USE(rf)
  USE(lamc)
  USE(lamn)
  USE(glam)
  USE(mp)
  USE(mpo)
  USE(ifc)
  USE(ifco)
  USE(enum)
  USE(cxl)
  USE(ctor)
  USE(ctorbind)
  USE(ctorparam)
  USE(nsdmil)
  printf("done %d %s\n", count, bad ? "BAD" : "ok");
  return bad;
}
