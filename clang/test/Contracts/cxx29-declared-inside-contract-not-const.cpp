// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A variable that is declared inside the contract assertion (by a do-expression,
// a match, a lambda) is not const, wherever the assertion is: it was const
// where the context that the assertion is pushed in is the context of the
// variable (a contract_assert in a function, the predicate of a member declared
// in a class, a template), and not at namespace scope. What is outside of the
// assertion is const, also what the enclosing assertion declares (for an
// assertion nested in its predicate).

// A contract_assert in the body of a function.
int in_body_do(int q) {
  contract_assert(do { int y = q; ++y; do_return y > 0; });
  return 0;
}
int in_body_match(int q) {
  contract_assert(match (q) { case int w => ++w > 0; });
  return 0;
}
int in_body_lambda(int q) {
  contract_assert([](int a) { int k = a; ++k; ++a; return k > 0; }(q));
  return 0;
}
int in_body_outside(int q) {
  int y = q;
  contract_assert(do { do_return ++y > 0; }); // expected-error {{cannot assign to variable 'y' because it is considered 'const' inside of a contract}}
  return 0;
}
int in_body_outside_parameter(int q) {
  contract_assert(do { do_return ++q > 0; }); // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
  return 0;
}

// The predicate of a function contract specifier: at namespace scope, in a
// namespace, in a class, of a member, of a template.
int at_namespace_match(int q) pre(match (q) { case int w => ++w > 0; });
int at_namespace_do(int q) pre(do { int y = q; ++y; do_return y > 0; });
namespace N {
int in_namespace_match(int q) pre(match (q) { case int w => ++w > 0; });
int in_namespace_do(int q) pre(do { int y = q; ++y; do_return y > 0; });
}
struct S {
  int match_member(int q) pre(match (q) { case int w => ++w > 0; });
  int do_member(int q) pre(do { int y = q; ++y; do_return y > 0; });
  static int static_member(int q) pre(do { int y = q; ++y; do_return y > 0; });
  int lambda_member(int q) pre([](int a) { int k = a; ++k; return k > 0; }(q));
  int outside_member(int q) pre(do { do_return ++q > 0; }); // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
};
template <class T>
int in_template_match(T q) pre(match (q) { case int w => ++w > 0; });
template <class T>
int in_template_do(T q) pre(do { T y = q; ++y; do_return y > 0; });
template <class T>
int in_template_outside(T q) pre(do { do_return ++q > 0; }); // expected-error {{cannot assign to variable 'q' because it is considered 'const' inside of a contract}}
int use() { return in_template_match(1) + in_template_do(1); }
int use_outside() { return in_template_outside(1); } // expected-note {{in instantiation of function template specialization 'in_template_outside<int>' requested here}}

// A postcondition: the result is outside, a variable of the predicate is not.
int in_post(int q) post(r : do { int y = r; ++y; do_return y > 0; }) { return q; }
int in_post_result(int q) post(r : do { do_return ++r > 0; }) { return q; } // expected-error {{cannot assign to variable 'r' because it is considered 'const' inside of a contract}}

// A contract assertion in the predicate of another one: what the outer one
// declares is outside of the nested one.
int nested_inside(int q) {
  contract_assert(do { int y = q; contract_assert(do { int z = y; ++z; do_return z > 0; }); do_return y > 0; });
  return 0;
}
int nested_outer_variable(int q) {
  contract_assert(do { int y = q; contract_assert(++y > 0); do_return y > 0; }); // expected-error {{cannot assign to variable 'y' because it is considered 'const' inside of a contract}}
  return 0;
}
int nested_outer_modified_in_outer(int q) {
  contract_assert(do { int y = q; ++y; contract_assert(y > 0); do_return y > 0; });
  return 0;
}
