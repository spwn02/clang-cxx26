// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// The predicates of two declarations of a function are the same if they name
// the same things. A parameter of a lambda in the predicate is not the
// parameter of the function that has the same type and the same position.

int same(const int q, const int p) pre([&](const int a, const int b) { return a > b; }(q, 1));
int same(const int q, const int p) pre([&](const int a, const int b) { return a > b; }(q, 1)) { return q; }

int function_parameter(const int q, const int p) pre([&](const int a, const int b) { return a > b; }(q, 1));
int function_parameter(const int q, const int p) pre([&](const int a, const int b) { return a > p; }(q, 1)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int other_parameter(const int q) pre([](const int a, const int b) { return a > b; }(q, 1));
int other_parameter(const int q) pre([](const int a, const int b) { return b > a; }(q, 1)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int default_argument(const int q) pre([&](const int a = 1) { return a > q; }());
int default_argument(const int q) pre([&](const int a = 2) { return a > q; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int nested(const int q) pre([&](const int a) { return [&](const int b) { return a > b; }(q); }(1));
int nested(const int q) pre([&](const int a) { return [&](const int b) { return b > a; }(q); }(1)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int storage(const int q) pre([&] { static int s = 0; return q > s; }());
int storage(const int q) pre([&] { int s = 0; return q > s; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

template <class T> int in_template(const T q, const T p) pre([&](const T a, const T b) { return a > b; }(q, 1));
template <class T> int in_template(const T q, const T p) pre([&](const T a, const T b) { return a > b; }(q, 1)) { return q; }

template <class T> int in_template_differs(const T q, const T p) pre([&](const T a, const T b) { return a > b; }(q, 1));
template <class T> int in_template_differs(const T q, const T p) pre([&](const T a, const T b) { return a > p; }(q, 1)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

struct S {
  int same(const int q, const int p) pre([&](const int a, const int b) { return a > b; }(q, 1));
  template <class T> int differs(const T q, const T p) pre([&](const T a, const T b) { return a > b; }(q, 1));
};
int S::same(const int q, const int p) pre([&](const int a, const int b) { return a > b; }(q, 1)) { return q; }
template <class T> int S::differs(const T q, const T p) pre([&](const T a, const T b) { return a > p; }(q, 1)) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}

int uses = same(2, 1) + in_template(2, 1) + S().same(2, 1);
