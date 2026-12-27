// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The constraints of the call operator of a lambda-expression in the
// postcondition of a function template name the result name of the function.
// They are not substituted when the lambda-expression is rebuilt for a
// specialization of the function: they are when the call operator is called,
// where the result name is not in the scope that is current (a generic lambda
// is checked from the deduction of its template arguments, which has a scope of
// its own, and a function that is instantiated at the end of the translation
// unit has no scope of the contract left). Each of them asserted ("declaration
// not instantiated in this scope").

template <class F> void late(F f) { f(1); }
template <class F> bool now(F f) { late(f); return true; }

// A generic lambda: a requires-expression, an atomic constraint that names the
// result and the parameter of the lambda, a nested lambda.
template <class T> int requires_expression(const T q) post(r : [&](auto x) requires requires { x + r; } { return x + r; }(1) > 0) { return q; }
template <class T> int atoms(const T q) post(r : [&](auto x) requires (sizeof(x) > 0 && sizeof(r) > 0) { return x; }(1) > 0) { return q; }
template <class T> int nested(const T q) post(r : [&](auto x) { return [&](auto y) requires (sizeof(r) > 0) { return y; }(x); }(1) > 0) { return q; }
// A lambda that is not a generic one, in a template.
template <class T> int not_generic(const T q) post(r : [&]() requires (sizeof(r) > 0) { return 1; }() > 0) { return q; }
// The type of the result is deduced.
template <class T> auto deduced(const T q) post(r : [&](auto x) requires (sizeof(r) > 0) { return x; }(1) > 0) { return q; }
auto deduced_plain(int q) post(r : [&](auto x) requires (sizeof(r) == sizeof(int)) { return x + 1; }(1) > 0) { return q; }
// Two postconditions, with the names that are not the same.
template <class T> T two_names(T t)
    post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1))
    post(s : [&](auto x) requires (sizeof(s) > 0) { return true; }(1)) { return t; }
// Members of class templates, in the class and outside of it, and of a class.
template <class T> struct C {
  T in_class(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1)) { return t; }
  T outside(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1));
  auto deduced(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1)) { return t; }
};
template <class T> T C<T>::outside(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1)) { return t; }
struct M {
  template <class T> T member_template(T t) post(r : [&](auto x) requires (sizeof(r) > 0) { return true; }(1)) { return t; }
};

// The call operator is called by a function that is instantiated at the end of
// the translation unit (a parameter of the function is what the constraint
// names, as it is in the function below).
template <class T> T result_late(T t) post(r : now([&](auto x) requires (sizeof(r) == sizeof(int)) { return x + 1; })) { return t; }
template <class T> T parameter_late(T t) pre(now([&](auto x) requires (sizeof(t) == sizeof(int)) { return x + 1; })) { return t; }

int uses() {
  int n = 0;
  n += requires_expression(2) + atoms(2) + nested(2) + not_generic(2) + deduced(2) + deduced_plain(2);
  n += requires_expression(2L) + atoms('a') + nested(2L) + not_generic('a') + deduced('a');
  n += two_names(1) + two_names('a');
  n += C<int>().in_class(1) + C<int>().outside(1) + C<int>().deduced(1) + C<char>().in_class('a');
  n += M().member_template(1) + M().member_template('a');
  n += result_late(1) + parameter_late(1);
  return n;
}
