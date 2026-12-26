// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A function-contract-specifier-seq of a lambda that is ill-formed for the
// instantiation of the template that holds the lambda is diagnosed once, and
// the lambda-expression is ill-formed, as it is for an ill-formed body (the
// function holding the lambda is a substitution failure, or an error). The
// instantiation of the call operator of a generic lambda, later, found a
// specifier with no contract in it that was not invalid, and asserted
// (ContractSpecifierDecl::Create). A specifier that did not parse at all, in a
// template, did the same when the template was instantiated.

// A generic lambda in a function template.
template <class T> int generic(T) {
  auto l = [](auto a) pre(sizeof(T::nope) > 0) { return a; }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
  return l(4);
}
int use_generic() { return generic(1); } // expected-note {{in instantiation of function template specialization 'generic<int>' requested here}}

// The postcondition of a generic lambda, with a result name.
template <class T> int generic_post(T) {
  auto l = [](auto a) post(r: sizeof(T::nope) > 0) { return a; }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
  return l(4);
}
int use_generic_post() { return generic_post(1); } // expected-note {{in instantiation of function template specialization 'generic_post<int>' requested here}}

// A lambda that is not generic.
template <class T> int plain(T) {
  auto l = [](int a) pre(sizeof(T::nope) > 0) { return a; }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
  return l(4);
}
int use_plain() { return plain(1); } // expected-note {{in instantiation of function template specialization 'plain<int>' requested here}}

// A variable template.
template <class T> int variable = []{ // expected-note {{while substituting into a lambda expression here}}
  auto l = [](auto a) pre(sizeof(T::nope) > 0) { return a; }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
  return l(4);
}();
int use_variable = variable<int>; // expected-note {{in instantiation of variable template specialization 'variable<int>' requested here}}

// A member of a class template.
template <class T> struct Member {
  int member() {
    auto l = [](auto a) pre(sizeof(T::nope) > 0) { return a; }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
    return l(4);
  }
};
int use_member = Member<int>().member(); // expected-note {{in instantiation of member function 'Member<int>::member' requested here}}

// A generic lambda in a generic lambda.
template <class T> int nested(T) {
  auto outer = [](auto x) { // expected-note {{while substituting into a lambda expression here}}
    auto inner = [](auto a) pre(sizeof(T::nope) > 0) { return a; }; // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
    return inner(x);
  };
  return outer(4);
}
int use_nested() { return nested(1); } // expected-note {{in instantiation of function template specialization 'nested<int>' requested here}}

// A lambda in the declaration of a function template, whose substitution is
// done twice, by the explicit arguments and by the deduction: the error is
// reported once.
template <class T> auto probe(int) -> decltype([](int a) pre(sizeof(T::nope) > 0) { return a; }(1)); // expected-error {{type 'int' cannot be used prior to '::' because it has no members}} expected-note {{while substituting into a lambda expression here}}
template <class T> int probe(long);
int use_probe() { return probe<int>(1); } // expected-note {{while substituting explicitly-specified template arguments into function template 'probe'}}

// A specifier that did not parse, in a template, and the template used.
template <class T> int unparsed(T a) pre a > 1 { return a; } // expected-error {{expected '(' after 'pre'}}
int use_unparsed() { return unparsed(1); }

template <class T> int unparsed_result(T a) post r: r > 1 { return a; } // expected-error {{expected '(' after 'post'}}
int use_unparsed_result() { return unparsed_result(1); }
