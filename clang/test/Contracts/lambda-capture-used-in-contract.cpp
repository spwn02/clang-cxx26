// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -Wunused-lambda-capture %s

// A variable that a lambda captures explicitly and uses only in the contract
// specifier of the lambda is used: the capture is not diagnosed as unused,
// "not required to be captured for this use". The generic lambda (the use is
// finished when the lambda is) did not record it.

int in_pre() { int a = 1; return [a](int y) pre(a > 0) { return y; }(1); }
int in_post() { int a = 1; return [a](int y) post(r : r > a) { return y; }(1); }
int in_assert() { int a = 1; return [a](int y) { contract_assert(a > 0); return y; }(1); }
int generic_pre() { int a = 1; return [a](auto y) pre(a > 0) { return y; }(1); }
int generic_pre_dependent() { int a = 1; return [a](auto y) pre(a > y) { return y; }(1); }
int generic_post() { int a = 1; return [a](auto y) post(r : r > a) { return y; }(1); }
int generic_assert() { int a = 1; return [a](auto y) { contract_assert(a > 0); return y; }(1); }
int by_reference() { int a = 1; return [&a](auto y) pre(a > 0) { return y; }(1); }
template <class T>
int in_template(T t) { int a = 1; return [a](auto y) pre(a > 0) { return y; }(t); }
template <class T>
int in_template_not_generic(T t) { int a = 1; return [a](int y) pre(a > 0) { return y; }(t); }
int use() { return in_template(1) + in_template_not_generic(1); }

// What is not used is still diagnosed.
int unused() { int a = 1; return [a](auto y) { return y; }(1); } // expected-warning {{lambda capture 'a' is not used}}
int unused_with_contract() { int a = 1, b = 2; return [a, b](auto y) pre(b > 0) { return y; }(1); } // expected-warning {{lambda capture 'a' is not used}}
