// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A member name in a part of the declaration of an explicit object member
// function that is not a contract specifier (the trailing return type, a
// requires-clause) is an unevaluated use of the member, and is well-formed
// there as it is for any member function. A contract specifier is the only
// declaration part that has no 'this' for such a function (see
// Contracts/contract-implicit-this-no-implicit-object.cpp); dropping the 'this'
// everywhere rejected a call of these functions.
struct D {
  int v = 1;
  template <class Self> auto f(this Self &&) -> decltype(v) { return 1; }
  template <class Self> auto g(this Self &&) -> decltype(sizeof(v)) { return 1; }
};

void use_d() {
  D d;
  (void)d.f();
  (void)d.g();
}

template <class T> struct W {
  int v = 1;
  int h(this W &) requires (sizeof(v) > 0) { return 1; }
};

void use_w() {
  W<int> w;
  (void)w.h();
}
