// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A lambda in a match or a do-expression in the predicate of a function
// contract specifier (the function does not exist where the specifier is
// parsed: the match and the do-expression have a function context of their
// own there). What a lambda captures from outside the assertion is const; what
// is declared inside the assertion is not. The lambda that captured a parameter
// asserted in Sema::tryCaptureVariable. What is run is in
// Runnable/lambda-in-match-in-function-contract.cpp.

int g; // expected-note {{'g' declared here}}

// What compiles: a parameter captured by copy, by reference, by default, in a
// match and in a do-expression; a variable of the match; the result.
int by_copy(int q) pre(match (q) { case 0 => false; case int w => [q]{ return q > 0; }(); }) { return 1; }
int by_ref(int q) pre(match (q) { case 0 => false; case int w => [&]{ return q > 0; }(); }) { return 1; }
int by_default(int q) pre(match (q) { case 0 => false; case int w => [=]{ return q > 0; }(); }) { return 1; }
int in_do_copy(int q) pre(do { do_return [q]{ return q > 0; }(); }) { return 1; }
int in_do_ref(int q) pre(do { do_return [&]{ return q > 0; }(); }) { return 1; }
int variable_by_copy(int q) pre(match (q) { case 0 => false; case int w => [w]() mutable { return ++w > 0; }(); }) { return 1; }
int variable_by_ref(int q) pre(match (q) { case 0 => false; case int w => [&]{ return ++w > 0; }(); }) { return 1; }
int local_by_ref(int q) pre(do { int y = q; do_return [&]{ return ++y > 0; }(); }) { return 1; }
int result_by_ref(const int q) post(r : match (r) { case int w => [&]{ return r > w; }(); }) { return q; }
int result_by_copy(const int q) post(r : match (q) { case int w => [r, w]{ return r > w; }(); }) { return q; }
int result_by_default(const int q) post(r : match (q) { case int w => [=]{ return r > w; }(); }) { return q; }

// What is outside the assertion is const in the lambda, as it is outside of it.
int assign_by_ref(int q) pre(match (q) { case 0 => false; case int w => [&]{ return ++q > 0; }(); }) { return 1; } // expected-error {{cannot assign to a variable captured by reference which was captured as const because it is inside a contract}}
int assign_by_ref_in_do(int q) pre(do { do_return [&]{ return ++q > 0; }(); }) { return 1; } // expected-error {{cannot assign to a variable captured by reference which was captured as const because it is inside a contract}}
int assign_result(const int q) post(r : match (q) { case int w => [&]{ return ++r > w; }(); }) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}

// A global is not captured.
int not_captured(int q) pre(match (q) { case 0 => false; case int w => [g]{ return g > 0; }(); }) { return 1; } // expected-error {{'g' cannot be captured because it does not have automatic storage duration}}

// A lambda that is called with the variable.
int with_argument(int q) pre(match (q) { case 0 => false; case int w => [](int a) { return a > 0; }(w); }) { return 1; }
// A lambda in a lambda.
int nested(int q) pre(match (q) { case int w => [q]{ return [q]{ return q > 1; }(); }(); }) { return 1; }
