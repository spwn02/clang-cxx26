// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify=expected,before26 %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A generic lambda that names a local reference in an expression that depends
// on its parameter captures the reference if it has a capture-default. The
// reference is usable without a capture only when it is bound to an object
// that a constant expression can name.

int f(int a) { int &v = a; auto l = [&](auto q) { return v + q; }; return l(0); }
int g(int a) { int &v = a; auto l = [&](int q) { return v + q; }; return l(0); }
template <class T> int h(T a) { T &v = a; auto l = [&](auto q) { return v + q; }; return l(0); }
int x = h(1);
int k(int a) { int &v = a; auto l = [=](auto q) { return v + q; }; return l(0); }
int m(int a) { const int &v = a; auto l = [&](auto q) { return v + q; }; return l(0); }
int n(int a) { int &v = a; auto l = [&](auto q) { return [&](auto r) { return v + q + r; }(1); }; return l(0); }
int s(int a) { static int z; int &v = z; auto l = [&](auto q) { return v + q; }; return l(0); }
int s2(int a) { static int z; int &v = z; auto l = [](auto q) { return v + q; }; return l(0); }

int e(int a) {
  int &v = a; // #v
  auto l = [](auto q) { return v + q; }; // #l
  // before26-error@#l {{variable 'v' cannot be implicitly captured in a lambda with no capture-default specified}}
  // before26-note@#v {{'v' declared here}}
  // before26-note@#l {{lambda expression begins here}}
  // before26-note@#l 2 {{capture 'v' by}}
  // before26-note@#l 2 {{default capture by}}
  // expected-error@#l {{variable 'v' cannot be implicitly captured in a lambda with no capture-default specified}}
  // expected-note@#v {{'v' declared here}}
  // expected-note@#l {{lambda expression begins here}}
  // expected-note@#l 2 {{capture 'v' by}}
  // expected-note@#l 2 {{default capture by}}
  return l(0); // expected-note {{in instantiation of function template specialization}}
}
