// RUN: %clang_cc1 -std=c++2d -fopenmp -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -fopenmp-simd -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=SIMD

// A directive with a reduction (or task reduction, or mapper) clause in the
// handler of a case condition. The condition is expanded when the function is
// parsed, once for each alternative of its or-pattern, and the expansion is
// the code of the function transformed again: the clauses of the directive are
// already analyzed then, they hold the reduction operations and the mappers
// and no longer the names that were looked up, and the clauses that the
// analysis made (the data-sharing of the task) are made again.

struct P { int a, b; };
struct S { int x; };

#pragma omp declare reduction(plus : S : omp_out.x += omp_in.x) initializer(omp_priv = S{0})
#pragma omp declare mapper(S s) map(s.x)

// CHECK-LABEL: define {{.*}}i32 @_Z3sum1P
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(ptr @{{.*}}, i32 2, ptr @_Z3sum1P.omp_outlined,
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(ptr @{{.*}}, i32 2, ptr @_Z3sum1P.omp_outlined.1,
// CHECK-LABEL: define internal void @_Z3sum1P.omp_outlined(
// CHECK: call i32 @__kmpc_reduce_nowait(
// CHECK-LABEL: define internal void @_Z3sum1P.omp_outlined.1(
// CHECK: call i32 @__kmpc_reduce_nowait(
int sum(P p) {
  int sum = 0;
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp parallel reduction(+ : sum)
    { sum += v; }
    return sum;
  }
  return -1;
}

// CHECK-LABEL: define {{.*}}i32 @_Z7maximum1P
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(
int maximum(P p) {
  int m = 0;
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp parallel reduction(max : m)
    { if (v > m) m = v; }
    return m;
  }
  return -1;
}

// SIMD-LABEL: define {{.*}}i32 @_Z4simd1PPi
// SIMD: llvm.loop
int simd(P p, int *a) {
  int sum = 0;
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp simd reduction(+ : sum)
    for (int i = 0; i < 4; ++i) sum += a[i] + v;
    return sum;
  }
  return -1;
}

// CHECK-LABEL: define {{.*}}i32 @_Z4task1P
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(
// CHECK-LABEL: define internal void @_Z4task1P.omp_outlined(
// CHECK: call ptr @__kmpc_taskred_init(
// CHECK: call ptr @__kmpc_omp_task_alloc(
// CHECK-LABEL: define internal void @_Z4task1P.omp_outlined.
// CHECK: call ptr @__kmpc_taskred_init(
// CHECK: call ptr @__kmpc_omp_task_alloc(
int task(P p) {
  int sum = 0;
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp parallel
#pragma omp single
#pragma omp taskgroup task_reduction(+ : sum)
    {
#pragma omp task in_reduction(+ : sum)
      sum += v;
    }
    return sum;
  }
  return -1;
}

// A declared reduction.
// CHECK-LABEL: define {{.*}}i32 @_Z8declared1P
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(
// CHECK: call void (ptr, i32, ptr, ...) @__kmpc_fork_call(
// CHECK-LABEL: define internal void @.omp_combiner.(
// CHECK-LABEL: define internal void @.omp_initializer.(
int declared(P p) {
  S s{0};
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp parallel reduction(plus : s)
    { s.x += v; }
    return s.x;
  }
  return -1;
}

// A map clause, with a declared mapper.
// CHECK-LABEL: define {{.*}}i32 @_Z6mapper1P
// CHECK-LABEL: define internal void @__omp_offloading_{{.*}}__Z6mapper1P_l{{[0-9]+}}(
// CHECK-LABEL: define internal void @__omp_offloading_{{.*}}__Z6mapper1P_l{{[0-9]+}}.
int mapper(P p) {
  S s{0};
  if (case [0, int v] or [int v, 0] = p) {
#pragma omp target map(tofrom : s)
    { s.x += v; }
    return s.x;
  }
  return -1;
}
