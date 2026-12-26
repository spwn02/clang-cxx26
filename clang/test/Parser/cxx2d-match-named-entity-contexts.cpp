// RUN: %clang_cc1 -std=c++26 -fsyntax-only -Wno-unused-value -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wno-unused-value -verify %s

// expected-no-diagnostics

// A match selection is recognized by the name `match` that begins it, and the
// recognition does not look the name up as the declaration of a type or of an
// entity does. A type, a function, a function object, a variable, a lambda or a
// member that is named `match` is what it names, in every place an expression
// is parsed (after a comma, as a template argument, in sizeof, in alignas, as
// a statement, in the condition and the init-statement of a statement), in
// C++26 and in C++29.

namespace T1 {
  struct match { match() = default; constexpr match(int v) : v(v) {} int v = 0; int m() const { return v; } };
  int a = (0, match(2)).v;
  int b = (match(1), 3);
  int c = sizeof match(8);
  int d = sizeof(match);
  alignas(match) char e[4];
  template <class X> struct S {};
  S<match> s1;
  S<match*> s2;
  void f(int p) {
    match x;
    match (y);
    match *z = nullptr;
    match &w = x;
    match q(3);
    match r{4};
    (void)(p, match(2));
    p = 1, match(2);
    for (match i(1); p < 2; p++, match(3)) {}
    if (match v(1); v.v) {}
    int n = (1, 2, match(5)).v;
    auto t = match(6);
    (void)t.m();
  }
}
namespace T2 {
  constexpr int match(int v) { return v; }
  int a = (0, match(2));
  int b = (match(1), 3);
  int c = sizeof match(8);
  template <int N> struct S {};
  S<match(3)> s1;
  S<match(4) + 1> s2;
  alignas(match(8)) char e[8];
  void f(int p) {
    (void)(p, match(2));
    p = 1, match(2);
    for (int i = 0; i < 2; i++, match(3)) {}
    int n = (1, 2, match(5));
    int m = match(match(2));
    if (match(1)) {}
    switch (match(2)) { default: break; }
  }
}
namespace T3 {
  struct F { constexpr int operator()(int v) const { return v; } };
  constexpr F match;
  int a = (0, match(2));
  int c = sizeof match(8);
  template <int N> struct S {};
  S<match(3)> s1;
  alignas(match(8)) char e[8];
  void f(int p) {
    (void)(p, match(2));
    p = 1, match(2);
    int n = (1, 2, match(5));
  }
}
namespace T4 {
  template <class T> constexpr T match(T v) { return v; }
  int a = (0, match<int>(2));
  int b = (0, match(2));
  template <int N> struct S {};
  S<match<int>(3)> s1;
  S<match(4)> s2;
  int c = sizeof match(8);
  template <class U> void g(U u) { (void)(0, match(u)); (void)(0, match<U>(u)); }
}
namespace T5 {
  int match = 3;
  int a = (0, match);
  int b = (match, 3);
  int c = sizeof match;
  template <int N> struct S {};
  void f() {
    int n = (1, match);
    match = 4, match;
    (void)(match + 1, match);
  }
}
namespace T6 {
  // a lambda named match, and a member named match
  auto match = [](int v) { return v; };
  int a = (0, match(2));
  struct M { int match(int v) { return v; } int g() { return (0, match(2)); } int h() { return sizeof match(3); } };
}
namespace T7 {
  // declarations that start with a name that is not declared
  void f(int p) {
    int match = 1;
    (void)(p, match);
    {
      struct match {};
      match m; (void)m;
    }
  }
}
