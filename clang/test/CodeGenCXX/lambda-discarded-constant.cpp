// RUN: %clang_cc1 -std=c++11 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The operand of a discarded-value expression does not odr-use a variable: a
// lambda does not capture it, with or without a capture-default.

struct Q { int x; };
int global;

// CHECK-LABEL: define {{.*}}@_Z8discardsv(
// CHECK: }
void discards() {
  const int a = 3, b = 7;
  constexpr Q q{1};
  const int &r = global;
  [&] { (void)a; }();
  [=] { (void)a; }();
  [&] { a; }();
  [&] { a, b; }();
  [&] { (void)q.x; }();
  [&] { (void)q; }();
  [&] { (void)r; }();
  [&] { [&] { (void)a; }(); }();
  [&] { for (;; a, b) return; }();
}

// CHECK-LABEL: define {{.*}}@"_ZZ5commavENK3$_0clEv"(
// CHECK: ret i32 3
int comma() {
  const int a = 3, b = 7;
  return [&] { return (a, b) - 4; }();
}

// CHECK-LABEL: define {{.*}}@"_ZZ11conditionalbENK3$_0clEv"(
// CHECK: ret i32 5
int conditional(bool c) {
  const int a = 3, b = 7;
  return [&] { return (c ? a : b, 5); }();
}
