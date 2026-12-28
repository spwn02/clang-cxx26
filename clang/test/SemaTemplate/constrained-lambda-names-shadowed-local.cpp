// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The constraint of a lambda in a function template names the variable of the
// block that the lambda is in, not the first variable of the function that has
// the same name.

template <class T> constexpr int f(T t) {
  int s = 0;
  { T x = t; auto l = [](auto y) requires (sizeof(x) == 4) { return 1; }; s = requires { l(1); }; }
  { char x = 0; auto l = [](auto y) requires (sizeof(x) == 1) { return 1; }; s = s * 10 + requires { l(1); }; }
  { T x = t; auto l = [](auto y) requires (sizeof(x) == 1) { return 1; }; s = s * 10 + requires { l(1); }; }
  return s;
}
static_assert(f(1) == 110);
static_assert(f('a') == 11);
