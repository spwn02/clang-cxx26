// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// The initializers of the members and the bases of a class that a predicate
// declares are part of the predicate.

int f(const int q) pre([] { // expected-note {{contract previously specified}}
  struct L {
    int x;
    L(int v) : x(v) {}
  };
  return L(1).x > 0;
}());
int f(const int q) pre([] {
  struct L {
    int x;
    L(int v) : x(v) {}
  };
  return L(1).x > 0;
}());
int f(const int q) pre([] { // expected-error {{differs in contract specifier}} expected-note {{in contract specified here}}
  struct L {
    int x;
    L(int v) : x(v + 1) {}
  };
  return L(1).x > 0;
}());

struct B {
  int b;
};
template <class T> int g(const T q) pre([=] {
  struct L : B {
    T x, y;
    L(T v) : B{1}, x{v}, y(x) {}
  };
  return L(q).x > 0;
}());
template <class T> int g(const T q) pre([=] {
  struct L : B {
    T x, y;
    L(T v) : B{1}, x{v}, y(x) {}
  };
  return L(q).x > 0;
}()) {
  return q;
}
int use = g(1);

template <class T> int h(const T q) pre([=] { // expected-note {{contract previously specified}}
  struct L : B {
    T x;
    L(T v) : B{1}, x{v} {}
  };
  return L(q).x > 0;
}());
template <class T> int h(const T q) pre([=] { // expected-error {{differs in contract specifier}} expected-note {{in contract specified here}}
  struct L : B {
    T x;
    L(T v) : B{2}, x{v} {}
  };
  return L(q).x > 0;
}()) {
  return q;
}
