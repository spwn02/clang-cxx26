// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O1 -disable-llvm-passes -emit-llvm -o - %s | FileCheck %s

// A temporary of the subject lives until the end of the full-expression that
// the match is in ([class.temporary]), also if the subject is a constant
// expression: what a pattern binds to it is valid in the guard and the handler.

constexpr const int &id(const int &n) { return n; }
int use(const int &);

// CHECK-LABEL: define {{.*}}@_Z7bindingv(
// CHECK: store i32 3, ptr %ref.tmp
// CHECK: call {{.*}}@_Z2idRKi(
// CHECK-NOT: call {{.*}}@_Z2idRKi(
// CHECK-NOT: lifetime.end{{.*}}%ref.tmp
// CHECK: call {{.*}}@_Z3useRKi(
// CHECK: lifetime.end{{.*}}%ref.tmp
// CHECK: }
int binding() {
  return match (id(3)) { case const int &m => use(m); };
}

// The subject is evaluated once.
// CHECK-LABEL: define {{.*}}@_Z4armsv(
// CHECK: call {{.*}}@_Z2idRKi(
// CHECK-NOT: call {{.*}}@_Z2idRKi(
// CHECK: }
int arms() {
  return match (id(3)) {
    case 1 => 1;
    case const int &m if (use(m)) => 2;
    case _ => 3;
  };
}

static_assert(match (id(3)) { case 1 => 1; case const int &m => m; } == 3);

// What the subject refers to is still a constant.
template <int N> struct S { static constexpr int value = N; };
int constant() {
  return match (id(3)) { case const auto m => S<m>::value; };
}
int constantReference() {
  return match (id(3)) { case constexpr int m => S<m>::value; };
}
