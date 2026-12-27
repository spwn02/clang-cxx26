// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A lambda that names an entity of the enclosing function only in the contract
// assertions of its call operator does not capture it implicitly, and the entity
// is not odr-usable there: the diagnostic is that of an implicit capture that is
// used exclusively in contract assertions. A generic lambda is diagnosed as the
// lambda that is not generic is; it said that the entity is a "local variable
// declared in enclosing function", which the lambda is in.

int by_ref(int a) { return [&](int y) pre(a > 0) { return y; }(a); } // expected-error {{implicit capture of local entity 'a' is not allowed when used exclusively in contract assertions}} expected-note {{capture of local entity 'a' is required here}} expected-note {{within contract context introduced here}}
int by_copy(int a) { return [=](int y) pre(a > 0) { return y; }(a); } // expected-error {{implicit capture of local entity 'a' is not allowed when used exclusively in contract assertions}} expected-note {{capture of local entity 'a' is required here}} expected-note {{within contract context introduced here}}
int generic_by_ref(int a) { return [&](auto y) pre(a > 0) { return y; }(a); } // expected-error {{implicit capture of local entity 'a' is not allowed when used exclusively in contract assertions}} expected-note {{capture of local entity 'a' is required here}} expected-note {{within contract context introduced here}}
int generic_by_copy(int a) { return [=](auto y) pre(a > 0) { return y; }(a); } // expected-error {{implicit capture of local entity 'a' is not allowed when used exclusively in contract assertions}} expected-note {{capture of local entity 'a' is required here}} expected-note {{within contract context introduced here}}
int generic_post(int a) { return [&](auto y) post(r : r > a) { return y; }(a); } // expected-error {{implicit capture of local entity 'a' is not allowed when used exclusively in contract assertions}} expected-note {{capture of local entity 'a' is required here}} expected-note {{within contract context introduced here}}

// Captured explicitly, or used in the body as well: nothing to diagnose.
int explicit_capture(int a) { return [a](int y) pre(a > 0) { return y; }(a); }
int explicit_generic(int a) { return [a](auto y) pre(a > 0) { return y; }(a); }
int explicit_ref_generic(int a) { return [&a](auto y) pre(a > 0) { return y; }(a); }
int used_in_body(int a) { return [&](auto y) pre(a > 0) { return y + a; }(a); }
int used_in_body_copy(int a) { return [=](auto y) pre(a > 0) { return y + a; }(a); }
