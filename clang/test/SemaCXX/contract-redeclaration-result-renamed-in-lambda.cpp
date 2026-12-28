// RUN: %clang_cc1 -std=c++26 -Wno-tautological-compare -fsyntax-only -verify %s

// [dcl.contract.func]: the contract assertions of two declarations of a function
// are the same if the predicates are, except for the names of the parameters and
// of the result. The name of the result was compared where the signature of a
// lambda in the predicate names it. The result of a lambda in the predicate is
// one that the predicate declares, and not the result of the function.

int named(const int q) post(r : r > 0);
int named(const int q) post(s : s > 0);

int parameter_in_trailing(const int q) pre([&](auto x) -> decltype(x + q) { return x + q; }(1) > 0);
int parameter_in_trailing(const int p) pre([&](auto x) -> decltype(x + p) { return x + p; }(1) > 0);

int result_in_trailing(const int q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0);
int result_in_trailing(const int q) post(s : [&](auto x) -> decltype(x + s) { return x + s; }(1) > 0);

int result_in_body(const int q) post(r : [&](auto x) { return x + r; }(1) > 0);
int result_in_body(const int q) post(s : [&](auto x) { return x + s; }(1) > 0);

int result_in_trailing_of_plain_lambda(const int q) post(r : [&](int x) -> decltype(x + r) { return x + r; }(1) > 0);
int result_in_trailing_of_plain_lambda(const int q) post(s : [&](int x) -> decltype(x + s) { return x + s; }(1) > 0);

int result_in_decltype_in_body(const int q) post(r : [&](auto x) { decltype(x + r) y = x + r; return y; }(1) > 0);
int result_in_decltype_in_body(const int q) post(s : [&](auto x) { decltype(x + s) y = x + s; return y; }(1) > 0);

template <class T> T result_in_sizeof(const T q) post(r : sizeof(decltype(r + 1)) > 0);
template <class T> T result_in_sizeof(const T q) post(s : sizeof(decltype(s + 1)) > 0);

template <class T> T result_in_cast(const T q) post(r : static_cast<decltype(r + 1)>(1) > 0);
template <class T> T result_in_cast(const T q) post(s : static_cast<decltype(s + 1)>(1) > 0);

int other_operator(const int q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0); // expected-note {{contract previously specified}}
int other_operator(const int q) post(s : [&](auto x) -> decltype(x - s) { return x + s; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int other_name(const int q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0); // expected-note {{contract previously specified}}
int other_name(const int q) post(s : [&](auto x) -> decltype(x + q) { return x + s; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int other_order(const int q) post(r : [&](auto x) -> decltype(x + r) { return x + r; }(1) > 0); // expected-note {{contract previously specified}}
int other_order(const int q) post(s : [&](auto x) -> decltype(s + x) { return x + s; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int parameter_in_requires(const int q) pre([&](auto x) requires (sizeof(x + q) > 1) { return x + q; }(1) > 0);
int parameter_in_requires(const int p) pre([&](auto x) requires (sizeof(x + p) > 1) { return x + p; }(1) > 0);

int result_in_requires(const int q) post(r : [&](auto x) requires (sizeof(x + r) > 1) { return x + r; }(1) > 0);
int result_in_requires(const int p) post(s : [&](auto x) requires (sizeof(x + s) > 1) { return x + s; }(1) > 0);

int result_in_noexcept(const int q) post(r : [&](auto x) noexcept(noexcept(x + r)) { return x + r; }(1) > 0);
int result_in_noexcept(const int p) post(s : [&](auto x) noexcept(noexcept(x + s)) { return x + s; }(1) > 0);

int lambda_result(const int q) post(r : [](const int x) post(s : s >= x) { return x; }(1) > 0);
int lambda_result(const int q) post(r : [](const int x) post(t : t >= x) { return x; }(1) > 0);

int both_results(const int q) post(r : [&](const int x) post(s : s > r) { return x + 0 * r; }(1) > 0);
int both_results(const int q) post(a : [&](const int x) post(b : b > a) { return x + 0 * a; }(1) > 0);

int lambda_result_twice(const int q) post(r : [&](const int x) post(s : s > r) { return x + 0 * r; }(1) > 0); // expected-note {{contract previously specified}}
int lambda_result_twice(const int q) post(r : [&](const int x) post(s : s > s) { return x + 0 * r; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int both_swapped_order(const int q) post(r : [&](const int x) post(s : s > r) { return x + 0 * r; }(1) > 0); // expected-note {{contract previously specified}}
int both_swapped_order(const int q) post(r : [&](const int x) post(s : r > s) { return x + 0 * r; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int function_result_twice(const int q) post(r : [&](const int x) post(s : s > r) { return x + 0 * r; }(1) > 0); // expected-note {{contract previously specified}}
int function_result_twice(const int q) post(r : [&](const int x) post(s : r > r) { return x + 0 * r; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int both_exchanged_uses(const int q) post(r : [&](const int x) post(s : s > r) { return x + 0 * r; }(1) > 0); // expected-note {{contract previously specified}}
int both_exchanged_uses(const int q) post(s : [&](const int x) post(r : s > r) { return x + 0 * s; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}

int both_exchanged_names(const int q) post(r : [&](const int x) post(s : s > r) { return x + 0 * r; }(1) > 0);
int both_exchanged_names(const int q) post(s : [&](const int x) post(r : r > s) { return x + 0 * s; }(1) > 0);

int constant_for_result(const int q) post(r : [&](int x) -> decltype(x + r) { return x + r; }(1) > 0); // expected-note {{contract previously specified}}
int constant_for_result(const int q) post(s : [&](int x) -> decltype(x + 1) { return x + s; }(1) > 0); // expected-error {{differs in contract specifier sequence}} expected-note {{in contract specified here}}
