// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o - %t/one.cpp | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o - %t/other.cpp | FileCheck %s

// The name of what a body declares has the variable (or the data member) that
// has the body: the declarations that come before it in the translation unit
// do not change it, and the body of another variable is not named alike.

//--- decls.h
namespace proj {
inline int xa = do { struct L { int m() { return 3; } }; do_return L{}.m(); };
inline int xb = do { struct L { int m() { return 4; } }; do_return L{}.m(); };
// The second body of a variable has a number of its own, written in the name of
// the function before the tag (`__do_expr_body_0`, the first has none).
inline int xc = do { struct L { int m() { return 5; } }; do_return L{}.m(); } +
                do { struct L { int m() { return 6; } }; do_return L{}.m(); };
} // namespace proj
struct S {
  int field = do { struct L { int m() { return 7; } }; do_return L{}.m(); };
  static inline int sm = do { struct L { int m() { return 8; } }; do_return L{}.m(); };
};

//--- one.cpp
#include "decls.h"
int use(S s) { return proj::xa + proj::xb + proj::xc + s.field + S::sm; }
int make() { S s; return s.field; }

//--- other.cpp
// The same declarations in another order, after a declaration of another body.
inline int first = do { struct L { int m() { return 9; } }; do_return L{}.m(); };
#include "decls.h"
int use(S s) { return first + S::sm + s.field + proj::xc + proj::xb + proj::xa; }
int make() { S s; return s.field; }

// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN4proj14__do_expr_bodyB2xaEvEN1L1mEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN4proj14__do_expr_bodyB2xbEvEN1L1mEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN4proj14__do_expr_bodyB2xcEvEN1L1mEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN4proj16__do_expr_body_0B2xcEvEN1L1mE_0v(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1S14__do_expr_bodyB5fieldEvEN1L1mEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1S14__do_expr_bodyB2smEvEN1L1mEv(
