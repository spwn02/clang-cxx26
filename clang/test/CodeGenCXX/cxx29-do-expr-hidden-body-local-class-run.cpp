// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 -c %t/a.cpp -o %t/a0.o
// RUN: %clangxx -std=c++29 -O0 -c %t/b.cpp -o %t/b0.o
// RUN: %clangxx %t/a0.o %t/b0.o -o %t/o0
// RUN: %t/o0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 -c %t/a.cpp -o %t/a2.o
// RUN: %clangxx -std=c++29 -O2 -c %t/b.cpp -o %t/b2.o
// RUN: %clangxx %t/a2.o %t/b2.o -o %t/o2
// RUN: %t/o2 | FileCheck %s

// Two do-expressions at namespace scope that declare a local class of the same
// name compile, and run: what each body declares is its own (the member
// functions are not one function, the variable with static storage duration of
// a member function is not one variable). What is declared by the body of an
// inline variable is one entity for the program, whatever the number of the
// translation units that have it.

//--- inline.h
inline int iv = do { struct L { static int g() { static int s = 100; return ++s; } }; do_return L::g(); };
inline int iw = do { struct L { static int g() { static int s = 200; return ++s; } }; do_return L::g(); };
inline int count() {
  return do {
    struct L { static int g() { static int s = 400; return ++s; } };
    do_return L::g();
  };
}

//--- a.cpp
#include "inline.h"
int a = do { struct L { int f() { return 1; } }; do_return L{}.f(); };
int b = do {
  struct L {
    int f() { return 2; }
    static int g() { static int s = 5; return ++s; }
  };
  do_return L{}.f() + L::g();
};
namespace N {
int c = do { struct L { int f() { return 4; } }; do_return L{}.f(); };
}
namespace N {
int d = do { struct L { int f() { return 8; } }; do_return L{}.f(); };
}
int fa() { return count(); }

//--- b.cpp
#include "inline.h"
#include <stdio.h>
// The variables that are not inline are the ones of the other translation unit.
extern int a, b;
namespace N { extern int c, d; }
int fa();
int main() {
  int first = fa();
  printf("%d %d %d %d | %d %d | %d %d %d\n", a, b, N::c, N::d, iv, iw, first,
         count(), count());
}

// a=1, b=2+6=8, N::c=4, N::d=8; iv=101, iw=201; the calls of the function that
// is inline count 401, 402, 403, one variable for the two translation units.
// CHECK: 1 8 4 8 | 101 201 | 401 402 403
