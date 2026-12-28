// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// [expr.prim.lambda.capture]: a lambda-expression appearing in a default
// argument cannot capture any local entity, and the parameters of the function
// whose default argument it is are local entities. The capture was left out
// without a word for a function of a namespace (the lambda named the parameter
// of the function the closure does not hold: an unreachable in the code
// generator), and it was a failed assertion for the function of a class, whose
// default argument is parsed when the class is complete.

int g1(int x, int y = [x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                           // expected-note {{'x' declared here}}
int g2(int x, int y = [&x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                            // expected-note {{'x' declared here}}
int g3(int x, int y = [&] { return x; }()); // expected-error {{non-local lambda expression cannot have a capture-default}} \
                                           // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                           // expected-note {{'x' declared here}}
int g4(int x, int y = [=] { return x; }()); // expected-error {{non-local lambda expression cannot have a capture-default}} \
                                           // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                           // expected-note {{'x' declared here}}
int g5(int x, int y = [k = x] { return k; }()); // expected-error {{default argument references parameter 'x'}}

// A lambda that has no capture-default and no capture of the parameter is told
// what every lambda that names a local entity is.
int i1(int x, int y = [] { return x; }()); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} \
                                          // expected-note {{'x' declared here}} \
                                          // expected-note {{lambda expression begins here}} \
                                          // expected-note {{capture 'x' by value}} \
                                          // expected-note {{capture 'x' by reference}} \
                                          // expected-note {{default capture by value}} \
                                          // expected-note {{default capture by reference}}

// What is not a capture of a parameter stays valid.
int v1(int x, int y = [k = sizeof(x)] { return int(k); }());
int v2(int x, int y = [k = 1] { return k; }());
int v3(int x, int y = [] { return sizeof(x); }());
int v4(int x, int y = [] { return decltype(x)(1); }());
int v5(int x, int y = [](int z) { return z; }(1));
int v6(int x, int y = [] { int q = 1; return [q] { return q; }(); }());
int v7(int x, int y = [] { int q = 1; return [=] { return q; }(); }());
int v8(int x, int y = [] { int q = 1; return [&] { return q; }(); }());

// The function of a class: the default argument is parsed in the complete
// class, in the context of the member.
struct S {
  int v;
  int m1(int x, int y = [x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                              // expected-note {{'x' declared here}}
  int m2(int x, int y = [&x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                               // expected-note {{'x' declared here}}
  int m3(int x, int y = [=] { return x; }()); // expected-error {{non-local lambda expression cannot have a capture-default}} \
                                              // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                              // expected-note {{'x' declared here}}
  S(int x, int y = [x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                         // expected-note {{'x' declared here}}
  S(int x, int y, int z = [&y] { return y; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                                  // expected-note {{'y' declared here}}
  int i2(int x, int y = [] { return x; }()); // expected-error {{variable 'x' cannot be implicitly captured in a lambda with no capture-default specified}} \
                                             // expected-note {{'x' declared here}} \
                                             // expected-note {{lambda expression begins here}} \
                                             // expected-note {{capture 'x' by value}} \
                                             // expected-note {{capture 'x' by reference}} \
                                             // expected-note {{default capture by value}} \
                                             // expected-note {{default capture by reference}}
  int n1(int y = [] { return 1; }());
  int n2(int x, int y = [] { return int(sizeof(x)); }());
  int n3(int x, int y = [k = sizeof(x)] { return int(k); }());
};

// A function template, and a function of a class template.
template <class T> int t1(T x, T y = [x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                                            // expected-note {{'x' declared here}}
template <class T> int t2(T x, T y = [&x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                                             // expected-note {{'x' declared here}}
template <class T> int t3(T x, T y = [] { return T(1); }());
template <class T> struct TS {
  int m(T x, T y = [x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                          // expected-note {{'x' declared here}}
  int n(T x, T y = [] { return T(1); }());
};

// The default argument of the parameter of a lambda-expression.
auto l1 = [](int x, int y = [x] { return x; }()) { return y; }; // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                                                 // expected-note {{'x' declared here}}
auto l2 = [](int x, int y = [] { return int(sizeof(x)); }()) { return y; };

// The default argument of a function declared in a block: the entities of the
// block that are local to the function that has it are not captured either
// ([expr.prim.lambda.capture]), and its parameters are not.
void block() {
  int i = 1;
  extern int b1(int x, int y = [x] { return x; }()); // expected-error {{lambda expression in default argument cannot capture any entity}} \
                                                      // expected-note {{'x' declared here}}
  extern int b2(int = ([i] { return i; })()); // expected-error {{lambda expression in default argument cannot capture any entity}}
  extern int b3(int = ([=] { return 0; })());
  extern int b4(int = ([] { return sizeof(i); })());
}
