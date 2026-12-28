// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s

// The default argument of an explicit object lambda that is wrong was told where
// it is written. It was built once more for the call, and what it names was
// captured again, which was an assertion.

int f() {
  int cap = 1;
  auto l = [cap](this auto &&self, decltype(cap) x = cap) -> decltype(cap) { return x; }; // expected-error {{default argument references local variable 'cap' of enclosing function}}
  return l();
}
int g() {
  int cap = 1;
  auto l = [cap](this auto self, int x = cap) -> decltype(cap) { return x; }; // expected-error {{default argument references local variable 'cap' of enclosing function}}
  return l();
}
