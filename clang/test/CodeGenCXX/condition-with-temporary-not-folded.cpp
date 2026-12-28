// RUN: %clang_cc1 -triple x86_64-unknown-linux-gnu -std=c++20 -emit-llvm -o - %s | FileCheck %s

// A condition whose value is known is replaced by the value, but not when the
// full-expression destroys a temporary of it: the call of the destructor was
// lost.

struct Guard {
  int &Count;
  int Value;
  constexpr Guard(int &Count, int Value) : Count(Count), Value(Value) {}
  constexpr ~Guard() { ++Count; }
  constexpr int value() const { return Value; }
};
int Count;

// CHECK-LABEL: define {{.*}} @_Z11conditionalv(
// CHECK:         call {{.*}} @_ZN5GuardD
int conditional() { return Guard(Count, 1).value() ? 5 : 6; }

// CHECK-LABEL: define {{.*}} @_Z11logical_andb(
// CHECK:         call {{.*}} @_ZN5GuardD
bool logical_and(bool b) { return Guard(Count, 1).value() && b; }

// CHECK-LABEL: define {{.*}} @_Z10logical_orb(
// CHECK:         call {{.*}} @_ZN5GuardD
bool logical_or(bool b) { return Guard(Count, 0).value() || b; }

// CHECK-LABEL: define {{.*}} @_Z9statementv(
// CHECK:         call {{.*}} @_ZN5GuardD
int statement() {
  if (Guard(Count, 1).value())
    return 1;
  return 2;
}

// A temporary with nothing to destroy does not stand in the way.
struct Plain {
  int Value;
  constexpr int value() const { return Value; }
};
// CHECK-LABEL: define {{.*}} @_Z5plainv(
// CHECK-NOT:     br i1
// CHECK:         ret i32 5
int plain() { return Plain{1}.value() ? 5 : 6; }
