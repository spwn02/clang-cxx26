// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note -DDIAGNOSE %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note -DDIAGNOSE %s
// RUN: %clang_cc1 -std=c++26 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -emit-llvm -o - %s | FileCheck %s

// A function with a parameter that is declared with 'auto' is a template, and
// a pack declaration in a lambda in its contract specifier is in a template as
// it is in any other. The lambda that copies the result name of a function whose
// return type is deduced is not in one where the function is not a template
// (lambda-in-deduced-return-postcondition-pack-declaration-outside-template.cpp),
// and that is not where there is a parameter that depends on a template
// parameter: it was diagnosed ('pack declaration outside of template') and the
// function could not be declared.

struct P { int a, b; };

auto result_name(const auto q) post(r : [&] { auto [...xs] = q; return (xs + ... + 0) > 0; }()) { return q; }
auto result_name_copy(const auto q) post(r : [=] { auto [...xs] = q; return (xs + ... + 0) > 0; }()) { return q; }
int parameter(const auto q) pre([=] { auto [...xs] = q; return (xs + ... + 0) > 0; }()) { return 0; }
auto one_of_two(const int k, const auto q) post(r : [&] { auto [...xs] = q; return (xs + ... + k) > 0; }()) { return q; }

struct S {
  auto member(const auto q) post(r : [&] { auto [...xs] = q; return (xs + ... + 0) > 0; }()) { return q; }
  auto declared(const auto q) post(r : [&] { auto [...xs] = q; return (xs + ... + 0) > 0; }());
};
auto S::declared(const auto q) post(r : [&] { auto [...xs] = q; return (xs + ... + 0) > 0; }()) { return q; }

// What is not a template is diagnosed where a parameter that is declared with a
// type is the one that the lambda names.
#ifdef DIAGNOSE
auto not_a_template(const P q) post(r : [=] { auto [...xs] = q; return (xs + ... + 0) > 0; }()) { return q; } // expected-error {{pack declaration outside of template}}
#endif

int use() {
  P p{1, 2};
  return result_name(p).a + result_name_copy(p).a + parameter(p) + one_of_two(1, p).a + S().member(p).a + S().declared(p).a;
}

// CHECK-DAG: define {{.*}} @_Z11result_nameI1PEDaT_
// CHECK-DAG: define {{.*}} @_Z16result_name_copyI1PEDaT_
// CHECK-DAG: define {{.*}} @_Z9parameterI1PEiT_
// CHECK-DAG: define {{.*}} @_Z10one_of_twoI1PEDaiT_
