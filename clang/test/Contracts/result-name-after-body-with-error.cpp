// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// The contracts of a function whose return type is deduced are parsed after the
// body. If an error in the body is why the type is 'void', the result name is
// not another one.

auto f(int x) post(r : r > 0) { return undeclared; } // expected-error {{use of undeclared identifier 'undeclared'}}
auto l = [](int x) post(r : r > 0) { return undeclared; }; // expected-error {{use of undeclared identifier 'undeclared'}}
auto other(int x) post(r : r.member > 0) { // expected-error {{member reference base type 'const int' is not a structure or union}}
  undeclared; // expected-error {{use of undeclared identifier 'undeclared'}}
  return x;
}
auto none(int x) post(r : r > 0) {} // expected-error {{result name 'r' cannot be used with a void return type}}
