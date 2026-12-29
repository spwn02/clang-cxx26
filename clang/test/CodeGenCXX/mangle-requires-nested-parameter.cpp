// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The parameters of a requires-expression in the body of another one are one
// level deeper: `p + q` and `q + p` are different constraints, with different
// names.

template <class T> int f(T x) requires (requires(T p) { requires requires(T q) { p + q; }; }) { return 1; }
template <class T> int f(T x, int = 0) requires (requires(T p) { requires requires(T q) { q + p; }; }) { return 2; }
template <class T> void g(T x) requires (requires(T p) { requires requires(T q) { p + q + x; }; }) {}
template <class T> void h(T x) requires (requires(T p) { requires requires(T q) { q + p + x; }; }) {}
template <class T> void i(T x) requires (requires { requires requires(T q) { q + x; }; }) {}

// The signature of the lambda names the parameter of the function.
template <class T, int N> concept Size = sizeof(T) == N;
template <class T> auto k(T t) -> decltype([]<Size<sizeof(t)> U>(U u) { return u; }(1)) { return t; }

void use() {
  // CHECK-DAG: define {{.*}} @_Z1gIiEvT_QrQS0__QrQS0__XplplfL0p_fp_fL1p_EE(
  g(1);
  // CHECK-DAG: define {{.*}} @_Z1hIiEvT_QrQS0__QrQS0__Xplplfp_fL0p_fL1p_EE(
  h(1);
  // CHECK-DAG: define {{.*}} @_Z1iIiEvT_QrqQrQS0__Xplfp_fL0p_EE(
  i(1);
  k(1);
}

template <class T> int redeclared(T) requires (requires(T p) { requires requires(T q) { p + q; }; }) { return 1; }
template <class T> int redeclared(T) requires (requires(T a) { requires requires(T b) { b + a; }; }) { return 2; }
template <class T> int same(T) requires (requires(T p) { requires requires(T q) { p + q; }; });
template <class T> int same(T) requires (requires(T a) { requires requires(T b) { a + b; }; }) { return 1; }
int s = same(1);
// CHECK-DAG: define {{.*}} @_Z4sameIiEiT_QrQS0__QrQS0__XplfL0p_fp_EE(
