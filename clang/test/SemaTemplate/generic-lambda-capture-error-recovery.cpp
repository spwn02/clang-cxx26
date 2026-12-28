// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A generic lambda in the declaration of a function template that names a
// parameter it does not capture: the call of it instantiated its call operator
// after the error, and the compiler asserted ("declaration not instantiated in
// this scope").

template <class T>
auto no_capture(T x) // expected-note {{'x' declared here}} expected-note {{candidate template ignored: substitution failure [with T = int]}}
    -> decltype([](auto y) { return y + x; }(1L)) { // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} \
                                                    // expected-note {{lambda expression begins here}} \
                                                    // expected-note 2 {{capture 'x' by}} \
                                                    // expected-note 2 {{default capture by}} \
                                                    // expected-note {{while substituting into a lambda expression here}}
  return x;
}
long use_no_capture = no_capture(3); // expected-error {{no matching function for call to 'no_capture'}} \
                                     // expected-note {{while substituting deduced template arguments into function template 'no_capture' [with T = int]}}

template <class T>
auto by_default(T x) -> decltype([=](auto y) { return y + x; }(1L)) { // expected-error {{non-local lambda expression cannot have a capture-default}} \
                                                                      // expected-note {{candidate template ignored: substitution failure [with T = int]}}
  return x;
}
long use_by_default = by_default(3); // expected-error {{no matching function for call to 'by_default'}}
