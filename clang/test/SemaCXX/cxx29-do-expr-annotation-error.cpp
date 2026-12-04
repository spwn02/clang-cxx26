// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A do-expression whose do_return operand fails during template instantiation
// must report ContainsErrors, so that evaluating a dependent-looking result
// (here via a C++26 annotation) diagnoses instead of asserting in the constant
// evaluator ("valid value-dependent expression should never reach invalid code
// path").

struct Tup { int a, b; };
int bad(int *); // expected-note {{candidate function not viable: no known conversion from 'double' to 'int *' for 1st argument}}

template <class... Ts> consteval Tup values(Ts... vs) {
  return Tup{do { if constexpr (__is_same(Ts, int)) { do_return 1; }
                  else { do_return bad(vs); } }...}; // expected-error {{no matching function for call to 'bad'}}
}

struct [[=values(2, 1.5)]] P {}; // expected-error {{C++26 annotation attribute requires an expression usable as a template argument}} \
                                 // expected-note@-0 {{in instantiation of function template specialization 'values<int, double>' requested here}}
