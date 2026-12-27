// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// A lambda that copies the result name of a postcondition of a function whose
// return type is deduced is dependent although the function is not a template
// (its type is not known before the function is defined). A pack declaration
// in it is as outside of a template as it is in a function that is not a
// template, and was accepted, and then looked for a pack that was not
// expanded.

struct Q { int a, b; };

auto deduced_copy(const int q) post(r : [=] { auto [...xs] = Q{(int)r, 2}; return (xs + ...) > 2; }()) { return q; } // expected-error {{pack declaration outside of template}}
auto deduced_reference(const int q) post(r : [&] { auto [...xs] = Q{(int)r, 2}; return (xs + ...) > 2; }()) { return q; } // expected-error {{pack declaration outside of template}}
int named_copy(const int q) post(r : [=] { auto [...xs] = Q{(int)r, 2}; return (xs + ...) > 2; }()) { return q; } // expected-error {{pack declaration outside of template}}
int parameter(const int q) pre([=] { auto [...xs] = Q{(int)q, 2}; return (xs + ...) > 2; }()) { return q; } // expected-error {{pack declaration outside of template}}
int body(const int q) { return [=] { auto [...xs] = Q{(int)q, 2}; return (xs + ...) > 2; }(); } // expected-error {{pack declaration outside of template}}

// In a template, and in a generic lambda, a pack declaration is as it is
// anywhere else.
template <class T> auto in_template(const T q) post(r : [=] { auto [...xs] = Q{(int)r, 2}; return (xs + ...) > 2; }()) { return q; }
auto generic_lambda(const int q) post(r : [=](auto) { auto [...xs] = Q{(int)r, 2}; return (xs + ...) > 2; }(0)) { return q; }
int in_template_uses = in_template(1) + generic_lambda(1);
