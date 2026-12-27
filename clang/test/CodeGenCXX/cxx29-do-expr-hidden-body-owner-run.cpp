// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 -c %t/a.cpp -o %t/a0.o
// RUN: %clangxx -std=c++29 -O0 -c %t/b.cpp -o %t/b0.o
// RUN: %clangxx -std=c++29 -O0 -c %t/c.cpp -o %t/c0.o
// RUN: %clangxx %t/a0.o %t/b0.o %t/c0.o -o %t/o0
// RUN: %t/o0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 -c %t/a.cpp -o %t/a2.o
// RUN: %clangxx -std=c++29 -O2 -c %t/b.cpp -o %t/b2.o
// RUN: %clangxx -std=c++29 -O2 -c %t/c.cpp -o %t/c2.o
// RUN: %clangxx %t/a2.o %t/b2.o %t/c2.o -o %t/o2
// RUN: %t/o2 | FileCheck %s

// What the body of a do-expression declares in the initializer of an inline
// variable is one entity for the program, and is not what the body of another
// variable declares: what names it is the variable that has the body, and the
// number of the body among those of the variable, and not what the translation
// unit has before it. Two translation units that include the headers in other
// orders, or that include only one of two headers that have a local class of
// the same name, agree on what is declared.

//--- ha.h
namespace proj {
inline int xa = do {
  struct L { int m() { return 3; } };
  static int c = 5;
  do_return L{}.m() + ++c * 100;
};
} // namespace proj

//--- hb.h
namespace proj {
inline int xb = do {
  struct L { int m() { return 4; } };
  static int c = 50;
  do_return L{}.m() + ++c * 100;
};
} // namespace proj

//--- hc.h
namespace proj {
// The variables have the class that the body declares, so that every
// translation unit calls its own member function: what the program has of it
// is what the name of the member function says.
template <class X, class Y> struct Pair { X x; Y y; };
inline auto bump = do {
  struct L { int g() { static int s = 0; return ++s; } };
  do_return L{};
};
// Two bodies in the initializer of one variable.
inline auto two = Pair{
  do { struct L { int g() { static int s = 0; return ++s; } }; do_return L{}; },
  do { struct L { int g() { static int s = 100; return ++s; } }; do_return L{}; }
};
} // namespace proj

//--- hd.h
namespace proj {
// A variable template, and a class template with a static data member and a
// default member initializer: the body of a specialization is the same for
// every translation unit that has it, and the specializations have each their
// own.
template <class T> inline auto vbump = do {
  struct L { int g() { static int s = 0; return ++s; } };
  do_return L{};
};
template <class T> struct Cls {
  static inline auto sbump = do {
    struct L { int g() { static int s = 0; return ++s; } };
    do_return L{};
  };
  int fld = do {
    struct L { int g() { static int s = 0; return ++s; } };
    do_return L{}.g();
  };
};
} // namespace proj

// The translation units have the headers in other orders and other subsets, so
// that the body of a variable is the first of the translation unit in one, the
// third in another, and the first of two variables in a third.

//--- a.cpp
#include "ha.h"
#include "hc.h"
#include "hd.h"
int a_vb() { return proj::vbump<int>.g(); }
int a_vc() { return proj::vbump<char>.g(); }
int a_sb() { return proj::Cls<int>::sbump.g(); }
int a_fl() { return proj::Cls<int>{}.fld; }
int a_xa() { return proj::xa; }
int a_bump() { return proj::bump.g(); }
int a_f0() { return proj::two.x.g(); }
int a_f1() { return proj::two.y.g(); }

//--- b.cpp
#include "hb.h"
#include "hd.h"
#include "hc.h"
#include <stdio.h>
int a_xa(), a_bump(), a_f0(), a_f1(), c_xa(), c_bump(), c_f0(), c_f1();
int a_vb(), a_vc(), a_sb(), a_fl(), c_vb(), c_vc(), c_sb(), c_fl();
int main() {
  printf("xa=%d,%d xb=%d\n", a_xa(), c_xa(), proj::xb);
  printf("bump=%d,%d,%d\n", a_bump(), proj::bump.g(), c_bump());
  printf("x=%d,%d,%d y=%d,%d,%d\n", a_f0(), proj::two.x.g(), c_f0(), a_f1(),
         proj::two.y.g(), c_f1());
  printf("vb=%d,%d,%d vc=%d,%d,%d\n", a_vb(), proj::vbump<int>.g(), c_vb(),
         a_vc(), proj::vbump<char>.g(), c_vc());
  printf("sb=%d,%d,%d fl=%d,%d,%d\n", a_sb(), proj::Cls<int>::sbump.g(), c_sb(),
         a_fl(), proj::Cls<int>{}.fld, c_fl());
}

//--- c.cpp
#include "hc.h"
#include "hb.h"
#include "ha.h"
#include "hd.h"
int c_vb() { return proj::vbump<int>.g(); }
int c_vc() { return proj::vbump<char>.g(); }
int c_sb() { return proj::Cls<int>::sbump.g(); }
int c_fl() { return proj::Cls<int>{}.fld; }
int c_xa() { return proj::xa; }
int c_bump() { return proj::bump.g(); }
int c_f0() { return proj::two.x.g(); }
int c_f1() { return proj::two.y.g(); }

// What xa and xb declare are not one function and one variable, though each is
// the first body of the translation unit that has it (a and b): 3 + 6 * 100 and
// 4 + 51 * 100 (xa is one variable for the translation units a and c, so its
// local class and its static are used once).
// CHECK: xa=603,603 xb=5104
// What the variables declare is one function and one variable for the three
// translation units, whatever the headers that come before them.
// CHECK: bump=1,2,3
// CHECK: x=1,2,3 y=101,102,103
// The same for the specializations of a variable template and of a class
// template.
// CHECK: vb=1,2,3 vc=1,2,3
// CHECK: sb=1,2,3 fl=1,2,3
