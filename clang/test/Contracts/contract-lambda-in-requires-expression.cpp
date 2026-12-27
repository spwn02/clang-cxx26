// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A lambda-expression in a requires-expression is a hard error when its body
// is ill-formed for the argument (what is in the body is not the immediate
// context). Its contract assertions are what the body is: the predicate of one
// that is ill-formed for the argument is a hard error too. The contract of a
// lambda was not visited when the template parameters that the lambda uses were
// collected (the parameter was not substituted before the constraint is
// checked, which made the constraint satisfied silently, as if the predicate
// were not there).

// The body: a hard error.
template <class T> concept InBody = requires { [](int a) { return sizeof(T::nope) > 0; }(1); }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}} expected-note {{in instantiation of requirement here}} expected-note {{while substituting template arguments into constraint expression here}}
template <InBody T> int body(T) { return 1; } // expected-note {{while checking the satisfaction of concept 'InBody<int>' requested here}}
int body(...) { return 2; }
int use_body() { return body(1); } // expected-note {{while checking constraint satisfaction for template 'body<int>' required here}} expected-note {{while substituting deduced template arguments into function template 'body' [with T = int]}}

// The precondition: the same.
template <class T> concept InPre = requires { [](int a) pre(sizeof(T::nope) > 0) { return a; }(1); }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}} expected-note {{in instantiation of requirement here}} expected-note {{while substituting template arguments into constraint expression here}}
template <InPre T> int pre_(T) { return 1; } // expected-note {{while checking the satisfaction of concept 'InPre<int>' requested here}}
int pre_(...) { return 2; }
int use_pre() { return pre_(1); } // expected-note {{while checking constraint satisfaction for template 'pre_<int>' required here}} expected-note {{while substituting deduced template arguments into function template 'pre_' [with T = int]}}

// The postcondition, with a result name.
template <class T> concept InPost = requires { [](int a) post(r : sizeof(T::nope) > 0) { return a; }(1); }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}} expected-note {{in instantiation of requirement here}} expected-note {{while substituting template arguments into constraint expression here}}
template <InPost T> int post_(T) { return 1; } // expected-note {{while checking the satisfaction of concept 'InPost<int>' requested here}}
int post_(...) { return 2; }
int use_post() { return post_(1); } // expected-note {{while checking constraint satisfaction for template 'post_<int>' required here}} expected-note {{while substituting deduced template arguments into function template 'post_' [with T = int]}}

// A predicate that is well-formed: the constraint is satisfied, and the
// overload with the constraint is the one that is called.
template <class T> concept Fine = requires { [](int a) pre(sizeof(T) > 0) { return a; }(1); };
template <Fine T> constexpr int fine(T) { return 1; }
constexpr int fine(...) { return 2; }
static_assert(fine(1) == 1);
