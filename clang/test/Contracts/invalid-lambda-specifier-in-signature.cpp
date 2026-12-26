// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A lambda in the signature of a function template whose function contract
// specifier is invalid: the specifier is diagnosed where it is written, once.
// The substitution of the template arguments did not make the lambda again:
// the call operator that was instantiated was invalid (the contract that is
// built again for the deduced return type fails: its predicate has errors), and
// the call of it failed silently, a deduction failure ("no matching function
// for call to 'f'") on top of the error.

template <class T> auto generic(T a) -> decltype([](auto x) post(r:) { return x; }(a)); // expected-error {{expected expression}}
int use_generic() { return generic(1); }

template <class T> auto not_generic(T a) -> decltype([](int x) post(r:) { return x; }(a)); // expected-error {{expected expression}}
int use_not_generic() { return not_generic(1); }

template <class T> auto with_pre(T a) -> decltype([](auto x) pre(x >) { return x; }(a)); // expected-error {{expected expression}}
int use_with_pre() { return with_pre(1); }

template <class T> auto with_condition(T a) -> decltype([](auto x) post(r: r > undeclared) { return x; }(a)); // expected-error {{use of undeclared identifier 'undeclared'}}
int use_with_condition() { return with_condition(1); }

// In the body.
template <class T> T in_body(T a) {
  auto l = [](auto x) post(r:) { return x; }; // expected-error {{expected expression}}
  return l(a);
}
int use_in_body() { return in_body(1); }
