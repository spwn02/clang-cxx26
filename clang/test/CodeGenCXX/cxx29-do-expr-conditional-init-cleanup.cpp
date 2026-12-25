// RUN: %clang_cc1 -std=c++2d -emit-llvm -triple x86_64-linux-gnu -O0 -disable-O0-optnone -o - %s | FileCheck %s

// An init declaration of a do-expression lives until the end of the full-expression
// that contains the do-expression ([expr.do]). When the do-expression is one
// operand of ?:, && or ||, the declaration is only constructed if that operand is
// evaluated, so it is only destroyed then. Its destructor ran on every path, on
// storage that was never constructed, because the do-expression emission cleared
// the conditional-evaluation state for the init declarations as well as for the
// body.

struct T {
  int i;
  T(int);
  ~T();
};
struct Pair {
  int a, b;
  Pair(int, int);
  ~Pair();
};
int val(const T &);

// The destructor is guarded by a flag that is cleared before the branch, set where
// the init declaration is constructed, and tested where the full-expression ends.
// CHECK-LABEL: define {{.*}} @_Z11cond_scalarb(
// CHECK:       %[[X:.*]] = alloca %struct.T
// CHECK:       %[[FLAG:cleanup.cond.*]] = alloca i1
// CHECK:       store i1 false, ptr %[[FLAG]]
// CHECK:       br i1 {{.*}}, label %cond.true, label %cond.false
// CHECK:       cond.true:
// CHECK:       call void @_ZN1TC1Ei(ptr {{.*}} %[[X]], i32 {{.*}} 1)
// CHECK:       store i1 true, ptr %[[FLAG]]
// CHECK:       cond.end:
// CHECK:       %[[ACTIVE:.*]] = load i1, ptr %[[FLAG]]
// CHECK-NEXT:  br i1 %[[ACTIVE]], label %[[ACTION:.*]], label %[[DONE:.*]]
// CHECK:       [[ACTION]]:
// CHECK-NEXT:  call void @_ZN1TD1Ev(ptr {{.*}} %[[X]])
// CHECK:       ret i32
int cond_scalar(bool b) {
  return b ? (do[x = T{1}] { do_return val(x); }) : 0;
}

// CHECK-LABEL: define {{.*}} @_Z10and_scalarb(
// CHECK:       %[[FLAG:cleanup.cond.*]] = alloca i1
// CHECK:       store i1 false, ptr %[[FLAG]]
// CHECK:       br i1 {{.*}}, label %land.rhs, label %land.end
// CHECK:       land.rhs:
// CHECK:       store i1 true, ptr %[[FLAG]]
// CHECK:       land.end:
// CHECK:       %[[ACTIVE:.*]] = load i1, ptr %[[FLAG]]
// CHECK-NEXT:  br i1 %[[ACTIVE]],
// CHECK:       call void @_ZN1TD1Ev(
bool and_scalar(bool b) {
  return b && (do[x = T{1}] { do_return val(x) != 0; });
}

// CHECK-LABEL: define {{.*}} @_Z9or_scalarb(
// CHECK:       %[[FLAG:cleanup.cond.*]] = alloca i1
// CHECK:       store i1 false, ptr %[[FLAG]]
// CHECK:       br i1 {{.*}}, label %lor.end, label %lor.rhs
// CHECK:       lor.rhs:
// CHECK:       store i1 true, ptr %[[FLAG]]
// CHECK:       lor.end:
// CHECK:       %[[ACTIVE:.*]] = load i1, ptr %[[FLAG]]
// CHECK-NEXT:  br i1 %[[ACTIVE]],
// CHECK:       call void @_ZN1TD1Ev(
bool or_scalar(bool b) {
  return b || (do[x = T{1}] { do_return val(x) != 0; });
}

// An aggregate result is built by the aggregate emitter.
// CHECK-LABEL: define {{.*}} @_Z8cond_aggb(
// CHECK:       %[[FLAG:cleanup.cond.*]] = alloca i1
// CHECK:       store i1 false, ptr %[[FLAG]]
// CHECK:       cond.true:
// CHECK:       store i1 true, ptr %[[FLAG]]
// CHECK:       cond.end:
// CHECK:       load i1, ptr %[[FLAG]]
// CHECK:       call void @_ZN1TD1Ev(
Pair cond_agg(bool b) {
  return b ? (do[x = T{1}] { do_return Pair{val(x), 2}; }) : Pair{0, 0};
}

// A reference result goes through the lvalue path.
// CHECK-LABEL: define {{.*}} @_Z8cond_refbRi(
// CHECK:       %[[FLAG:cleanup.cond.*]] = alloca i1
// CHECK:       store i1 false, ptr %[[FLAG]]
// CHECK:       cond.true:
// CHECK:       store i1 true, ptr %[[FLAG]]
// CHECK:       cond.end:
// CHECK:       load i1, ptr %[[FLAG]]
// CHECK:       call void @_ZN1TD1Ev(
int &cond_ref(bool b, int &o) {
  return b ? (do[x = T{1}] -> int & { do_return o; }) : o;
}

// A void do-expression, as a statement.
// CHECK-LABEL: define {{.*}} @_Z9cond_voidb(
// CHECK:       %[[FLAG:cleanup.cond.*]] = alloca i1
// CHECK:       store i1 false, ptr %[[FLAG]]
// CHECK:       cond.true:
// CHECK:       store i1 true, ptr %[[FLAG]]
// CHECK:       call void @_ZN1TD1Ev(
void cond_void(bool b) {
  b ? (void)(do[x = T{1}] { val(x); }) : (void)0;
}

// Not conditional: the destructor is still called without a flag.
// CHECK-LABEL: define {{.*}} @_Z13unconditionalv(
// CHECK-NOT:   cleanup.cond
// CHECK:       call void @_ZN1TD1Ev(
int unconditional() {
  return (do[x = T{1}] { do_return val(x); });
}

// Locals of the body are not conditional just because the do-expression is: they
// are destroyed by the body's own scope, with no flag.
// CHECK-LABEL: define {{.*}} @_Z10body_localb(
// CHECK:       %[[LOCAL:.*]] = alloca %struct.T
// CHECK:       cond.true:
// CHECK:       call void @_ZN1TC1Ei(ptr {{.*}} %[[LOCAL]], i32 {{.*}} 2)
// CHECK-NOT:   cleanup.cond
// CHECK:       call void @_ZN1TD1Ev(ptr {{.*}} %[[LOCAL]])
// CHECK:       cond.end:
int body_local(bool b) {
  return b ? (do { T y{2}; do_return val(y); }) : 0;
}
