// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++29 -O0 %t/a.cpp %t/b.cpp -o %t/o0
// RUN: %t/o0
// RUN: %clangxx -std=c++29 -O2 %t/a.cpp %t/b.cpp -o %t/o2
// RUN: %t/o2
// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %t/a.cpp | FileCheck %s

// A static local variable of a lambda that is in the do-expression or the match
// of the initializer of a variable at namespace scope or in a class is the one
// that the lambda of the variable written without the do-expression has: it has
// the linkage of the lambda (the variable is inline: external, shared by the
// translation units), not the internal linkage of a function that is not
// inline. The body of a do-expression or a match at that scope is a hidden
// function, and the linkage of what is declared in a lambda is that of the
// function the lambda is in, which is not the hidden one but the variable. Each
// translation unit had a variable of its own, and the count of the calls was
// one per translation unit. The values are computed by hand: the two calls in
// a.cpp count 1 and 2, the call in b.cpp is the third.

//--- h.h
// Each lambda counts its calls in a static local of its own.
inline auto lam_do = do { do_return [] { static int t = 0; return ++t; }; };
inline auto lam_match = match (0) { case _ => [] { static int t = 0; return ++t; }; };
inline auto lam_plain = [] { static int t = 0; return ++t; };
// A member function of a local class of a lambda has a static local.
inline auto cls_do = do { do_return [] { struct L { static int count() { static int t = 0; return ++t; } }; return L::count(); }; };
inline auto cls_plain = [] { struct L { static int count() { static int t = 0; return ++t; } }; return L::count(); };
// The initializer of a variable template, of a static data member and of a
// default member initializer.
template <class T> inline auto lam_var = do { do_return [] { static int t = 0; return ++t; }; };
struct S {
  static inline auto lam_static = do { do_return [] { static int t = 0; return ++t; }; };
  int next = do { do_return [] { static int t = 0; return ++t; }(); };
};

//--- a.cpp
#include "h.h"
int b_values(int *);
int main() {
  S s;
  int a[] = {lam_do(),    lam_do(),    lam_match(), lam_match(), lam_plain(),
             lam_plain(), cls_do(),    cls_do(),    cls_plain(), cls_plain(),
             lam_var<int>(), lam_var<int>(), S::lam_static(), S::lam_static(),
             s.next};
  // Each counter counts 1, 2 here.
  for (int i = 0; i != 14; ++i)
    if (a[i] != i % 2 + 1)
      return 1 + i;
  if (a[14] != 1)
    return 15;
  // The call that each counter has in b.cpp is its third, and the second
  // construction of an S is the second.
  int b[8];
  b_values(b);
  const int expected[8] = {3, 3, 3, 3, 3, 3, 3, 2};
  for (int i = 0; i != 8; ++i)
    if (b[i] != expected[i])
      return 20 + i;
  return 0;
}

//--- b.cpp
#include "h.h"
int b_values(int *r) {
  S s;
  r[0] = lam_do();
  r[1] = lam_match();
  r[2] = lam_plain();
  r[3] = cls_do();
  r[4] = cls_plain();
  r[5] = lam_var<int>();
  r[6] = S::lam_static();
  r[7] = s.next;
  return 8;
}

// The static locals are shared: linkonce_odr, not internal.
// CHECK-NOT: = internal global i32
// CHECK-DAG: @_ZZNK6lam_doMUlvE_clEvE1t = linkonce_odr
// CHECK-DAG: @_ZZNK9lam_matchMUlvE_clEvE1t = linkonce_odr
// CHECK-DAG: @_ZZNK9lam_plainMUlvE_clEvE1t = linkonce_odr
// CHECK-DAG: @_ZZZNK6cls_doMUlvE_clEvEN1L5countEvE1t = linkonce_odr
// CHECK-DAG: @_ZZZNK9cls_plainMUlvE_clEvEN1L5countEvE1t = linkonce_odr
// CHECK-DAG: @_ZZNK7lam_varIiEMUlvE_clEvE1t = linkonce_odr
// CHECK-DAG: @_ZZNK1S10lam_staticMUlvE_clEvE1t = linkonce_odr
