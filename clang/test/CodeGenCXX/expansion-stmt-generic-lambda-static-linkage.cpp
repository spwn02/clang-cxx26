// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A generic lambda in an expansion statement of an inline function is the same one
// in each translation unit, and so is a static variable in it.
inline int f() {
  int s = 0;
  template for (constexpr int i : {0, 1}) {
    auto g = [](auto x) { static int n = 0; return ++n; };
    s += g(1);
  }
  return s;
}
int use() { return f(); }
// CHECK-DAG: @_ZZZ1fvENKUlT_E_clIiEEDaS_E1n = linkonce_odr global i32 0, comdat
// CHECK-DAG: @_ZZZ1fvENKUlT_E0_clIiEEDaS_E1n = linkonce_odr global i32 0, comdat
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZZ1fvENKUlT_E_clIiEEDaS_(
// CHECK-DAG: define linkonce_odr {{.*}}i32 @_ZZ1fvENKUlT_E0_clIiEEDaS_(

// One in a function with internal linkage is not.
static int h() {
  template for (constexpr int i : {0}) {
    return [](auto x) { static int n = 0; return ++n; }(1);
  }
  return 0;
}
int use2() { return h(); }
// CHECK-DAG: define internal {{.*}}i32 @_ZZL1hvENKUlT_E_clIiEEDaS_(
