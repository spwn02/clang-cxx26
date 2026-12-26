// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The predicate of a function contract specifier that declares a variable (a
// do-expression, a match, a lambda) is the same predicate in a redeclaration
// when it is written the same ([dcl.contract.func]: the same
// function-contract-specifier-seq): the variables that it declares are
// different declarations (compared by the order in which they are declared),
// not different predicates. What differs is still diagnosed. The parameter and
// the result name may have another name. What is run is in
// Runnable/redeclared-contract-with-local-variables.cpp.

// The same.
int do_same(int q) pre(do { int y = q; do_return y > 0; });
int do_same(int q) pre(do { int y = q; do_return y > 0; }) { return q; }
int match_same(int q) pre(match (q) { case 0 => false; case int w => w > 0; });
int match_same(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
int lambda_same(int q) pre([](int a) { int k = a; return k > 0; }(q));
int lambda_same(int q) pre([](int a) { int k = a; return k > 0; }(q)) { return q; }
int lambda_capture_same(int q) pre([q] { return q > 0; }());
int lambda_capture_same(int q) pre([q] { return q > 0; }()) { return q; }
int lambda_ref_same(int q) pre([&] { return q > 0; }());
int lambda_ref_same(int q) pre([&] { return q > 0; }()) { return q; }
int renamed(int q) pre(do { int y = q; do_return y > 0; });
int renamed(int z) pre(do { int y = z; do_return y > 0; }) { return z; }
int two_variables(int q) pre(do { int a = q; int b = a; do_return b > a; });
int two_variables(int q) pre(do { int a = q; int b = a; do_return b > a; }) { return q; }
int result_same(int q) post(r : do { int y = r; do_return y > 0; });
int result_same(int q) post(r : do { int y = r; do_return y > 0; }) { return q; }
int nested_lambdas(int q) pre([](int a) { return [a](int b) { int k = a + b; return k > 0; }(1); }(q));
int nested_lambdas(int q) pre([](int a) { return [a](int b) { int k = a + b; return k > 0; }(1); }(q)) { return q; }
int generic_lambda(int q) pre([](auto a) { auto k = a; return k > 0; }(q));
int generic_lambda(int q) pre([](auto a) { auto k = a; return k > 0; }(q)) { return q; }

// Different: a variable that is declared with another initializer, used for
// another one, declared with another type; another arm, another body of an
// arm; another body, another parameter, another capture or capture default of a
// lambda; a variable that is there and one that is not; two lambdas that are
// not the same ones.
int do_init(int q) pre(do { int y = q; do_return y > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int do_init(int q) pre(do { int y = q + 1; do_return y > 0; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int do_use(int q) pre(do { int y = q; do_return y > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int do_use(int q) pre(do { int y = q; do_return q > 0; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int do_type(int q) pre(do { int y = q; do_return y > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int do_type(int q) pre(do { long y = q; do_return y > 0; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int do_two(int q) pre(do { int a = q; int b = a; do_return b > a; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int do_two(int q) pre(do { int a = q; int b = a; do_return a > b; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int match_arm(int q) pre(match (q) { case 0 => false; case int w => w > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int match_arm(int q) pre(match (q) { case 1 => false; case int w => w > 0; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int match_body(int q) pre(match (q) { case 0 => false; case int w => w > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int match_body(int q) pre(match (q) { case 0 => false; case int w => w > 1; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_body(int q) pre([](int a) { int k = a; return k > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_body(int q) pre([](int a) { int k = a; return k > 1; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_param(int q) pre([](int a) { return a > 0; }(q)); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_param(int q) pre([](long a) { return a > 0; }(q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_capture(int q) pre([q] { return q > 0; }()); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_capture(int q) pre([&q] { return q > 0; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int lambda_default(int q) pre([=] { return q > 0; }()); // expected-note {{contract previously specified with a non-equivalent condition}}
int lambda_default(int q) pre([&] { return q > 0; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int local_or_not(int q) pre(do { int y = q; do_return y > 0; }); // expected-note {{contract previously specified with a non-equivalent condition}}
int local_or_not(int q) pre(do { do_return q > 0; }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
int two_lambdas(int q) pre([] { return true; }() && [] { return true; }()); // expected-note {{contract previously specified with a non-equivalent condition}}
int two_lambdas(int q) pre([] { return true; }() && [] { return false; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
