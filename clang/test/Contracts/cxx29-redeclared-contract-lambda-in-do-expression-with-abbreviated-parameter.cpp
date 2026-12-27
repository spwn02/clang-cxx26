// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// The predicate of a function with a parameter of a placeholder type ('const
// auto q') is parsed twice, once in the class and once, after the declarator,
// at the definition outside of the class. The function is not a template yet
// when the second one is parsed, but a lambda in a do-expression of the
// predicate has to be as dependent as the one in the first one is: what the two
// of them capture is compared, and was a dependent type against one that is
// not.

struct M {
  int x = 0;
  int same(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); });
  int member(const auto q) pre(do { auto l = [&] { return x > q; }; do_return l(); });
  int parameter(const auto q) pre(do { auto l = [](int a) { return a > 0; }; do_return l(q); });
  int copy(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); });
  int other(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); });
};

int M::same(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); }) { return q; }
int M::member(const auto q) pre(do { auto l = [&] { return x > q; }; do_return l(); }) { return q; }
int M::parameter(const auto q) pre(do { auto l = [](int a) { return a > 0; }; do_return l(q); }) { return q; }
int M::copy(const auto q) pre(do { auto l = [=] { return q > 0; }; do_return l(); }) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}
int M::other(const auto q) pre(do { auto l = [&] { return q > 1; }; do_return l(); }) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}

int uses() {
  M m;
  return m.same(1) + m.member(1) + m.parameter(1);
}

// The same in a function that is not a member.
int free_same(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); });
int free_same(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); }) { return q; }
int free_copy(const auto q) pre(do { auto l = [&] { return q > 0; }; do_return l(); });
int free_copy(const auto q) pre(do { auto l = [=] { return q > 0; }; do_return l(); }) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}
