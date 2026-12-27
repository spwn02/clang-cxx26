// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s

// A class that a do-expression declares in the specifier of a function, with a
// member function that is defined, in the specifiers of several functions: the
// body of a do-expression that is not in a function is a hidden function, and
// each of them has the same name. What the bodies declare is named by the one
// that it is in, so two functions that write the same class declared two
// definitions with one name ('definition with same mangled name as another
// definition'). The bodies are told apart by the number that each has (see
// cxx29-do-expr-hidden-body-local-class-names.cpp for the names).
// This is about what the contract specifiers of the functions that are
// declared (a precondition, a postcondition, a member) emit.

// CHECK-COUNT-3: define internal {{.*}}@_ZZ{{[0-9]+}}__do_expr_body{{[_0-9]*}}vEN1L1gEv(
int f(int q) pre(do { struct L { int x; int g() { return x; } }; do_return L{1}.g() > 0; }) { return q; }
int h(int q) pre(do { struct L { int x; int g() { return x + 1; } }; do_return L{1}.g() > 0; }) { return q; }
int k(int q) post(r : do { struct L { int x; int g() { return x; } }; do_return L{r}.g() > 0; }) { return q; }

// A function that is defined in its class has the body in the function.
// CHECK-DAG: define linkonce_odr {{.*}}@_ZZN1S1mEiEN1L1gEv(
// CHECK-DAG: define linkonce_odr {{.*}}@_ZZN1S1nEiEN1L1gEv(
struct S {
  int m(int q) pre(do { struct L { int x; int g() { return x; } }; do_return L{1}.g() > 0; }) { return q; }
  int n(int q) pre(do { struct L { int x; int g() { return x + 2; } }; do_return L{1}.g() > 0; }) { return q; }
};

int use() { return f(1) + h(1) + k(1) + S().m(1) + S().n(1); }
