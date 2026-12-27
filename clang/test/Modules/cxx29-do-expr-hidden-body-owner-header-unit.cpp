// RUN: rm -rf %t && mkdir %t && split-file %s %t && cd %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -w -fmodule-name=hu.h -emit-header-unit -xc++-user-header hu.h -o hu.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -w -fmodule-file=hu.pcm -emit-llvm -o - u.cpp | FileCheck %s

// The bodies of the declarations of a header unit have the names that they have
// when the header is included, and the body of the translation unit that
// imports it, which comes after the import, is not one of them.

//--- hu.h
#define BODY(k) do { struct L { int f() { return k; } }; do_return L{}.f(); }
inline int xa = BODY(10);
namespace N { inline int xb = BODY(20); }
template <class T> inline int vt = BODY(30);
struct S { static inline int sm = BODY(40); int fld = BODY(50); };
inline int ua() { return xa + N::xb + vt<int> + S::sm + S{}.fld; }

//--- u.cpp
import "hu.h";
inline int own = do { struct L { int f() { return 99; } }; do_return L{}.f(); };
int use() { return ua() + own + vt<long>; }

// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2xavEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1N14__do_expr_bodyB2xbEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIiEvvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIlEvvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1S14__do_expr_bodyB2smEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZN1S14__do_expr_bodyB3fldEvEN1L1fEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB3ownvEN1L1fEv(
