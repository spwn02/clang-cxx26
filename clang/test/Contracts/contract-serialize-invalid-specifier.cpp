// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
//
// A function-contract-specifier-seq that did not parse has no contract left,
// and is an invalid declaration, and -fallow-pch-with-compiler-errors writes it
// like the rest of the translation unit: the reader asserted that a specifier
// has a contract (ASTReaderDecl.cpp, VisitContractSpecifierDecl), and the
// writer, for a declaration with a deduced return type and a result name, that
// the invented placeholder type of the result name (it is diagnosed, and the
// name invalid) was gone.
//
// RUN: %clang_cc1 -std=c++26 -x c++-header %t/h.h -emit-pch -fallow-pch-with-compiler-errors -o %t/h26.pch -verify
// RUN: %clang_cc1 -std=c++26 -fallow-pch-with-compiler-errors -include-pch %t/h26.pch %t/use.cpp -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 -fallow-pch-with-compiler-errors -include-pch %t/h26.pch %t/use.cpp -fsyntax-only -ast-dump -ast-dump-filter=two | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -x c++-header %t/h.h -emit-pch -fallow-pch-with-compiler-errors -o %t/h29.pch -verify
// RUN: %clang_cc1 -std=c++29 -fallow-pch-with-compiler-errors -include-pch %t/h29.pch %t/use.cpp -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++29 -fallow-pch-with-compiler-errors -include-pch %t/h29.pch %t/use.cpp -fsyntax-only -ast-dump -ast-dump-filter=two | FileCheck %s

// What is valid in the header is still there: the other declarations are used,
// and the specifier that is not valid keeps the contract that is.
// CHECK: Dumping two:
// CHECK: ContractSpecifierDecl {{.*}} imported invalid
// CHECK-NEXT: ContractStmt {{.*}} pre enforce
// CHECK: Dumping two:
// CHECK: ContractSpecifierDecl {{.*}} imported invalid
// CHECK-NEXT: ContractStmt {{.*}} pre enforce

//--- h.h
// A precondition with no parenthesis: the specifier has no contract.
int f(int x) pre x > 1; // expected-error {{expected '(' after 'pre'}}
int f(int x) { return x; }

// The same, in a class, and in a template.
struct S {
  int m(int x) pre x > 1; // expected-error 2 {{expected '(' after 'pre'}} expected-error {{expected ';' at end of declaration list}}
};
int S::m(int x) { return x; }

template <class T> T t(T x) pre x > 1; // expected-error {{expected '(' after 'pre'}}
template <class T> T t(T x) { return x; }

// Another specifier of the same declaration, valid, before and after the one
// that is not.
int two(int x) pre(x > 0) pre x > 1; // expected-error {{expected '(' after 'pre'}}
int two(int x) { return x; }

// A postcondition with a result name on a declaration with a deduced return
// type is diagnosed, and the result name is invalid: the placeholder of its
// type is not replaced.
auto g(int x) post(r: r > 1); // expected-error {{postcondition with result name 'r' cannot appear on a function declaration with deduced return type unless it is a definition}} expected-note {{function return type declared here}}

// The same, truncated.
auto k(int x) post(r: r > 1; // expected-error {{expected ')'}} expected-note {{to match this '('}} expected-error {{postcondition with result name 'r' cannot appear on a function declaration with deduced return type unless it is a definition}} expected-note {{function return type declared here}}
auto k(int x) { return x; }

// A specifier that is valid.
int good(int x) pre(x > 0) { return x; }
//--- use.cpp
// expected-no-diagnostics
int use() { return good(1) + f(2) + S().m(3) + t(4) + two(5) + k(6); }
