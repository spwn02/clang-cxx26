// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu %t/m.pcm -emit-llvm -o - | FileCheck %s --check-prefix=INTERFACE
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=m=%t/m.pcm -emit-llvm -o - %t/use.cpp | FileCheck %s --check-prefix=USE
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-reduced-module-interface %t/m.cppm -o %t/r.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=m=%t/r.pcm -emit-llvm -o - %t/use.cpp | FileCheck %s --check-prefix=USE

// A module interface that exports two variables whose initializers have a local
// class of the same name is compiled (to a module file, and to an object file),
// and so is one that exports inline variables that have them, and a variable
// that has two bodies: what a body declares is named by the variable that has
// it, and the module file keeps the names for the translation units that import
// the module and have the inline variables.

//--- m.cppm
export module m;
export int ia = do { struct L { int f() { return 1; } }; do_return L{}.f(); };
export int ib = do { struct L { int f() { return 2; } }; do_return L{}.f(); };
export inline int ja = do { struct L { int f() { return 3; } }; do_return L{}.f(); };
export inline int jb = do { struct L { int f() { return 4; } }; do_return L{}.f(); };
export inline int jc = do { struct L { int f() { return 5; } }; do_return L{}.f(); } +
                       do { struct L { int f() { return 6; } }; do_return L{}.f(); };

export template <class T> inline int vt = do { struct L { int f() { return sizeof(T); } }; do_return L{}.f(); };
export template <class T> struct W {
  static inline int sm = do { struct L { int f() { return 10 + sizeof(T); } }; do_return L{}.f(); };
  int fld = do { struct L { int f() { return 20 + sizeof(T); } }; do_return L{}.f(); };
};

//--- use.cpp
import m;
int use() { return ia + ib + ja + jb + jc + vt<int> + W<int>::sm + W<int>{}.fld; }

// INTERFACE-DAG: define {{.*}} @_ZZW1m14__do_expr_bodyB2iavEN1L1fEv(
// INTERFACE-DAG: define {{.*}} @_ZZW1m14__do_expr_bodyB2ibvEN1L1fEv(
// INTERFACE-DAG: define {{.*}} @_ZZW1m14__do_expr_bodyB2javEN1L1fEv(
// INTERFACE-DAG: define {{.*}} @_ZZW1m14__do_expr_bodyB2jbvEN1L1fEv(
// INTERFACE-DAG: define {{.*}} @_ZZW1m14__do_expr_bodyB2jcvEN1L1fEv(
// INTERFACE-DAG: define {{.*}} @_ZZW1m16__do_expr_body_0B2jcvEN1L1fE_0v(

// What the importing translation unit calls (the inline variables are
// initialized in it) has the names that the interface has.
// USE-DAG: {{(define|declare)}} {{.*}} @_ZZW1m14__do_expr_bodyB2javEN1L1fEv(
// USE-DAG: {{(define|declare)}} {{.*}} @_ZZW1m14__do_expr_bodyB2jbvEN1L1fEv(
// USE-DAG: {{(define|declare)}} {{.*}} @_ZZW1m14__do_expr_bodyB2jcvEN1L1fEv(
// USE-DAG: {{(define|declare)}} {{.*}} @_ZZW1m16__do_expr_body_0B2jcvEN1L1fE_0v(
// The specializations that the importing translation unit makes have the module
// of the template in their names, and the arguments.
// USE-DAG: define linkonce_odr {{.*}} @_ZZW1m14__do_expr_bodyB2vtIiEvvEN1L1fEv(
// USE-DAG: define linkonce_odr {{.*}} @_ZZNW1m1WIiE14__do_expr_bodyB2smEvEN1L1fEv(
// USE-DAG: define linkonce_odr {{.*}} @_ZZNW1m1WIiE14__do_expr_bodyB3fldEvEN1L1fEv(
