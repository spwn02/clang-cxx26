// REQUIRES: x86-registered-target
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The init-statement of an expansion statement is evaluated once, in the
// function: what it declares and names are the function's. It was taken for a
// part of the (dependent) statement: nothing that it named was used, a lambda in
// the body did not capture what it declared, and the code generator asserted.

struct D {
  int v;
  D(int);
  ~D();
};
void use(int);

// CHECK-LABEL: define {{.*}} @_Z5plaini(
// CHECK: %q = alloca i32
// CHECK: [[A:%.*]] = load i32, ptr %a.addr
// CHECK-NEXT: store i32 [[A]], ptr %q
// CHECK: expand.nxt.0:
// CHECK: load i32, ptr %q
// CHECK: expand.nxt.1:
// CHECK: load i32, ptr %q
int plain(int a) {
  int s = 0;
  template for (int q = a; auto x : {1, 2}) { s += q; }
  return s;
}

// The object is made once, in front of the elements, and destroyed after them.
// CHECK-LABEL: define {{.*}} @_Z6objecti(
// CHECK: call void @_ZN1DC1Ei(
// CHECK-NOT: call void @_ZN1DC1Ei(
// CHECK: call void @_Z3usei(
// CHECK: call void @_Z3usei(
// CHECK: call void @_ZN1DD1Ev(
// CHECK: ret void
void object(int a) {
  template for (D d(a); auto x : {1, 2}) { use(d.v + x); }
}

// CHECK-LABEL: define {{.*}} @_Z10expressioni(
// CHECK: store i32 5, ptr %a.addr
// CHECK: expand.nxt.0:
int expression(int a) {
  int s = 0;
  template for (a = 5; auto x : {1, 2}) { s += a; }
  return s;
}

// CHECK-LABEL: define {{.*}} @_Z7capturei(
// CHECK: expand.nxt.0:
// CHECK: getelementptr inbounds nuw %class.anon{{.*}}, ptr %l, i32 0, i32 0
// CHECK: store ptr %q
// CHECK: expand.nxt.1:
// CHECK: store ptr %q
int capture(int a) {
  int s = 0;
  template for (int q = a; auto x : {1, 2}) { auto l = [&] { return ++q; }; s += l(); }
  return s;
}
