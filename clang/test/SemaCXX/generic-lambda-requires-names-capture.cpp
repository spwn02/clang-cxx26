// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// A nested requirement in a generic lambda names a variable around the lambda.
// In an expansion statement the compiler crashed.

constexpr int each(int v) {
  int s = 0;
  template for (constexpr int i : {4, 8}) {
    auto l = [&](auto x) { if constexpr (requires { requires sizeof(v) == i; }) return 1; else return 2; };
    s = s * 10 + l(1);
  }
  return s;
}
static_assert(each(4) == 12);
constexpr int each_local(int v) {
  int s = 0;
  template for (constexpr int i : {4, 8}) {
    auto w = v;
    auto l = [&](auto x) { if constexpr (requires { requires sizeof(w) == i; }) return 1; else return 2; };
    s = s * 10 + l(1);
  }
  return s;
}
static_assert(each_local(4) == 12);
constexpr int f(auto v) { auto l = [&](auto x) { if constexpr (requires { requires sizeof(v) == 4; }) return 1; else return 2; }; return l(1); }
static_assert(f(4L) == 2 && f(4) == 1);
constexpr int g(int v) { auto l = [&](auto x) { return requires { requires sizeof(v) == sizeof(x); v + x; requires requires { requires sizeof(v + x) == 4; }; }; }; return l(1) * 10 + l('a'); }
static_assert(g(4) == 10);
constexpr int h(int v) { auto l = [=](auto x) { return [&](auto y) { return requires { requires sizeof(v) == sizeof(x) + sizeof(y) - 1; } ? v : 0; }('a'); }; return l(1) * 10 + l('a'); }
static_assert(h(4) == 40);
