// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -disable-llvm-passes -o - %s | FileCheck %s

// The contract of a function with a deduced return type is made again when the
// type is known. A fold-expression in a lambda of the predicate can name a pack
// of structured bindings of the result, which has no elements before that, and
// one of a parameter, which has them: both are expanded then.

struct P { int a, b; };

template <class X> auto same(const X q)
    post(r : [&] {
      auto [...xs] = r;
      auto [...ys] = q;
      return ((xs == ys) && ...);
    }()) {
  return q;
}

template <class X> auto parameter_first(const X q)
    post(r : [&] {
      auto [...ys] = q;
      auto [...xs] = r;
      return ((xs * 2 == ys + ys) && ...);
    }()) {
  return q;
}

void use() {
  same(P{1, 2});
  parameter_first(P{1, 2});
}
// CHECK-LABEL: define {{.*}} @_Z4sameI1PEDaT_(
// CHECK: call {{.*}} i1 @_ZZ4sameI1PEDaT_ENKUlv{{.*}}_clEv(
// CHECK-LABEL: define {{.*}} @_Z15parameter_firstI1PEDaT_(
// CHECK: call {{.*}} i1 @_ZZ15parameter_firstI1PEDaT_ENKUlv{{.*}}_clEv(
