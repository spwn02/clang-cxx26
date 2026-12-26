// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The contract specifier of a lambda in a template is there, after the
// instantiation: a call that violates it is not a constant expression, for a
// lambda that is called in the function that made it, for one that outlives it,
// for a generic lambda and for a postcondition. (The specifier of a generic
// lambda was lost.) The values that satisfy it are in
// contract-lambda-capture-in-template.cpp.

template <class T> constexpr int copy(T) {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; }; // expected-error {{contract failed during execution of constexpr function}}
  return l(2); // expected-note {{in call to 'l.operator()(2)'}}
}
constexpr int c1 = copy(1); // expected-error {{constexpr variable 'c1' must be initialized by a constant expression}} expected-note {{in call to 'copy<int>(1)'}}

template <class T> constexpr int generic(T) {
  int n = 3;
  auto l = [n](auto a) pre(a > n) { return a + n; }; // expected-error {{contract failed during execution of constexpr function}}
  return l(2); // expected-note {{in call to 'l.operator()<int>(2)'}}
}
constexpr int c2 = generic(1); // expected-error {{constexpr variable 'c2' must be initialized by a constant expression}} expected-note {{in call to 'generic<int>(1)'}}

template <class T> constexpr int post(T) {
  int n = 3;
  auto l = [n](int a) post(r : r > n + 10) { return a + n; }; // expected-error {{contract failed during execution of constexpr function}}
  return l(2); // expected-note {{in call to 'l.operator()(2)'}}
}
constexpr int c3 = post(1); // expected-error {{constexpr variable 'c3' must be initialized by a constant expression}} expected-note {{in call to 'post<int>(1)'}}

template <class T> constexpr auto make(T) {
  int n = 3;
  return [n](int a) pre(a > n) { return a; }; // expected-error {{contract failed during execution of constexpr function}}
}
constexpr int c4 = make(1)(2); // expected-error {{constexpr variable 'c4' must be initialized by a constant expression}} expected-note {{in call to 'make(1).operator()(2)'}}

template <class T> constexpr auto make_generic(T) {
  int n = 3;
  return [n](auto a) pre(a > n) { return a; }; // expected-error {{contract failed during execution of constexpr function}}
}
constexpr int c5 = make_generic(1)(2); // expected-error {{constexpr variable 'c5' must be initialized by a constant expression}} expected-note {{in call to 'make_generic(1).operator()<int>(2)'}}

// The same lambdas, with arguments that satisfy their contracts.
constexpr int ok1 = make(1)(4) + make_generic(1)(5) + [] {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; };
  return l(4);
}();
