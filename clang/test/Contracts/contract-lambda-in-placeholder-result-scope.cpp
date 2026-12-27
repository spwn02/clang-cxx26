// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The return type of a function that is not a template is deduced from its
// body, and the result name of its postcondition has no type until then: the
// contract is built again when the function is defined. A lambda in the
// postcondition is not complete when it copies the result (a member of the
// closure type that has the type of the result cannot be laid out, a call of it
// asks for that), and is built again with it. A lambda that does not copy it is
// what it is as soon as it is written: a static_assert in it is evaluated, not
// left for a function that never evaluates it.

// Not copying the result: checked as written.
auto byref_default(const int q) post(r : [&] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto byref_explicit(const int q) post(r : [&r] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}}
auto no_use(const int q) post(r : [&] { static_assert(false); return true; }()) { return q; } // expected-error {{static assertion failed}}
auto passes(const int q) post(r : [&] { static_assert(true); return r > 0; }()) { return q; }

// Copying the result: the static_assert is evaluated when the contract is built
// again.
auto copy_explicit(const int q) post(r : [r] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}} expected-note {{while substituting into a lambda expression here}}
auto copy_default(const int q) post(r : [=] { static_assert(false); return r > 0; }()) { return q; } // expected-error {{static assertion failed}} expected-note {{while substituting into a lambda expression here}}
auto copy_init(const int q) post(r : [x = r] { static_assert(false); return x > 0; }()) { return q; } // expected-error {{static assertion failed}} expected-note {{while substituting into a lambda expression here}}
auto copy_in_nested(const int q) post(r : [&] { return [r] { static_assert(false); return r > 0; }(); }()) { return q; } // expected-error {{static assertion failed}} expected-note 2 {{while substituting into a lambda expression here}}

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
