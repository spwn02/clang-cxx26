// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -c %t/a.cpp -o %t/a.o
// RUN: %clangxx -std=c++29 -c %t/b.cpp -o %t/b.o
// RUN: %clangxx %t/a.o %t/b.o -o %t/ab
// RUN: %t/ab
// RUN: %clangxx %t/b.o %t/a.o -o %t/ba
// RUN: %t/ba
//
// RUN: %clangxx -std=c++29 -fpch-instantiate-templates -x c++-header %t/early.h -o %t/h.pch
// RUN: %clangxx -std=c++29 -include-pch %t/h.pch -c %t/a.cpp -o %t/pa.o
// RUN: %clangxx -std=c++29 -include-pch %t/h.pch -c %t/b.cpp -o %t/pb.o
// RUN: %clangxx %t/pa.o %t/pb.o -o %t/p
// RUN: %t/p

// The default argument of a specialization is made for the first call that
// needs it, and another translation unit needs it for other parameters. What a
// do-expression in it declares is named by the parameter, not by the order: a
// translation unit that needed the second argument only had the class of the
// second one with the name that the class of the first one has elsewhere, and
// one of them was used for both.

//--- h.h
#ifndef H
#define H
#define ARG(N) do { struct L { static int g() { static int c = 0; return N + ++c; } }; do_return L::g(); }
template <class T> int function(int x = ARG(10), int y = ARG(50)) { return x * 100 + y; }
struct M { template <class T> static int member(int x = ARG(10), int y = ARG(50)) { return x * 100 + y; } };
template <class T> struct N { static int member(int x = ARG(10), int y = ARG(50)) { return x * 100 + y; } };
// In an operand that is not evaluated.
template <class T> int size(int x = sizeof(do { struct L { char c[3]; }; do_return L(); }), int y = sizeof(do { struct L { char c[5]; }; do_return L(); })) { return x * 10 + y; }
int a(int), b(int);
#endif

//--- early.h
#include "h.h"
inline int early() { return size<int>(1); }

//--- a.cpp
#include "h.h"
int a(int k) { return k == 0 ? function<int>() : k == 1 ? M::member<int>() : N<int>::member(); }
int main() {
  int bad = 0;
  for (int k = 0; k < 3; ++k) {
    bad += a(k) != 1151;
    bad += b(k) != 752;
    bad += a(k) != 1253;
  }
  bad += size<int>() != 35 || size<int>(0) != 5;
  return bad;
}

//--- b.cpp
#include "h.h"
int b(int k) { return k == 0 ? function<int>(7) : k == 1 ? M::member<int>(7) : N<int>::member(7); }
