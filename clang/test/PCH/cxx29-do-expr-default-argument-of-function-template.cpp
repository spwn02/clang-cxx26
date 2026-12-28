// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -fpch-instantiate-templates -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o - %s | FileCheck %s

// What a do-expression or a match declares in the default argument of a
// function template is a local entity of each specialization that the default
// argument is used in, in the header and in the translation unit that includes
// it: the function that holds the body is the pattern of a function template
// that has no parameters of its own (a precompiled header writes it and reads it
// back), and its name has the specialization.

#ifndef HEADER
#define HEADER
template <class T> int f(int x = do { struct L { int g() const { return sizeof(T); } }; do_return L{}.g(); }) { return x; }
template <class T> int m(int x = match (1) -> int { case int q => do { enum E { v = sizeof(T) }; do_return v + q; }; }) { return x; }
inline int fromHeader = f<char>() + m<char>();
#else
int use() { return fromHeader + f<int>() + f<long>() + m<short>(); }
#endif

// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZ1fIcEiiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZ1fIiEiiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZZ1fIlEiiE14__do_expr_bodyvENK1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_Z1mIcEii(
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_Z1mIsEii(
