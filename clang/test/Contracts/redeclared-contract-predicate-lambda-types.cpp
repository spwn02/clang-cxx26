// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// Whether the predicate of a redeclaration is the predicate of the first
// declaration is decided by profiling both structurally (see
// cxx29-redeclared-contract-predicate-structure.cpp). A type in the predicate
// is not the same type by the pointer that its canonical type has when the
// canonical type is not the one of the types that the two declarations spell
// the same: 'decltype(a)' of a parameter of a generic lambda (the canonical
// type of a dependent decltype is made for the expression that is written, so
// two declarations have two), and a class, an enumeration or an alias that the
// lambda declares (each declaration declares its own). Both were taken for a
// different predicate, which rejected a redeclaration that is the same.

template <class T> concept Pos = sizeof(T) > 0;
template <class T> concept Big = sizeof(T) > 1;
template <class T> struct W {};

// The same: the requires-clause of a generic lambda that names its parameter.
int req_concept(int q) pre([](auto a) requires Pos<decltype(a)> { return a > 0; }(q));
int req_concept(int q) pre([](auto a) requires Pos<decltype(a)> { return a > 0; }(q)) { return q; }
int req_parens(int q) pre([](auto a) requires (Pos<decltype(a)>) { return a > 0; }(q));
int req_parens(int q) pre([](auto a) requires (Pos<decltype(a)>) { return a > 0; }(q)) { return q; }
int req_and(int q) pre([](auto a) requires Pos<decltype(a)> && Big<decltype(a)> { return a > 0; }(q));
int req_and(int q) pre([](auto a) requires Pos<decltype(a)> && Big<decltype(a)> { return a > 0; }(q)) { return q; }
int req_requires(int q) pre([](auto a) requires requires (decltype(a) b) { b > 0; } { return a > 0; }(q));
int req_requires(int q) pre([](auto a) requires requires (decltype(a) b) { b > 0; } { return a > 0; }(q)) { return q; }
int req_sizeof(int q) pre([](auto a) requires (sizeof(decltype(a)) > 1) { return a > 0; }(q));
int req_sizeof(int q) pre([](auto a) requires (sizeof(decltype(a)) > 1) { return a > 0; }(q)) { return q; }
int req_nested_type(int q) pre([](auto a) requires (sizeof(W<decltype(a)>) > 0) { return a > 0; }(q));
int req_nested_type(int q) pre([](auto a) requires (sizeof(W<decltype(a)>) > 0) { return a > 0; }(q)) { return q; }
template <class T> int req_template(T q) pre([](auto a) requires Pos<decltype(a)> { return a > 0; }(q));
template <class T> int req_template(T q) pre([](auto a) requires Pos<decltype(a)> { return a > 0; }(q)) { return q; }

// The same: the type of a parameter, a local alias.
int param_decltype(int q) pre([](auto a, decltype(a) b) { return a > b; }(q, q));
int param_decltype(int q) pre([](auto a, decltype(a) b) { return a > b; }(q, q)) { return q; }
int alias_decltype(int q) pre([](auto a) { using U = decltype(a); U u = a; return u > 0; }(q));
int alias_decltype(int q) pre([](auto a) { using U = decltype(a); U u = a; return u > 0; }(q)) { return q; }
int alias_plain(int q) pre([](int a) { using I = int; I u = a; return u > 0; }(q));
int alias_plain(int q) pre([](int a) { using I = int; I u = a; return u > 0; }(q)) { return q; }
int typedef_plain(int q) pre([](int a) { typedef int I; I u = a; return u > 0; }(q));
int typedef_plain(int q) pre([](int a) { typedef int I; I u = a; return u > 0; }(q)) { return q; }

// The same: a class and an enumeration that the lambda declares.
int local_class(int q) pre([](int a) { struct L { int x; }; return L{a}.x > 0; }(q));
int local_class(int q) pre([](int a) { struct L { int x; }; return L{a}.x > 0; }(q)) { return q; }
int local_class_method(int q) pre([](int a) { struct L { int x; int get() const { return x; } }; return L{a}.get() > 0; }(q));
int local_class_method(int q) pre([](int a) { struct L { int x; int get() const { return x; } }; return L{a}.get() > 0; }(q)) { return q; }
int local_enum(int q) pre([](int a) { enum E { A, B }; return B > A && a > 0; }(q));
int local_enum(int q) pre([](int a) { enum E { A, B }; return B > A && a > 0; }(q)) { return q; }
int local_class_ptr(int q) pre([](int a) { struct L { int x; }; L l{a}; L *p = &l; return p->x > 0; }(q));
int local_class_ptr(int q) pre([](int a) { struct L { int x; }; L l{a}; L *p = &l; return p->x > 0; }(q)) { return q; }

// Different: the requires-clause names another concept.
int req_diff(int q) pre([](auto a) requires Pos<decltype(a)> { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int req_diff(int q) pre([](auto a) requires Big<decltype(a)> { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
// Different: the type of the parameter.
int param_diff(int q) pre([](auto a, decltype(a) b) { return a > b; }(q, q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int param_diff(int q) pre([](auto a, const decltype(a) &b) { return a > b; }(q, q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
// Different: a member of the local class.
int class_diff(int q) pre([](int a) { struct L { int x; }; return L{a}.x > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int class_diff(int q) pre([](int a) { struct L { long x; }; return L{a}.x > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
// Different: the value of an enumerator.
int enum_diff(int q) pre([](int a) { enum E { A, B }; return B > A && a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int enum_diff(int q) pre([](int a) { enum E { A, B = 5 }; return B > A && a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
// Different: what the alias is.
int alias_diff(int q) pre([](int a) { using I = int; I u = a; return u > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int alias_diff(int q) pre([](int a) { using I = long; I u = a; return u > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}

#if __cplusplus >= 202900L
// The same: what a do-expression declares.
int do_enum(int q) pre(do { enum E { A, B }; do_return B > A; });
int do_enum(int q) pre(do { enum E { A, B }; do_return B > A; }) { return q; }
int do_class(int q) pre(do { struct L { int x; }; do_return L{q}.x > 0; });
int do_class(int q) pre(do { struct L { int x; }; do_return L{q}.x > 0; }) { return q; }
int do_alias(int q) pre(do { using I = int; I u = q; do_return u > 0; });
int do_alias(int q) pre(do { using I = int; I u = q; do_return u > 0; }) { return q; }
int do_typedef(int q) pre(do { typedef long I; I u = q; do_return u > 0; });
int do_typedef(int q) pre(do { typedef long I; I u = q; do_return u > 0; }) { return q; }
// Different.
int do_enum_diff(int q) pre(do { enum E { A, B }; do_return B > A; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int do_enum_diff(int q) pre(do { enum E { A, B = 0 }; do_return B > A; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
#endif
