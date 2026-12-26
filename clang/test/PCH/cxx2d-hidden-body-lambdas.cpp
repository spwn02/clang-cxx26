// The body of a match or of a do-expression that is not in a function is in a
// function of its own, with the same name and type as the one of the next body.
// A lambda in two of them is two lambdas after a precompiled header round trip:
// the functions were merged as redeclarations of one function, and what the
// second one held was said to be another definition of the first lambda ("has
// different definitions in different modules"), when the code was generated.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -x c++-header -emit-pch -o %t/h.pch %t/h.h
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -include-pch %t/h.pch -emit-llvm -o - %t/u.cpp | FileCheck %s --implicit-check-not=__do_expr_body
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -include-pch %t/h.pch -emit-llvm -o - /dev/null -x c++ | FileCheck %s --check-prefix=EMPTY --implicit-check-not=__do_expr_body
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fpch-instantiate-templates -x c++-header -emit-pch -o %t/h2.pch %t/h.h
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -include-pch %t/h2.pch -emit-llvm -o - %t/u.cpp | FileCheck %s --implicit-check-not=__do_expr_body

// Each lambda has a closure type of its own, and a call operator that is
// generated: the variables and the members that a match or a do-expression
// initializes have the lambdas that are named by them (the variables, the
// members, the templates), and those of the default arguments of functions are
// numbered where they are mangled, as those of plain lambdas are.
// CHECK-DAG: define {{.*}} @_Z3usev
// CHECK-DAG: define {{.*}} @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define {{.*}} @"_ZNK3$_{{[0-9]+}}clEv"
// CHECK-DAG: define {{.*}} @_ZNK2d1MUlvE_clEv
// CHECK-DAG: define {{.*}} @_ZNK2d2MUlvE_clEv
// CHECK-DAG: define {{.*}} @_ZNK1S1aMUlvE_clEv
// CHECK-DAG: define {{.*}} @_ZNK1S1bMUlvE_clEv
// CHECK-DAG: define {{.*}} @_ZNK2vtIiEMUlvE_clEv
// CHECK-DAG: define {{.*}} @_ZNK2wtIiEMUlvE_clEv
// CHECK: define internal void @_GLOBAL__sub_I_

// EMPTY-DAG: define {{.*}} @"_ZNK3$_{{[0-9]+}}clEv"
// EMPTY: define internal void @_GLOBAL__sub_I_

//--- h.h
int rt(int);
int l1 = match (rt(4)) -> int { case int x => [x] { return x * 2; }(); };
int l2 = match (rt(4)) -> int { case int x => [&x] { return x + 1; }(); };
inline int d1 = do { int t = rt(2); do_return [t] { return t * 3; }(); };
inline int d2 = do { int t = rt(2); do_return [t] { return t * 5; }(); };
inline int f(int d = match (rt(4)) -> int { case int x => [x] { return x; }(); }) { return d; }
inline int g(int d = match (rt(4)) -> int { case int x => [&x] { return x + 1; }(); }) { return d; }
struct S {
  int a = match (rt(4)) -> int { case int x => [x] { return x; }(); };
  int b = do { do_return [] { return 2; }(); };
};
template <class T> T vt = match (rt(4)) -> T { case int x => [x] { return x; }(); };
template <class T> T wt = match (rt(4)) -> T { case int x => [x] { return x + 1; }(); };
//--- u.cpp
int use() { S s; return f() + g() + s.a + s.b + vt<int> + wt<int> + l1 + l2 + d1 + d2; }
