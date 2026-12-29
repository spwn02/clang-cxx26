// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O0 -fsanitize=address -fsanitize-address-use-after-scope -disable-llvm-passes -emit-llvm %s -o - | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -O1 -disable-llvm-passes -emit-llvm %s -o - | FileCheck %s

// The storage of the subject ends behind the else branch, also where the markers
// of the lifetime are made for AddressSanitizer only: it reported a use of the
// object in the else branch.
struct T { int v, w; };
T mk(int);
bool keep(const T &);
int use();
// CHECK-LABEL: define{{.*}} i32 @_Z1fv(
// CHECK: call void @llvm.lifetime.start.p0({{.*}}[[TMP:%ref.tmp[0-9]*]])
// CHECK: case.condition.failed:
// CHECK: store i1 {{.*}}, ptr %subject.cleanup.deferred
// CHECK: if.else:
// CHECK: call noundef i32 @_Z3usev(
// CHECK: if.end:
// CHECK: load i1, ptr %subject.cleanup.deferred
// CHECK: call void @llvm.lifetime.end.p0({{.*}}[[TMP]])
// CHECK: ret i32
int f() {
  int r = 0;
  if (case const T &t = mk(3) and keep(t)) {} else { r = use(); }
  return r;
}
