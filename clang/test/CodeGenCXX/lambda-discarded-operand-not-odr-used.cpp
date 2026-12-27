// RUN: %clang_cc1 -std=c++17 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A variable of the enclosing function that a lambda without a capture default
// names as the operand of a discarded-value expression is not odr-used
// ([basic.def.odr]), and so it is not captured: the lambda is valid, and the
// code generated for the name has no variable to take the address of. It
// asserted ("DeclRefExpr for Decl not entered in LocalDeclMap?").

struct S { int x; };

// CHECK-LABEL: define {{.*}} @_Z1fi1S(
// CHECK: call void @"_ZZ1fi1SENK3$_0clEv"(
// CHECK: call void @"_ZZ1fi1SENK3$_1clEv"(
// CHECK: call void @"_ZZ1fi1SENK3$_2clEv"(
void f(int q, S s) {
  [] { (void)q; }();
  [] { (void)s.x; }();
  [] { (void)s; }();
}

// The body of the lambda has an address for the name, and reads nothing.
// CHECK-LABEL: define internal void @"_ZZ1fi1SENK3$_0clEv"(
// CHECK: %nonodr.use = alloca i32
// CHECK-NOT: load i32
// CHECK: ret void
