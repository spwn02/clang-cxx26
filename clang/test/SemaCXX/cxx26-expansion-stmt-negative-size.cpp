// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// The number of the elements was taken for a very large one.
struct Negative {
  static constexpr int a[2] = {};
  constexpr const int *begin() const { return a + 1; }
  constexpr const int *end() const { return a; }
};
void f() {
  template for (auto x : Negative()) {} // expected-error {{could not compute size of expansion}} expected-note {{constexpr evaluation hit maximum step limit; possible infinite loop?}}
}
