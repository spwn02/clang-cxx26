// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 -c %t/a.cpp -o %t/a0.o
// RUN: %clangxx -std=c++29 -O0 -c %t/b.cpp -o %t/b0.o
// RUN: %clangxx %t/a0.o %t/b0.o -o %t/o0
// RUN: %t/o0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 -c %t/a.cpp -o %t/a2.o
// RUN: %clangxx -std=c++29 -O2 -c %t/b.cpp -o %t/b2.o
// RUN: %clangxx %t/a2.o %t/b2.o -o %t/o2
// RUN: %t/o2 | FileCheck %s

// The name of what the body of an explicit specialization of a variable template
// declares, and of what the body of an instance of a partial specialization
// declares, has the template arguments as the ABI writes them, and not as they
// are spelled: two local types, or two local enumerations, that are spelled the
// same are two types (and two bodies, and two sets of static variables), and a
// closure type is the same type for every translation unit, whichever way the
// header that has it was found. The functions that the bodies declare have a
// counter that is one for the program: the call in one translation unit gives
// the next number of the call in the other.

// CHECK: 11 12 21 22 31 32 41 42 51 52 61 62 71 72 71 72 81 82

//--- p1/h.h
inline auto f() { struct L {}; return L{}; }
inline auto g() { struct L {}; return L{}; }
inline auto fe() { enum E { x }; return E{}; }
inline auto ge() { enum E { y }; return E{}; }
inline auto cl = [] {};
inline auto cl2 = [] {};
template <class T> inline int (*vt)() = nullptr;
template <> inline int (*vt<decltype(f())>)() = do { struct Q { static int n() { static int c = 10; return ++c; } }; do_return &Q::n; };
template <> inline int (*vt<decltype(g())>)() = do { struct Q { static int n() { static int c = 20; return ++c; } }; do_return &Q::n; };
template <> inline int (*vt<decltype(cl)>)() = do { struct Q { static int n() { static int c = 30; return ++c; } }; do_return &Q::n; };
template <> inline int (*vt<decltype(cl2)>)() = do { struct Q { static int n() { static int c = 40; return ++c; } }; do_return &Q::n; };
template <> inline int (*vt<decltype(fe())>)() = do { struct Q { static int n() { static int c = 50; return ++c; } }; do_return &Q::n; };
template <> inline int (*vt<decltype(ge())>)() = do { struct Q { static int n() { static int c = 60; return ++c; } }; do_return &Q::n; };
template <class T> inline int (*vp)() = nullptr;
template <class T> inline int (*vp<T *>)() = do { struct Q { static int n() { static int c = 70; return ++c; } }; do_return &Q::n; };
template <class T> inline int (*vp<T &>)() = do { struct Q { static int n() { static int c = 80; return ++c; } }; do_return &Q::n; };

//--- p2/h.h
#include "../p1/h.h"

//--- a.cpp
#include "p1/h.h"
int a_f() { return vt<decltype(f())>(); }
int a_g() { return vt<decltype(g())>(); }
int a_c() { return vt<decltype(cl)>(); }
int a_c2() { return vt<decltype(cl2)>(); }
int a_e() { return vt<decltype(fe())>(); }
int a_ge() { return vt<decltype(ge())>(); }
int a_p() { return vp<decltype(f()) *>(); }
int a_q() { return vp<decltype(cl) *>(); }
int a_r() { return vp<decltype(cl2) &>(); }

//--- b.cpp
#include "p2/h.h"
extern "C" int printf(const char *, ...);
int a_f(); int a_g(); int a_c(); int a_c2(); int a_e(); int a_ge(); int a_p(); int a_q(); int a_r();
int main() {
  int r[] = {a_f(), vt<decltype(f())>(), a_g(), vt<decltype(g())>(),
             a_c(), vt<decltype(cl)>(), a_c2(), vt<decltype(cl2)>(),
             a_e(), vt<decltype(fe())>(), a_ge(), vt<decltype(ge())>(),
             a_p(), vp<decltype(f()) *>(), a_q(), vp<decltype(cl) *>(),
             a_r(), vp<decltype(cl2) &>()};
  for (int x : r)
    printf("%d ", x);
  printf("\n");
}
