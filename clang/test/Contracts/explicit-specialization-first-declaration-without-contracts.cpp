// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [dcl.contract.func]/4: the first declaration of a function specifies all its
// contracts, and a later declaration specifies none or the same. An explicit
// specialization of a function template is a function that is declared by its
// own declaration, whether it is a declaration or a definition: one that is
// declared without contracts, and then defined with them, is as wrong as a
// function that is not a specialization is (it was accepted).

// A function that is not a specialization.
int plain(long x);
int plain(long x) pre(x > 5) { return 2; } // expected-error {{function redeclaration differs in contract specifier sequence}}
// expected-note@-2 {{previously declared without contracts here}}

// An explicit specialization of a function template: the same.
template <class T> int spec(T x) { return 1; }
template <> int spec<long>(long x);
template <> int spec<long>(long x) pre(x > 5) { return 2; } // expected-error {{function redeclaration differs in contract specifier sequence}}
// expected-note@-2 {{previously declared without contracts here}}

// With contracts first, and the same on the definition: fine.
template <class T> int same(T x) { return 1; }
template <> int same<long>(long x) pre(x > 5);
template <> int same<long>(long x) pre(x > 5) { return 2; }

// With contracts first, and none on the definition: a later declaration may
// omit them.
template <class T> int omit(T x) { return 1; }
template <> int omit<long>(long x) pre(x > 5);
template <> int omit<long>(long x) { return 2; }

// A member function of a class template that is specialized: the contract of
// the pattern is not what the specialization is declared with.
template <class T> struct A {
  int m(T x) pre(x > 5) { return 1; }
};
template <> int A<long>::m(long x);
template <> int A<long>::m(long x) pre(x > 5) { return 2; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}
// expected-note@-2 {{previously declared without contracts here}}
