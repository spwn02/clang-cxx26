// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note -Wno-unused-value %s

int dtor(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }());
int dtor(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }()) { return q; }

int dtor_through_alias(const int q) pre([] { struct X { int v; }; using A = X; X x{1}; A *p = &x; p->~X(); return true; }());
int dtor_through_alias(const int q) pre([] { struct X { int v; }; using A = X; X x{1}; A *p = &x; p->~X(); return true; }()) { return q; }

int dtor_through_pseudo(const int q) pre([] { struct X { int v; }; using A = X; X x{1}; x.~A(); return true; }());
int dtor_through_pseudo(const int q) pre([] { struct X { int v; }; using A = X; X x{1}; x.~A(); return true; }()) { return q; }

int conversion(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; M m = L(); return true; }());
int conversion(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; M m = L(); return true; }()) { return q; }

int explicit_conversion(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; L l; l.operator M(); return true; }());
int explicit_conversion(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; L l; l.operator M(); return true; }()) { return q; }

int constructor(const int q) pre([] { struct L { L(int) {} }; L l(1); L k = L(2); return true; }());
int constructor(const int q) pre([] { struct L { L(int) {} }; L l(1); L k = L(2); return true; }()) { return q; }

struct S {
  int m(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }());
  int c(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; L l; l.operator M(); return true; }());
};
int S::m(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }()) { return q; }
int S::c(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; L l; l.operator M(); return true; }()) { return q; }

template <class T> struct CT {
  int m(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }());
  int c(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; L l; l.operator M(); return true; }());
};
template <class T> int CT<T>::m(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }()) { return q; }
template <class T> int CT<T>::c(const int q) pre([] { struct M {}; struct L { operator M() const { return {}; } }; L l; l.operator M(); return true; }()) { return q; }

// Another conversion function, or another object, is another predicate.
int other_conversion(const int q) pre([] { struct M {}; struct N {}; struct L { operator M() const { return {}; } operator N() const { return {}; } }; L l; l.operator M(); return true; }());
int other_conversion(const int q) pre([] { struct M {}; struct N {}; struct L { operator M() const { return {}; } operator N() const { return {}; } }; L l; l.operator N(); return true; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int other_destruction(const int q) pre([] { struct L { int v; }; L l{1}; l.~L(); return true; }());
int other_destruction(const int q) pre([] { struct L { int v; }; L l{1}; return true; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}
