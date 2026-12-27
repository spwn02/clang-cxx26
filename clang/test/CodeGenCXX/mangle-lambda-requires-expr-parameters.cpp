// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A requires-expression with parameters ('requires (int b) { ... }') in the
// requires-clause of a lambda: the parameters are one level of function
// parameters in from those of the function, as they are in the requires-clause
// of a function. The declarator of the lambda is still in the prototype scope
// that its own parameters are in, which is not left before the requires-clause
// is parsed, and the scope of the requires-clause counted for one more level:
// the parameter of the requires-expression was not in the function type that
// the mangling of the name of the call operator is in, and asserted ('parmDepth
// < FunctionTypeDepth.getDepth()').
//
// The names are those of the requires-clauses of functions (the ones of the
// functions g1, g2 and g3 below).

// The parameter of the requires-expression is named in a requirement.
// CHECK-DAG: @_ZZ2l1vENKUlT_E_clIiEEDaS_QrQi_XgtfL0p_fp_E
inline int l1() { auto f = [](auto a) requires requires (int b) { a > b; } { return 1; }; return f(1); }
// Its type is the type of the parameter of the lambda.
// CHECK-DAG: @_ZZ2l2vENKUlT_E_clIiEEDaS_QrQDtfL1p_E_Xszfp_E
inline int l2() { auto f = [](auto a) requires requires (decltype(a) b) { sizeof(b); } { return 1; }; return f(1); }
// Two parameters.
// CHECK-DAG: @_ZZ2l3vENKUlT_E_clIiEEDaS_QrQii_Xplfp_fp0_E
inline int l3() { auto f = [](auto a) requires requires (int b, int c) { b + c; } { return 1; }; return f(1); }
// A requirement that is itself a requires-expression that has parameters.
// CHECK-DAG: @_ZZ2l4vENKUlT_E_clIiEEDaS_QrqQrQi_Xgtfp_Li0EEE
inline int l4() { auto f = [](auto a) requires requires { requires requires (int b) { b > 0; }; } { return 1; }; return f(1); }
// The lambda has a template-head.
// CHECK-DAG: @_ZZ2l5vENKUlTyT_E_clIiEEDaS_QrQi_XgtfL0p_fp_E
inline int l5() { auto f = []<class T>(T a) requires requires (int b) { a > b; } { return 1; }; return f(1); }

// What the lambda names do not name is not changed: the requires-expression
// with no parameters.
// CHECK-DAG: @_ZZ2l6vENKUlT_E_clIiEEDaS_QrqXgtfp_Li0EE
inline int l6() { auto f = [](auto a) requires requires { a > 0; } { return 1; }; return f(1); }

// The functions, for comparison.
template <class T> int g1(T a) requires requires (decltype(a) b) { sizeof(b); } { return 1; }
template <class T> int g2(T a) requires requires (int b) { a > b; } { return 1; }
template <class T> int g3(T a) requires requires (int b, int c) { b + c; } { return 1; }
// CHECK-DAG: @_Z2g1IiEiT_QrQDtfL1p_E_Xszfp_E
// CHECK-DAG: @_Z2g2IiEiT_QrQi_XgtfL0p_fp_E
// CHECK-DAG: @_Z2g3IiEiT_QrQii_Xplfp_fp0_E

int use() {
  return l1() + l2() + l3() + l4() + l5() + l6() + g1(1) + g2(1) + g3(1);
}
