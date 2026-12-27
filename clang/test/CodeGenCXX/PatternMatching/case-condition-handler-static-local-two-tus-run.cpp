// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 -c %t/a.cpp -o %t/a0.o
// RUN: %clangxx -std=c++29 -O0 -c %t/b.cpp -o %t/b0.o
// RUN: %clangxx %t/a0.o %t/b0.o -o %t/o0
// RUN: %t/o0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O1 -c %t/a.cpp -o %t/a1.o
// RUN: %clangxx -std=c++29 -O1 -c %t/b.cpp -o %t/b1.o
// RUN: %clangxx %t/a1.o %t/b1.o -o %t/o1
// RUN: %t/o1 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 -c %t/a.cpp -o %t/a2.o
// RUN: %clangxx -std=c++29 -O2 -c %t/b.cpp -o %t/b2.o
// RUN: %clangxx %t/a2.o %t/b2.o -o %t/o2
// RUN: %t/o2 | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -O0 %t/a.cpp -o - | FileCheck %s --check-prefix=NAMES

// The variables with static storage duration that the handler of an expanded
// case condition declares have names that are the same in every translation
// unit that has the function. The copies of the handler have one for each type
// (the alternatives bind an int and a long), the names that the compiler gives
// them are numbered as the ones of an inline function, and not left to LLVM to
// number: it gives a second variable with the name of the first a suffix that
// counts the variables of the module (`.1`), which is not the same in each
// translation unit, and the program has two variables for one, and the call of
// one translation unit does not count after the call of the other.
//
// The calls count 1 2 1: the variable of the long is one for the program, and
// the one of the int is another.

// NAMES: @_ZZ1f1QE1n_0 = linkonce_odr {{.*}}global i32 0
// NAMES: @_ZZ1f1QE1n_1 = linkonce_odr {{.*}}global i64 0
// NAMES-NOT: @_ZZ1f1QE1n.{{[0-9]}}

//--- h.h
struct Q { int x; long y; };

inline long f(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    static decltype(a) n = 0;
    return ++n;
  }
  return -1;
}

//--- a.cpp
#include "h.h"
long fa() { return f({0, 1}); }

//--- b.cpp
#include "h.h"
#include <stdio.h>
long fa();
// The variables of this translation unit come before the one of the function
// in the module, and so the suffix of LLVM is not the one of the other.
const char *pad1 = "x";
const char *pad2 = "y";
int main() {
  long r1 = fa();
  long r2 = f({0, 1});
  long r3 = f({3, 0});
  printf("%ld %ld %ld\n", r1, r2, r3);
}

// CHECK: 1 2 1
