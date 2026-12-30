// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm %s -o - | FileCheck %s

// The guard that selects an arm of a constexpr match is not evaluated again
// when the match is executed, and a guard that is a constant does not need a
// constant subject.

constexpr bool ce() { if consteval { return true; } return false; }
constexpr bool even(int n) { return n % 2 == 0; }

// CHECK-LABEL: define {{.*}}i32 @_Z1av(
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: br i1 true, label %match.select.action
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: ret i32
int a() { return match constexpr (3) -> int { case 3 if (ce()) => 3; case _ => 0; }; }

// CHECK-LABEL: define {{.*}}i32 @_Z1bv(
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: br i1 true, label %match.select.action
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: ret i32
int b() { return match constexpr (4) -> int { case int m if (ce() && even(m)) => m; case _ => 0; }; }

// CHECK-LABEL: define {{.*}}i32 @_Z1cv(
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: br i1 true, label %match.select.action
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: ret i32
int c() { int r = 0; match constexpr (3) { case _ if (ce()) => r = 3; case _ => r = 4; } return r; }

// CHECK-LABEL: define {{.*}}i32 @_Z1gIiEiT_(
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: br i1 true, label %match.select.action
// CHECK-NOT: {{call.*(_Z2cev|_Z4eveni)}}
// CHECK: ret i32
template <class T> int g(T v) {
  return match constexpr (v) -> int { case auto m if (sizeof(m) == 4) => m; case auto m => m + 1; };
}
template int g(int);

// The variable of a guard has its value of the execution in the test, too.
// CHECK-LABEL: define {{.*}}i32 @_Z1dv(
// CHECK-NOT: store i32 1,
// CHECK: store i32 8,
// CHECK: ret i32
int d() { return match constexpr (3) -> int { case int m if (int q = ce() ? 7 : 8; q == 7) => 1; case _ if (int q = ce() ? 7 : 8; q == 8) => 8; case _ => 2; }; }
