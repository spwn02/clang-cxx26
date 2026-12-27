// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s

// The body of a do-expression is named by the variable that has it: a variable
// that a precompiled header has, and one that the translation unit that uses it
// has, do not have bodies of one name (the number of the bodies that the header
// had was not known to the translation unit, which began again), and the second
// body of a variable of the header keeps its number.

#ifndef HEADER
#define HEADER
inline int xa = do { struct L { int f() { return 1; } }; do_return L{}.f(); };
inline int xc = do { struct L { int f() { return 5; } }; do_return L{}.f(); } +
                do { struct L { int f() { return 6; } }; do_return L{}.f(); };
template <class T> inline int vt = do { struct L { int f() { return sizeof(T); } }; do_return L{}.f(); };
template <class T> struct W {
  static inline int sm = do { struct L { int f() { return 10 + sizeof(T); } }; do_return L{}.f(); };
  int fld = do { struct L { int f() { return 20 + sizeof(T); } }; do_return L{}.f(); };
};
// The specializations that the header makes, and those that the translation
// unit that uses the header makes after it.
inline int hv = vt<int> + W<int>::sm + W<int>{}.fld;
#else
inline int xb = do { struct L { int f() { return 2; } }; do_return L{}.f(); };
int ib = do { struct L { int f() { return 3; } }; do_return L{}.f(); };
int use() { return xa + xb + xc + ib + hv + vt<long> + W<char>::sm + W<char>{}.fld; }
#endif

// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2xavEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2xbvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2xcvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ16__do_expr_body_0B2xcvEN1L1fE_0v(
// CHECK-DAG: define {{.*}} @_ZZ14__do_expr_bodyB2ibvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIiEvvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIlEvvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1WIiE14__do_expr_bodyB2smEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1WIiE14__do_expr_bodyB3fldEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1WIcE14__do_expr_bodyB2smEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1WIcE14__do_expr_bodyB3fldEvEN1L1fEv(
