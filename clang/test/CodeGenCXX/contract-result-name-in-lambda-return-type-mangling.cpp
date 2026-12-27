// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A generic lambda in the postcondition of a function that names the result in
// the type that it returns ('-> decltype(x + r)') has the type in the name of
// its call operator (an expression that is part of the signature of the
// specialization). The result is not an entity with a name of its own (it is
// not a variable, and its context is not the function until the function is
// made): the mangler had no name for it and aborted ('unreachable', a
// declaration of a kind that is not a variable, a parameter, an enumerator, a
// template parameter). It is written as an extended expression of the vendor,
// by the identifier that it is declared with ('u10__result_r' for 'r'): the two
// postconditions that are the same write it the same.

// CHECK-DAG: define {{.*}}@_Z6a_plusi(
// CHECK-DAG: define {{.*}}@"_ZNK3$_{{[0-9]+}}clIiEEDTplfp_u10__result_rEET_"(
int a_plus(const int q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0) { return q; }

// The operator and the identifier are in the name.
// CHECK-DAG: define {{.*}}@"_ZNK3$_{{[0-9]+}}clIiEEDTmifp_u10__result_rEET_"(
int a_minus(const int q) post(r : [&](auto x) -> decltype(x - r) { return x - r; }(1) > 0) { return q; }
// CHECK-DAG: define {{.*}}@"_ZNK3$_{{[0-9]+}}clIiEEDTplfp_u10__result_sEET_"(
int a_named(const int q) post(s : [&](auto x) -> decltype(x + s) { return x + s; }(1) > 0) { return q; }

// In a template.
// CHECK-DAG: define {{.*}}@_ZZ10a_templateIiEiT_ENKUlS0_E_clIiEEDTplfp_u10__result_rEES0_(
template <class T> int a_template(const T q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0) { return q; }

// The return type of the function is deduced: the postcondition is built again
// when it is, with a lambda of its own.
// CHECK-DAG: define {{.*}}@_Z9a_deducedi(
// CHECK-DAG: define {{.*}}@"_ZZ9a_deducediENK3$_{{[0-9]+}}clIiEEDTplfp_u10__result_rEET_"(
auto a_deduced(const int q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0) { return q; }

int use() {
  return a_plus(1) + a_minus(1) + a_named(1) + a_template(1) + a_deduced(1);
}
