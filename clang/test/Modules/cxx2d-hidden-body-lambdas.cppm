// The body of a match or a do-expression that is not in a function is in a
// function of its own that each body has, with the same name and type as the
// next. A lambda in two of them is two lambdas after a module round trip (they
// were merged as redeclarations of one function, and their definitions were
// said to be different definitions of one lambda), and the module that holds
// them can be compiled to an object file.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-module-interface %t/m.cppm -o %t/M.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu %t/M.pcm -emit-llvm -o - | FileCheck %s --check-prefix=MODULE --implicit-check-not=__do_expr_body
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=M=%t/M.pcm -emit-llvm -o - %t/u.cpp | FileCheck %s --check-prefix=USER --implicit-check-not=__do_expr_body
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-reduced-module-interface %t/m.cppm -o %t/R.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=M=%t/R.pcm -emit-llvm -o - %t/u.cpp | FileCheck %s --check-prefix=USER --implicit-check-not=__do_expr_body

// The lambdas of the variables that are not those of a match (here, of a
// do-expression) and those of the default arguments are numbered in the module,
// whatever the number of export declarations that hold them.
// MODULE-DAG: define {{.*}} @_ZNKW1M2l1MUlvE_clEv
// MODULE-DAG: define {{.*}} @_ZNKW1M2l2MUlvE_clEv
// MODULE-DAG: define {{.*}} @_ZNKW1MUlvE_clEv
// MODULE-DAG: define {{.*}} @_ZNKW1MUlvE0_clEv

// USER-DAG: define {{.*}} @_Z3usev
// USER-DAG: define {{.*}} @_ZNKW1MUlvE1_clEv
// USER-DAG: define {{.*}} @_ZNKW1MUlvE2_clEv

//--- m.cppm
export module M;
int rt(int);
export int l1 = match (rt(4)) -> int { case int x => [x] { return x * 2; }(); };
export int l2 = match (rt(4)) -> int { case int x => [&x] { return x + 1; }(); };
export int d1 = do { int t = rt(2); do_return [t] { return t * 3; }(); };
export int d2 = do { int t = rt(2); do_return [t] { return t * 5; }(); };
export int defaulted_a(int d = match (rt(4)) -> int { case int x => [x] { return x; }(); }) { return d; }
export int defaulted_b(int d = match (rt(4)) -> int { case int x => [&x] { return x + 1; }(); }) { return d; }
export template <class T> T vt = match (T(4)) -> T { case int x => [x] { return x + 1; }(); };
//--- u.cpp
import M;
int use() { return defaulted_a() + defaulted_b() + vt<int> + l1 + l2 + d1 + d2; }
