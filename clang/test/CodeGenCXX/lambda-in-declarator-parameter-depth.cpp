// RUN: %clang_cc1 -std=c++20 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A lambda in the declarator of a function (in a default argument, a
// noexcept-specifier) declares parameters of its own call operator, and not
// parameters of a function type that is a part of the declarator. They were
// given the depth of the latter, until the lambda was made: what was made
// before, the types that name them in the signature of the lambda, was
// identified by the wrong depth, and what they are beside (the parameters of a
// requires-expression) had one more. The mangler asserted for a parameter that
// is not in a function that is being mangled.

// (The names are the ones that the same lambdas have outside of a declarator.)

template <class T> concept Adds = requires(T t) { t + 1; };

// CHECK-DAG: define {{.*}}@"_ZNK3$_{{[0-9]+}}clIiEEDaT_QrQDtfL1p_E_XplfL0p_fp_E"(
int in_requires(int q, int n = [](auto x) requires requires(decltype(x) y) { x + y; } { return x; }(1)) { return n; }
// CHECK-DAG: define {{.*}}@"_ZNK3$_{{[0-9]+}}clIiEEDTplfp_Li1EET_Q4AddsIS1_E"(
int in_result(int q, int n = [](Adds auto x) -> decltype(x + 1) requires Adds<decltype(x + 1)> { return x; }(1)) { return n; }
// CHECK-DAG: define {{.*}}@"_ZNK3$_{{[0-9]+}}clIilEEDTmlfp0_fp_ET_T0_"(
int two_parameters(int q, int n = [](auto x, auto y) -> decltype(y * x) { return y * x; }(2, 3L)) { return n; }

int use() { return in_requires(1) + in_result(1) + two_parameters(1); }
