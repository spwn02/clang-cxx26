// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify=cxx26 -DCXX26 %s

// What is diagnosed in a match whose variable is used in the predicate of a
// function contract specifier. What compiles is in
// cxx29-match-binding-in-function-contract.cpp.

#ifndef CXX26
// What a contract makes const is still const where the match is: the
// parameter, as it is outside of the match.
int parameter(int q) pre(match (q) { case 0 => false; case int w => (q = w) > 0; }) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
int outer_parameter(int q) pre(match (q) { case 0 => false; case int w => (++q + w) > 0; }) { return q; } // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
// The result name too, in the handler of a match and as the subject of one.
int result_in_handler(const int q) post(r : match (q) { case int v => ++r > v; }) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}
int result_as_subject(const int q) post(r : match (r) { case int v => (r = v) > 0; }) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}
int post_parameter(int q) post(r : match (r) { case int w => w == q; }) { return q; } // expected-error {{parameter 'q' referenced in contract postcondition must be declared const}} expected-note {{parameter of type 'int' is declared here}}

// The variable of a match is not in scope after the match, nor in the next
// specifier.
int out_of_scope(int q) pre(match (q) { case int w => true; } && w > 0) { return q; } // expected-error {{use of undeclared identifier 'w'}}
int next_specifier(int q) pre(match (q) { case int w => true; }) pre(w > 0) { return q; } // expected-error {{use of undeclared identifier 'w'}}

// A violation in a constant expression: the pattern variable is the value of
// the subject, and the assertion is false for 0 (the first case) and -1.
constexpr int constant(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; } // expected-error 2 {{contract failed during execution of constexpr function}}
constexpr int violated = constant(0); // expected-error {{constexpr variable 'violated' must be initialized by a constant expression}} expected-note {{in call to 'constant(0)'}}
constexpr int negative = constant(-1); // expected-error {{constexpr variable 'negative' must be initialized by a constant expression}} expected-note {{in call to 'constant(-1)'}}
static_assert(constant(1) == 1);

// A match that is not valid is diagnosed once, and what it declares is not used
// after it.
int not_exhaustive(int q) pre(match (q) { case 0 => true; }) { return q; } // expected-error {{match expression is not exhaustive}}
#else
// -std=c++26 has no match expression: 'match' is an identifier, as it was.
int f(int q) pre(match (q) { case int w => w > 0; }) { return q; } // cxx26-error {{use of undeclared identifier 'match'}} cxx26-error {{expected ')'}} cxx26-note {{to match this '('}}
#endif
