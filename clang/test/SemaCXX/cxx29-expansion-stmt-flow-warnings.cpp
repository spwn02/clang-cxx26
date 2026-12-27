// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wuninitialized -Wunreachable-code -Wunused-variable -Wimplicit-fallthrough -Wtautological-compare -Wshorten-64-to-32 -Wtype-limits -Wpointer-bool-conversion %s

// The code of an expansion statement is the function's own: what is diagnosed
// in a loop or in the body of a function, and not in a function template that
// is instantiated, is diagnosed there. Each used to be lost, in a function that
// is not a template (the copies were taken for an instantiation of a template,
// and the control flow graph of the function left the statement out).

typedef long Long;

int uninitialized(int a, int b) {
  int s;
  template for (auto v : {a, b}) {
    s += v; // expected-warning {{variable 's' is uninitialized when used here}}
  }         // expected-note@-3 {{initialize the variable 's' to silence this warning}}
  return s;
}

// The copy that cannot be reached is the one that is told: the first returns.
int unreachable(int a) {
  template for (auto v : {a, a}) {
    return v;
    a += 1; // expected-warning {{code will never be executed}}
  }
  return 0;
}

int unused_variable(int a) {
  template for (auto v : {a, a}) {
    int unused = v; // expected-warning {{unused variable 'unused'}}
  }
  return a;
}

int fallthrough(int a) {
  int s = 0;
  template for (auto v : {a, a}) {
    switch (v) {
    case 1:
      s += 1;
    case 2: // expected-warning {{unannotated fall-through between switch labels}} expected-note {{insert '[[fallthrough]];' to silence this warning}} expected-note {{insert 'break;' to avoid fall-through}}
      s += 2;
      break;
    }
  }
  return s;
}

int tautological(int a) {
  int s = 0;
  template for (auto v : {a, a}) { // expected-note {{in instantiation of expansion statement requested here}}
    if (v == v) // expected-warning {{self-comparison always evaluates to true}}
      s += 1;
  }
  return s;
}

int type_limits(unsigned a) {
  template for (auto v : {a, a}) { // expected-note {{in instantiation of expansion statement requested here}}
    if (v < 0) // expected-warning {{result of comparison of unsigned expression < 0 is always false}}
      return 1;
  }
  return 0;
}

// The warnings of an expression that are given outside of an instantiation of
// a template are given in the copies, and not told twice.
int lambda_to_bool(int a) {
  int s = 0;
  template for (auto v : {a, a}) { // expected-note {{in instantiation of expansion statement requested here}}
    auto l = [] { return 1; };
    if (l) // expected-warning {{address of lambda function pointer conversion operator will always evaluate to 'true'}}
      s += v;
  }
  return s;
}

int narrowing(Long a, Long b) {
  int s = 0;
  template for (auto v : {a, b}) {
    int x = v; // expected-warning {{implicit conversion loses integer precision: 'Long' (aka 'long') to 'int'}}
    s += x;
  }
  return s;
}

// The same in a function template, as before.
template <class T> int in_template(T a, T b) {
  int s;
  template for (auto v : {a, b}) {
    s += v; // expected-warning {{variable 's' is uninitialized when used here}}
  }         // expected-note@-3 {{initialize the variable 's' to silence this warning}}
  return s;
}
int use_in_template() { return in_template(1, 2); } // expected-note {{in instantiation of function template specialization 'in_template<int>' requested here}}

// A plain lambda, and a generic lambda that is instantiated.
int in_lambda(int a, int b) {
  auto l = [&] {
    int s;
    template for (auto v : {a, b}) {
      s += v; // expected-warning {{variable 's' is uninitialized when used here}}
    }         // expected-note@-3 {{initialize the variable 's' to silence this warning}}
    return s;
  };
  return l();
}
