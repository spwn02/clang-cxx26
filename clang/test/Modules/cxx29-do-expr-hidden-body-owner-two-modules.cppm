// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-module-interface %t/m1.cppm -o %t/m1.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-module-interface %t/m2.cppm -o %t/m2.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=m1=%t/m1.pcm -emit-llvm -o - %t/u1.cpp | FileCheck %s --check-prefix=U1
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=m2=%t/m2.pcm -emit-llvm -o - %t/u2.cpp | FileCheck %s --check-prefix=U2


// Two modules that have a variable template of one name, and a class template
// with a static data member of one name, each with a body in its initializer
// that declares a local class of one name: a program that has the
// specializations of both has two functions of the bodies, and each is the
// one of its module.

//--- m1.cppm
export module m1;
export template <class T> inline int vt = do { struct L { int f() { return 1000 + sizeof(T); } }; do_return L{}.f(); };
export template <class T> struct W {
  static inline int sm = do { struct L { int f() { return 1500 + sizeof(T); } }; do_return L{}.f(); };
};

//--- m2.cppm
export module m2;
export template <class T> inline int vt = do { struct L { int f() { return 2000 + sizeof(T); } }; do_return L{}.f(); };
export template <class T> struct W {
  static inline int sm = do { struct L { int f() { return 2500 + sizeof(T); } }; do_return L{}.f(); };
};

//--- u1.cpp
import m1;
int u1() { return vt<int> + W<int>::sm; }

//--- u2.cpp
import m2;
int u2() { return vt<int> + W<int>::sm; }

// U1-DAG: define linkonce_odr {{.*}} @_ZZW2m114__do_expr_bodyB2vtIiEvvEN1L1fEv(
// U1-DAG: define linkonce_odr {{.*}} @_ZZNW2m11WIiE14__do_expr_bodyB2smEvEN1L1fEv(
// U2-DAG: define linkonce_odr {{.*}} @_ZZW2m214__do_expr_bodyB2vtIiEvvEN1L1fEv(
// U2-DAG: define linkonce_odr {{.*}} @_ZZNW2m21WIiE14__do_expr_bodyB2smEvEN1L1fEv(
