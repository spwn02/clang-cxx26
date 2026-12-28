// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The types of the parameters, the return type and the constraints of a generic
// lambda can name an init-capture of it, or of a lambda that it is in. They are
// a part of the encoding of the call operator, and the init-capture is named
// relative to the place that the lambda is in: named relative to the call
// operator, whose member it is, the encoding had itself in it and the compiler
// did not end.

template <class T> int constraint(T q) {
  return [k = q](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1);
}
// CHECK-DAG: define {{.*}} @_ZZ10constraintIiEiT_ENKUlS0_E_clIiEEDaS0_QeqszL_ZZ10constraintS0_E1kEszfp_(

template <class T> int return_type(T q) {
  return [k = q](auto z) -> decltype(k + z) { return k + z; }(q - 1);
}
// CHECK-DAG: define {{.*}} @_ZZ11return_typeIiEiT_ENKUlS0_E_clIiEEDTplL_ZZS_IiEiS0_E1kEfp_ES0_(

template <class T> int parameter_type(T q) {
  return [k = q](auto z, decltype(k + z) w) { return k + z + w; }(q - 1, 1);
}
// CHECK-DAG: define {{.*}} @_ZZ14parameter_typeIiEiT_ENKUlS0_DTplL_ZZS_IiEiS0_E1kEfL1p_EE_clIiEEDaS0_S1_(

// Not in a template, where the lambda has external linkage as well.
inline int in_inline_function(int q) {
  return [k = q](auto z) -> decltype(k + z) { return k + z; }(q - 1);
}
// CHECK-DAG: define {{.*}} @_ZZ18in_inline_functioniENKUlT_E_clIiEEDTplL_ZZ18in_inline_functioniE1kEfp_ES_(

struct Class {
  template <class T> int member(T q) {
    return [k = q](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1);
  }
};
// CHECK-DAG: define {{.*}} @_ZZN5Class6memberIiEEiT_ENKUlS1_E_clIiEEDaS1_QeqszL_ZZNS_6memberES1_E1kEszfp_(

// Two of the same name in one function are told apart.
template <class T> int two(T q) {
  return [k = q](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1) +
         [k = q](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1);
}
// CHECK-DAG: define {{.*}} @_ZZ3twoIiEiT_ENKUlS0_E_clIiEEDaS0_QeqszL_ZZ3twoS0_E1kEszfp_(
// CHECK-DAG: define {{.*}} @_ZZ3twoIiEiT_ENKUlS0_E0_clIiEEDaS0_QeqszL_ZZ3twoS0_E1k_0Eszfp_(

template <class... T> int pack(T... q) {
  return [... k = q](auto z) requires ((sizeof(k) == sizeof(z)) && ...) { return z; }(1);
}
// CHECK-DAG: define {{.*}} @_ZZ4packIJiiEEiDpT_ENKUlT_E_clIiEEDaS2_QfraaeqszL_ZZ4packS1_E1kEszfp_(

template <class T> int by_reference(T q) {
  return [&k = q](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; }(q - 1);
}
// CHECK-DAG: define {{.*}} @_ZZ12by_referenceIiEiT_ENKUlS0_E_clIiEEDaS0_QeqszL_ZZ12by_referenceS0_E1kEszfp_(

// An init-capture of the lambda that encloses the generic one.
template <class T> int of_enclosing_lambda(T q) {
  return [k = q] {
    return [](auto z) requires (sizeof(k) == sizeof(z)) { return z; }(1);
  }();
}
// CHECK-DAG: define {{.*}} @_ZZZ19of_enclosing_lambdaIiEiT_ENKUlvE_clEvENKUlS0_E_clIiEEDaS0_QeqszL_ZZ19of_enclosing_lambdaS0_E1kEszfp_(

// In the initializer of a variable and of a variable template, and in a default
// argument, where the lambda is named by what it initializes.
inline auto variable = [k = 1](auto z) -> decltype(k + z) { return k > z; };
// CHECK-DAG: define {{.*}} @_ZNK8variableMUlT_E_clIiEEDTplL_ZNS_1kEEfp_ES0_(

template <class T>
auto variable_template = [k = T{1}](auto z) requires (sizeof(k) == sizeof(z)) { return k > z; };
// CHECK-DAG: define {{.*}} @_ZNK17variable_templateIiEMUlT_E_clIiEEDaS1_QeqszL_ZN17variable_templateM1kEEszfp_(

template <class T>
int default_argument(T q, int d = [k = T{1}](auto z) requires (sizeof(k) == sizeof(z)) {
  return k > z;
}(0)) {
  return d;
}
// CHECK-DAG: define internal {{.*}} @"_ZZ16default_argumentIiEiT_iENK3$_0clIiEEDaS0_QeqszL_Z1kEszfp_"(

// A capture that is no init-capture is the variable that it captures.
template <class T> int simple_capture(T q) {
  return [q](auto z) requires (sizeof(q) == sizeof(z)) { return q > z; }(q - 1);
}
// CHECK-DAG: define {{.*}} @_ZZ14simple_captureIiEiT_ENKUlS0_E_clIiEEDaS0_Qeqszfp_szfp_(

int use() {
  return constraint(2) + return_type(2) + parameter_type(2) + in_inline_function(2) +
         Class{}.member(2) + two(2) + pack(2, 3) + by_reference(2) +
         of_enclosing_lambda(2) + variable(2) + variable_template<int>(2) +
         default_argument(2) + simple_capture(2);
}
