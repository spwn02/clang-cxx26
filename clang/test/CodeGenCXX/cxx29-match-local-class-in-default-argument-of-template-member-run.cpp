// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 -c %t/a.cpp -o %t/a0.o
// RUN: %clangxx -std=c++29 -O0 -c %t/b.cpp -o %t/b0.o
// RUN: %clangxx %t/a0.o %t/b0.o -o %t/o0
// RUN: %t/o0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 -c %t/a.cpp -o %t/a2.o
// RUN: %clangxx -std=c++29 -O2 -c %t/b.cpp -o %t/b2.o
// RUN: %clangxx %t/a2.o %t/b2.o -o %t/o2
// RUN: %t/o2 | FileCheck %s


// The body of a default argument of a member of a class template, of a
// constructor, of a friend function defined in a class template, of a function
// template and of a lambda in one, with a local class that names the template
// parameter (a match that has a do-expression, a condition with a pattern in
// one, a do-expression): each specialization has its own class, which is the
// same for every translation unit that has it, in whichever order the
// translation units use the specializations. The functions of the class have a
// value that depends on the argument (the size of the type), and a counter that
// is one for the program: the first call is in one translation unit, the
// second in the other, the third in the first.

// CHECK: msf 101 102 103
// CHECK: msf5 501 502 503
// CHECK: mmf 201 202 203
// CHECK: mmf5 501 502 503
// CHECK: mtf 201 202 203
// CHECK: mtf5 501 502 503
// CHECK: mctor 204 205 206
// CHECK: mctor5 504 505 506
// CHECK: mfr 201 202 203
// CHECK: mfr5 501 502 503
// CHECK: mft 101 102 103
// CHECK: mft5 501 502 503
// CHECK: mfl 201 202 203
// CHECK: mfl5 501 502 503
// CHECK: isf 101 102 103
// CHECK: isf5 501 502 503
// CHECK: imf 201 202 203
// CHECK: imf5 501 502 503
// CHECK: itf 201 202 203
// CHECK: itf5 501 502 503
// CHECK: ictor 204 205 206
// CHECK: ictor5 504 505 506
// CHECK: ifr 201 202 203
// CHECK: ifr5 501 502 503
// CHECK: ift 101 102 103
// CHECK: ift5 501 502 503
// CHECK: ifl 201 202 203
// CHECK: ifl5 501 502 503
// CHECK: dsf 101 102 103
// CHECK: dsf5 501 502 503
// CHECK: dmf 201 202 203
// CHECK: dmf5 501 502 503
// CHECK: dtf 201 202 203
// CHECK: dtf5 501 502 503
// CHECK: dctor 204 205 206
// CHECK: dctor5 504 505 506
// CHECK: dfr 201 202 203
// CHECK: dfr5 501 502 503
// CHECK: dft 101 102 103
// CHECK: dft5 501 502 503
// CHECK: dfl 201 202 203
// CHECK: dfl5 501 502 503

//--- h.h
#define BODY_MATCH(T) match (1) -> int { case int q => do { struct L { int g() const { static int c = 0; return sizeof(T) * 100 + ++c; } }; do_return L{}.g(); }; }
#define BODY_IF(T) do { if (case int q = 1) { struct L { int g() const { static int c = 0; return sizeof(T) * 100 + ++c; } }; do_return L{}.g(); } do_return 0; }
#define BODY_DO(T) do { struct L { int g() const { static int c = 0; return sizeof(T) * 100 + ++c; } }; do_return L{}.g(); }
#define OWNERS(K, BODY) \
  template <class T> struct K##A { \
    static int sf(int x = BODY(T)) { return x; } \
    int mf(int x = BODY(T)) const { return x; } \
    template <class U> static int tf(int x = BODY(U)) { return x; } \
    int v; K##A(int x = BODY(T)) : v(x) {} \
    friend int K##fr(K##A, int x = BODY(T)) { return x; } \
  }; \
  template <class T> int K##ft(T, int x = BODY(T)) { return x; } \
  template <class T> int K##fl(T) { return [](int x = BODY(T)) { return x; }(); }
OWNERS(m, BODY_MATCH)
OWNERS(i, BODY_IF)
OWNERS(d, BODY_DO)
struct S1 { char c[1]; };
struct S2 { char c[2]; };
struct S5 { char c[5]; };
#define EACH(K) \
  X(K##sf, K##A<S1>::sf()) X(K##sf5, K##A<S5>::sf()) X(K##mf, K##A<S2>{}.mf()) X(K##mf5, K##A<S5>{}.mf()) \
  X(K##tf, K##A<S1>::tf<S2>()) X(K##tf5, K##A<S1>::tf<S5>()) X(K##ctor, K##A<S2>{}.v) X(K##ctor5, K##A<S5>{}.v) \
  X(K##fr, K##fr(K##A<S2>{})) X(K##fr5, K##fr(K##A<S5>{})) X(K##ft, K##ft(S1{})) X(K##ft5, K##ft(S5{})) \
  X(K##fl, K##fl(S2{})) X(K##fl5, K##fl(S5{}))

//--- a.cpp
#include "h.h"
#define X(N, E) int a_##N() { return E; }
EACH(d) EACH(i) EACH(m)

//--- b.cpp
#include "h.h"
extern "C" int printf(const char *, ...);
#define X(N, E) int a_##N(); int b_##N() { return E; }
EACH(m) EACH(i) EACH(d)
#undef X
#define X(N, E) { int first = b_##N(), second = a_##N(), third = b_##N(); printf("%s %d %d %d\n", #N, first, second, third); }
int main() { EACH(m) EACH(i) EACH(d) }
