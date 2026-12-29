// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The return type of a function that is not a template is deduced from its
// body, and the result name of its postcondition has no type until then: the
// contract is parsed after the body. A lambda in the postcondition is like one
// in any other function: a static_assert in it is evaluated, once, whether the
// lambda copies the result or not.

// Not copying the result.
auto byref_default(const int q) post(r : [&] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto byref_explicit(const int q) post(r : [&r] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto no_use(const int q) post(r : [&] { static_assert(false); return true; }()) { return q; } // expected-error {{static assertion failed}}
auto passes(const int q) post(r : [&] { static_assert(true); return r > 0; }()) { return q; }

// Copying the result.
auto copy_explicit(const int q) post(r : [r] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto copy_default(const int q) post(r : [=] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto copy_init(const int q) post(r : [x = r] { static_assert(false); return x > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto copy_in_nested(const int q) post(r : [&] { return [r] { static_assert(false); return r > 0; }(); }()) { return q; } // expected-error {{static assertion failed}}

// ... and one that holds is fine.
auto copy_ok(const int q) post(r : [r] { static_assert(sizeof(r) == 4); return r > 0; }()) { return q; }
auto copy_default_ok(const int q) post(r : [=] { static_assert(sizeof(r) == 4); return r > 0; }()) { return q; }
auto copy_init_ok(const int q) post(r : [x = r] { return x > 0; }()) { return q; }
auto copy_nested_ok(const int q) post(r : [&] { return [r] { return r > 0; }(); }()) { return q; }

// A function template instantiates the contract when it is used, with the
// result that is deduced then.
template <class T> auto tmpl_bad(const T q) post(r : [r] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}} expected-note {{while substituting into a lambda expression here}}
template <class T> auto tmpl_ok(const T q) post(r : [r] { static_assert(sizeof(r) == 4); return r > 0; }()) { return q; }
int use() { return tmpl_bad(1) + tmpl_ok(1); } // expected-note {{in instantiation of function template specialization 'tmpl_bad<int>' requested here}}
