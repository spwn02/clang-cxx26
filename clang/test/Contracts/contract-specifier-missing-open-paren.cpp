// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A contract assertion keyword that is not followed by '(' is diagnosed once.
// The specifier of a member function declared in a class is parsed late (the
// tokens are cached, and parsed when the class is complete): the keyword that
// was cached, and could not be parsed, was parsed a second time when the late
// parse ran, and diagnosed again.

struct A {
  int f(int x) pre x > 0; // expected-error {{expected '(' after 'pre'}} expected-error {{expected ';' at end of declaration list}}
  int g(int x) post x > 0 { return x; } // expected-error {{expected '(' after 'post'}} expected-error {{expected ';' at end of declaration list}}
};

int h(int x) pre x > 0; // expected-error {{expected '(' after 'pre'}}
int i(int x) pre x > 0 { return x; } // expected-error {{expected '(' after 'pre'}}
auto j = [](int x) pre x > 0 { return x; }; // expected-error {{expected '(' after 'pre'}}

// A result name has a type to be, and a function that returns void has none.
void k() post(r : r > 0); // expected-error {{result name 'r' cannot be used with a void return type}}

// A member of a result name that has none is diagnosed once.
auto l(int a) post(r : r.nope > 0) { return a; } // expected-error {{member reference base type 'const int' is not a structure or union}}
int use() { return l(1); }
