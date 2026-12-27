// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -emit-llvm -o - %t/one.cpp | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -I %t -emit-llvm -o - %t/two.cpp | FileCheck %s

// A lambda in the body of a do-expression that is the initializer of an inline
// variable is a lambda of that variable (its closure type is numbered by it,
// and is the same for every translation unit that has the variable), and what
// is declared in the lambda belongs to its call operator: a do-expression in
// the lambda is a context of its own, which the numbering of the lambdas of the
// variable does not reach into.

//--- h1.h
inline int a = do {
  auto l = [] { return do { auto m = [] { static int s = 1; return ++s; }; do_return m(); }; };
  do_return l();
};
namespace N {
inline int c = do {
  auto l = [] { static int s = 20; return ++s; };
  auto k = [] { static int s = 30; return ++s; };
  do_return l() + k();
};
}

//--- h2.h
inline int b = do {
  auto l = [] { return do { auto m = [] { static int s = 10; return ++s; }; do_return m(); }; };
  do_return l();
};
struct S {
  static inline int sm = do {
    auto l = [] { static int s = 40; return ++s; };
    do_return l();
  };
  int fld = do {
    auto l = [] { static int s = 50; return ++s; };
    do_return l();
  };
};

//--- one.cpp
#include "h1.h"
#include "h2.h"
int use() { return a + b + N::c + S::sm + S{}.fld; }

//--- two.cpp
inline int lead = do { auto l = [] { return 99; }; do_return l(); };
#include "h2.h"
#include "h1.h"
int use() { return lead + a + b + N::c + S::sm + S{}.fld; }

// CHECK-DAG: define linkonce_odr {{.*}} @_ZNK1aMUlvE_clEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZNK1aMUlvE_clEvENKUlvE_clEv(
// CHECK-DAG: @_ZZZNK1aMUlvE_clEvENKUlvE_clEvE1s = linkonce_odr
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNK1bMUlvE_clEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZZNK1bMUlvE_clEvENKUlvE_clEv(
// CHECK-DAG: @_ZZZNK1bMUlvE_clEvENKUlvE_clEvE1s = linkonce_odr
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNK1N1cMUlvE_clEv(
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNK1N1cMUlvE0_clEv(
// CHECK-DAG: @_ZZNK1N1cMUlvE_clEvE1s = linkonce_odr
// CHECK-DAG: @_ZZNK1N1cMUlvE0_clEvE1s = linkonce_odr
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNK1S2smMUlvE_clEv(
// CHECK-DAG: @_ZZNK1S2smMUlvE_clEvE1s = linkonce_odr
// CHECK-DAG: define linkonce_odr {{.*}} @_ZNK1S3fldMUlvE_clEv(
// CHECK-DAG: @_ZZNK1S3fldMUlvE_clEvE1s = linkonce_odr
