// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note -Wno-unused-value -Wno-tautological-compare %s

// The predicate of a function that is declared a second time is the same as the
// first one when it is the same text, and the text is the same where it names
// the same thing: a name that is looked up where the predicate is, and not what
// the translation unit makes of it between the declarations. An operator that is
// declared between two declarations is the one that the second declaration
// calls (and the first does not), and the qualifier of a member is part of what
// is named ('d.v' and 'd.B::v' are two members of two classes).

// An overloaded operator that is another function.
struct A { int v; };
bool operator+(A, long);
int overloaded_plus(const A a) pre(a + 1);
bool operator+(A, int);
int overloaded_plus(const A a) pre(a + 1) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}

enum E { x, y };
int builtin_to_overloaded(const E e) pre(e + 1 > 0);
int operator+(E, int);
int builtin_to_overloaded(const E e) pre(e + 1 > 0) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}

struct B1 { int v; operator int() const { return v; } };
int unary(const B1 b) pre(-b > 0);
int operator-(B1);
int unary(const B1 b) pre(-b > 0) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int compared(const B1 b) pre(b == b);
bool operator==(B1, B1);
int compared(const B1 b) pre(b == b) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}

// The same operator is the same predicate.
struct C1 { int v; };
bool operator+(C1, long);
int same_plus(const C1 c) pre(c + 1);
int same_plus(const C1 c) pre(c + 1) { return 0; }
int same_compared(const B1 b) pre(b == b);
int same_compared(const B1 b) pre(b == b) { return 0; }

// A function that is another overload, a literal operator, a placement
// allocation function.
bool g(long);
int call(const A a) pre(g(1));
bool g(int);
int call(const A a) pre(g(1)) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}

constexpr long operator""_u(const char *) { return 0; }
int literal(const A a) pre(1_u == 0);
constexpr long operator""_u(unsigned long long) { return 0; }
int literal(const A a) pre(1_u == 0) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}

// The qualifier of a member.
struct Base { int v = 1; virtual int f() const { return 1; } };
struct Derived : Base { int v = 2; int f() const override { return 2; } };
int qualified_field(const Derived d) pre(d.v == d.v);
int qualified_field(const Derived d) pre(d.v == d.Base::v) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}
int qualified_call(Derived &d) pre(d.f() == 2);
int qualified_call(Derived &d) pre(d.Base::f() == 2) { return 0; } // expected-error {{function redeclaration differs in contract specifier sequence}}
int unqualified_call(Derived &d) pre(d.f() == 2);
int unqualified_call(Derived &d) pre(d.f() == 2) { return 0; }
int qualified_same(Derived &d) pre(d.Base::f() == 1 && d.Base::v == 1);
int qualified_same(Derived &d) pre(d.Base::f() == 1 && d.Base::v == 1) { return 0; }

// A member of a class that the predicate declares, in the same text.
int local_qualified_same(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }());
int local_qualified_same(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }()) { return q; }
int local_qualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.v; }());
int local_qualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

struct M {
  int local_qualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }());
};
int M::local_qualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }()) { return q; }

template <class T> struct CT {
  int local_qualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }());
  int local_unqualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.v; }());
};
template <class T> int CT<T>::local_qualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }()) { return q; }
template <class T> int CT<T>::local_unqualified(const int q) pre([] { struct B { int v = 1; }; struct D : B { int v = 2; }; D d; return d.v == d.B::v; }()) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}
