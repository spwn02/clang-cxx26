// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [dcl.contract.res]/1, [dcl.contract.func]/6: a parameter that a postcondition
// names has to be declared const, whatever the declaration is. The postcondition
// of a function declaration was checked, the one of a lambda-expression was not
// (it is the call operator that the postcondition belongs to, and its
// declaration was not checked when it was made).

int function(int a) post(r : r > a) { return a; } // expected-error {{parameter 'a' referenced in contract postcondition must be declared const}} expected-note {{parameter of type 'int' is declared here}}

auto closure = [](int a) post(r : r > a) { return a; }; // expected-error {{parameter 'a' referenced in contract postcondition must be declared const}} expected-note {{parameter of type 'int' is declared here}}

// const, as the rule wants it, and not named at all.
auto closure_const = [](const int a) post(r : r > a) { return a; };
auto closure_unnamed = [](int a) post(r : r > 0) { return a; };

// A parameter of the closure is the one that is checked, not what it captures
// or what encloses it.
int enclosing(int n) {
  auto l = [n](const int a) post(r : r > a) { return a + n; };
  return l(1);
}

// A generic lambda is checked when it is instantiated, once for the call.
auto generic = [](auto a) post(r : r > a) { return a; }; // expected-error {{parameter 'a' referenced in contract postcondition must be declared const}} expected-note {{parameter of type 'int' is declared here}}
int use_generic() { return generic(1); } // expected-note {{in instantiation of function template specialization '(lambda}}
