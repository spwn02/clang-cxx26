// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-unknown -O0 -emit-llvm %s -o - | FileCheck %s

// A match whose explicit result type names a template parameter generates code
// for each instantiation with the substituted type.

template <class T>
T pick(int n, T a, T b) {
  return match (n) -> T { case 0 => a; case _ => b; };
}

template <class T> struct Box { T v; };

template <class T>
Box<T> boxed(int n, T a) {
  return match (n) -> Box<T> { case 0 => Box<T>{a}; case _ => Box<T>{}; };
}

template <class R>
R widen(int n) {
  return match (n) -> R { case 0 => 1; case _ => 2; };
}

// A generic lambda in a function template, called with the template's type.
template <class T>
T through_lambda(T a) {
  auto l = [](auto u) { return match (0) -> decltype(u) { case _ => u; }; };
  return l(a);
}

// CHECK-LABEL: define {{.*}}i32 @_Z7use_intiii(
int use_int(int n, int a, int b) { return pick(n, a, b); }
// CHECK-LABEL: define {{.*}}i32 @_Z4pickIiET_iS0_S0_(
// CHECK: ret i32

// CHECK-LABEL: define {{.*}}double @_Z10use_doubleidd(
double use_double(int n, double a, double b) { return pick(n, a, b); }
// CHECK-LABEL: define {{.*}}double @_Z4pickIdET_iS0_S0_(
// CHECK: ret double

// CHECK-LABEL: define {{.*}}i32 @_Z9use_boxedii(
int use_boxed(int n, int a) { return boxed(n, a).v; }
// CHECK-LABEL: define {{.*}}i32 @_Z5boxedIiE3BoxIT_EiS1_(
// CHECK: ret i32

// CHECK-LABEL: define {{.*}}i64 @_Z8use_longi(
long use_long(int n) { return widen<long>(n); }
// CHECK-LABEL: define {{.*}}i64 @_Z5widenIlET_i(
// CHECK: store i64 1
// CHECK: store i64 2
// CHECK: ret i64

// CHECK-LABEL: define {{.*}}i64 @_Z10use_lambdal(
long use_lambda(long n) { return through_lambda(n); }
// CHECK-LABEL: define {{.*}}i64 @_Z14through_lambdaIlET_S0_(
// CHECK: call {{.*}}i64 @_ZZ14through_lambdaIlET_S0_ENKUlS0_E_clIlEEDaS0_(
// CHECK-LABEL: define {{.*}}i64 @_ZZ14through_lambdaIlET_S0_ENKUlS0_E_clIlEEDaS0_(
// CHECK: ret i64
