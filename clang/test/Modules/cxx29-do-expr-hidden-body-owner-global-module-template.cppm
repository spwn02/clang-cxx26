// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -emit-module-interface %t/a.cppm -o %t/a.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -emit-module-interface %t/b.cppm -o %t/b.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t %t/a.pcm -emit-llvm -o - | FileCheck %s --check-prefix=A
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t %t/b.pcm -emit-llvm -o - | FileCheck %s --check-prefix=B
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -fmodule-file=a=%t/a.pcm -fmodule-file=b=%t/b.pcm -emit-llvm -o - %t/u.cpp | FileCheck %s --check-prefix=U

// Two modules that have the same header in their global module fragment, and
// make each a specialization of a variable template of it: the specialization
// is one entity for both (it has no module in its name), and so are the
// functions of the body of its initializer, and the local class that the body
// declares. The importing translation unit that merges the declarations of the
// header from both modules has them once.

//--- vt.h
#pragma once
template <class T> inline int vt = do { struct L { int f() { return sizeof(T); } }; do_return L{}.f(); };
template <class T> inline int vt<T *> = do { struct L { int f() { return 100 + sizeof(T); } }; do_return L{}.f(); };
inline int hx = do { struct L { int f() { return 7; } }; do_return L{}.f(); };
template <class T> struct W { static inline int sm = do { struct L { int f() { return 10 + sizeof(T); } }; do_return L{}.f(); }; };

//--- a.cppm
module;
#include "vt.h"
export module a;
export int fa() { return vt<long> + vt<char *> + hx + W<long>::sm; }

//--- b.cppm
module;
#include "vt.h"
export module b;
export int fb() { return vt<long> + vt<char *> + hx + W<short>::sm; }

//--- u.cpp
#include "vt.h"
import a;
import b;
int use() { return fa() + fb() + vt<int> + vt<short *> + hx; }

// A-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIlEvvEN1L1fEv(
// A-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB{{[0-9]+}}vtP{{[0-9A-F]+}}IcEvvEN1L1fEv(
// A-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2hxvEN1L1fEv(
// A-DAG: define linkonce_odr {{.*}} @_ZZN1WIlE14__do_expr_bodyB2smEvEN1L1fEv(
// B-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIlEvvEN1L1fEv(
// B-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB{{[0-9]+}}vtP{{[0-9A-F]+}}IcEvvEN1L1fEv(
// B-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2hxvEN1L1fEv(
// B-DAG: define linkonce_odr {{.*}} @_ZZN1WIsE14__do_expr_bodyB2smEvEN1L1fEv(
// U-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB2vtIiEvvEN1L1fEv(
// U-DAG: define linkonce_odr {{.*}} @_ZZ14__do_expr_bodyB{{[0-9]+}}vtP{{[0-9A-F]+}}IsEvvEN1L1fEv(
