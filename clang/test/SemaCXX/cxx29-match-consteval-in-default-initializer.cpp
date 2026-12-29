// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// An immediate invocation in the guard of a match that is no constant expression
// is an error where the default initializer is used, or it makes the constructor
// that uses it an immediate function.
consteval int id(int x) { return x; }
int g; // expected-note 2 {{declared here}}

int f(int m = match (5) { case int v if (id(v) == v) => 1; case _ => 2; }); // expected-error {{call to consteval function 'id' is not a constant expression}} \
                                                                            // expected-note {{read of non-const variable 'v' is not allowed in a constant expression}} \
                                                                            // expected-note {{declared here}}
void u() { f(); }

struct A { int m = match (5) { case int v if (id(v) == v) => 1; case _ => 2; }; };
A a;

struct B { // expected-note {{'B' is an immediate constructor because the default initializer of 'm' contains a call to a consteval function 'id' and that call is not a constant expression}}
  int r = g; // expected-note {{read of non-const variable 'g' is not allowed in a constant expression}}
  int m = match (5) { case int v if (id(v) == v) => 1; case _ => 2; };
};
B b; // expected-error {{call to immediate function 'B::B' is not a constant expression}} expected-note {{in call to 'B()'}}

template <class T> struct C {
  int r = g; // expected-note {{read of non-const variable 'g' is not allowed in a constant expression}}
  T m = match (5) { case T v if (id(v) == v) => id(1); case _ => 2; };
};
C<int> c; // expected-error {{call to immediate function 'C<int>::C' is not a constant expression}} expected-note {{in call to 'C()'}}
