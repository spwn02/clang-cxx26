// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=observe -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fcontract-evaluation-semantic=ignore -fsyntax-only -verify %s

// A contract specifier that is not valid has been diagnosed where it is
// written; a constant evaluation of a call of the function that has it did not
// stop at the specifier but at the call (the function is invalid), and added
// "must be initialized by a constant expression" without a note to the one
// error that the specifier is. The specifier is not evaluated.

constexpr int pre_function(int x) pre(x >) { return x; } // expected-error {{expected expression}}
constexpr int from_pre_function = pre_function(1);

constexpr int post_function(int x) post(r : r >) { return x; } // expected-error {{expected expression}}
constexpr int from_post_function = post_function(1);

constexpr int empty_result_name(int x) post(r :) { return x; } // expected-error {{expected expression}}
constexpr int from_empty_result_name = empty_result_name(1);

constexpr int from_lambda_pre = [](int x) pre(x >) { return x; }(1); // expected-error {{expected expression}}
constexpr int from_lambda_post = [](int x) post(r : r >) { return x; }(1); // expected-error {{expected expression}}
constexpr int from_lambda_empty = [](int x) post(r :) { return x; }(1); // expected-error {{expected expression}}

constexpr auto closure = [](int x) post(r : r >) { return x; }; // expected-error {{expected expression}}
constexpr int from_closure = closure(1);

static_assert([](int x) post(r :) { return x; }(1) == 1); // expected-error {{expected expression}}

// A specifier that is valid is evaluated: the same constant evaluation.
constexpr int valid_function(const int x) pre(x > 0) post(r : r == x) { return x; }
static_assert(valid_function(2) == 2);
constexpr int valid_lambda = [](const int x) pre(x > 0) post(r : r == x) { return x; }(3);
static_assert(valid_lambda == 3);
