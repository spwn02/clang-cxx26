// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// [expr.const]: an immediate invocation that is a subexpression of another one is
// not immediate-escalating, also when it is no constant expression itself.
consteval const int *address(const int &r) { return &r; }
consteval int deref(const int *p) { return *p; }
struct Str {
  int *p; int n;
  constexpr Str(int k) : p(new int[k]), n(k) {}
  constexpr ~Str() { delete[] p; }
  Str(const Str &) = delete;
};
consteval Str make(int k) { return Str(k); }
consteval int length(const Str &s) { return s.n; }
int g = 5; // expected-note 2 {{declared here}}

template <class T> constexpr int f(T r) { return length(make(4)) + deref(address(5)) + r; }
auto l = [](int r) { return length(make(4)) + r; };
struct S { int r = g; int m = length(make(4)); };
struct D : S { int k = deref(address(5)); };
int u() { S s; D d; return f(g) + l(g) + s.m + d.k; }

// One that is not is.
template <class T> constexpr int f2(T r) { return length(make(4)) + *address(r); } // expected-note {{'f2<int>' is an immediate function because its body contains a call to a consteval function 'address' and that call is not a constant expression}}
auto l2 = [](int r) { return length(make(4)) + *address(r); };
constexpr int ok = f2(1) + l2(2);
int e1() { return f2(g); } // expected-error {{call to immediate function 'f2<int>' is not a constant expression}} expected-note {{read of non-const variable 'g' is not allowed in a constant expression}}
int e2() { return l2(g); } // expected-error {{is not a constant expression}} expected-note {{read of non-const variable 'g' is not allowed in a constant expression}}
