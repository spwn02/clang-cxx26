// RUN: %clang_cc1 -std=c++29 -fsyntax-only -fcxx-exceptions -verify %s

template <class T> struct InClass {
  template <class U> friend int f(InClass, U X)
      pre([](auto Z) requires(sizeof(U) == 1) { return true; }(X)) { return X; }
  // expected-error@-1 {{no matching function for call to object of type}}
  // expected-note@-2 {{candidate template ignored: constraints not satisfied}}
  // expected-note@-3 {{because 'sizeof(long long) == 1' (8 == 1) evaluated to false}}
};
int A = f(InClass<char>(), 0LL); // expected-note {{in instantiation of}}

// A lambda in a requires-expression of the contract of a template is no local
// lambda either (this was an assertion).
template <class T> int g(T X) pre(requires { [&] { return X; }(); }) { return X; }
// expected-error@-1 {{non-local lambda expression cannot have a capture-default}}
