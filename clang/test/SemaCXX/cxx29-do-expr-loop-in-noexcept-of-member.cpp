// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The two loops do not have the same body.
template <class T> struct S {
  int f() noexcept(do { int s = 0; for (int i = 0; i < 3; ++i) { s += 1; } s += 10; do_return s == 13; }); // expected-note {{previous declaration is here}}
  int g() noexcept(do { int s = 0; for (int i = 0; i < 3; ++i) { s += 1; } s += 10; do_return s == 13; });
};
template <class T> int S<T>::f() noexcept(do { int s = 0; for (int i = 0; i < 3; ++i) { s += 1; s += 10; } do_return s == 13; }) { return 1; } // expected-error {{exception specification in declaration does not match previous declaration}}
template <class T> int S<T>::g() noexcept(do { int s = 0; for (int i = 0; i < 3; ++i) { s += 1; } s += 10; do_return s == 13; }) { return 1; }
static_assert(noexcept(S<int>().g()));
