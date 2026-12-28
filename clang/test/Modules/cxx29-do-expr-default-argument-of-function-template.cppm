// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-module-interface %t/M.cppm -o %t/M.pcm
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -fmodule-file=M=%t/M.pcm -emit-llvm %t/U.cpp -o - | FileCheck %s

// What a do-expression or a match declares in the default argument of a
// function template that a module exports is a local entity of each
// specialization that the default argument is used in, in the module and in the
// translation unit that imports it.

// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZW1M1fIiEiiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZW1M1fIlEiiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZW1M1fIcEiiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_ZW1M1mIsEii(
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_ZW1M1mIcEii(

//--- M.cppm
export module M;
export template <class T> int f(int x = do { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); }) { return x; }
export template <class T> int m(int x = match (1) -> int { case int q => do { enum E { v = sizeof(T) }; do_return v + q; }; }) { return x; }
export inline int fromM = f<char>() + m<char>();

//--- U.cpp
import M;
int use() { return f<int>() + f<long>() + m<short>() + fromM; }
