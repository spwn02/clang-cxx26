// RUN: %clang_cc1 -std=c++20 -ast-print -verify %s -DWITHOUT_CONTRACT -o /dev/null
// RUN: %clang_cc1 -std=c++26 -ast-print -verify %s -o /dev/null
// RUN: %clang_cc1 -std=c++29 -ast-print -verify %s -o /dev/null
// RUN: not %clang_cc1 -std=c++26 -ast-print %s 2>/dev/null | FileCheck %s
// RUN: not %clang_cc1 -std=c++29 -ast-print %s 2>/dev/null | FileCheck %s

// The constraint-expression of a concept that did not parse is not there (the
// concept is invalid): -ast-print dereferenced it (a dyn_cast on a null
// statement in the statement printer). The lambda of a requires-expression
// whose function contract specifier is not well formed is one way to get
// there; a requires-expression that has no valid requirement is another.

template <class T> concept Valid = requires { T(); };

#ifndef WITHOUT_CONTRACT
// A function contract specifier of a lambda that is missing a parenthesis.
template <class T>
concept K1 = requires { [](auto x) pre(x > 1 { return x; }; }; // expected-error {{expected ')'}} expected-note {{to match this '('}} expected-error {{expected body of lambda expression}}
#endif

// A lambda declarator that has no body.
template <class T>
concept K2 = requires { [](auto x); }; // expected-error {{expected body of lambda expression}}

// An expression that does not parse.
template <class T>
concept K3 = requires { (T() > 1; }; // expected-error {{expected ')'}} expected-note {{to match this '('}}

// What is printed is what is there.
// CHECK: concept Valid = requires { T(); };
// CHECK-NEXT: concept K1 = ;
// CHECK-NEXT: concept K2 = ;
// CHECK-NEXT: concept K3 = requires { T() > 1; };
