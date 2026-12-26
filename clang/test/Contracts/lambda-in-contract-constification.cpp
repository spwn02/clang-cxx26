// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// What a lambda in a contract assertion modifies: the result name is const in
// the lambda that captures it by copy as it is in the one that captures it by
// reference ([&] was accepted for `++r`); a static local of the function is
// outside of the assertion, as a global is (the lambda was accepted for `++s`);
// what is declared inside the assertion (a local of the lambda, an init-capture)
// is not const.

int g;

int result_by_reference(int q) post(r : [&]{ return ++r > 0; }()) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}
int result_by_reference_read(int q) post(r : [&]{ return r > 0; }()) { return q; }
int result_by_copy(int q) post(r : [r]{ return ++r > 0; }()) { return q; } // expected-error {{read-only variable is not assignable}}
int result_by_copy_mutable(int q) post(r : [r]() mutable { return ++r > 0; }()) { return q; }
int result_as_argument(int q) post(r : [](int a) { return ++a > 0; }(r)) { return q; }

int statics(int q) {
  static int s = 0;
  int loc = 0;
  contract_assert([]{ return s > 0; }());
  contract_assert([]{ return ++s > 0; }());        // expected-error {{cannot assign to variable 's' because it is considered 'const' inside of a contract}}
  contract_assert([]{ return ++g > 0; }());        // expected-error {{cannot assign to variable 'g' because it is considered 'const' inside of a contract}}
  contract_assert([&]{ return ++q > 0; }());       // expected-error {{cannot assign to a variable captured by reference which was captured as const because it is inside a contract}}
  contract_assert([&]{ return ++loc > 0; }());     // expected-error {{cannot assign to a variable captured by reference which was captured as const because it is inside a contract}}
  contract_assert([&]{ int z = 0; return ++z > 0; }());
  contract_assert([x = q]() mutable { return ++x > 0; }());
  contract_assert([]{ static int inner = 0; return ++inner > 0; }());
  return 0;
}
