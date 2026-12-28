// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The exception specification of a member function is parsed when the class is
// complete, in the context of the function, and the one of the definition is
// not. The variables that a do-expression in it declares were other ones, and
// the definition was rejected.

struct P {
  int a, b;
};
template <class T> struct S {
  int variable() noexcept(do -> bool { int p = 2; do_return p == 2; });
  int loop() noexcept(do -> bool { int s = 0; for (int i = 0; i < 3; ++i) { s += i; } do_return s == 3; });
  int binding() noexcept(do -> bool { P p{1, 2}; auto [x, y] = p; do_return x + y == 3; });
  int condition() noexcept(do -> bool { if (case [0, int a] or [int a, 0] = P{0, 2}) { do_return a == 2; } do_return false; });
  int pattern() noexcept(match (P{0, 2}) { case [0, int a] or [int a, 0] => a == 2; case _ => false; });
  template <class U> static int in_template() noexcept(do -> bool { T p = 2; U q = p; do_return q == 2; });
  int other() noexcept(do -> bool { int p = 2; int q = 3; do_return p == 2; }); // expected-note {{previous declaration is here}}
};
template <class T> int S<T>::variable() noexcept(do -> bool { int p = 2; do_return p == 2; }) { return 1; }
template <class T> int S<T>::loop() noexcept(do -> bool { int s = 0; for (int i = 0; i < 3; ++i) { s += i; } do_return s == 3; }) { return 1; }
template <class T> int S<T>::binding() noexcept(do -> bool { P p{1, 2}; auto [x, y] = p; do_return x + y == 3; }) { return 1; }
template <class T> int S<T>::condition() noexcept(do -> bool { if (case [0, int a] or [int a, 0] = P{0, 2}) { do_return a == 2; } do_return false; }) { return 1; }
template <class T> int S<T>::pattern() noexcept(match (P{0, 2}) { case [0, int a] or [int a, 0] => a == 2; case _ => false; }) { return 1; }
template <class T> template <class U> int S<T>::in_template() noexcept(do -> bool { T p = 2; U q = p; do_return q == 2; }) { return 1; }
template <class T> int S<T>::other() noexcept(do -> bool { int p = 2; int q = 3; do_return q == 2; }) { return 1; } // expected-error {{exception specification in declaration does not match previous declaration}}

static_assert(noexcept(S<int>().variable()) && noexcept(S<int>().loop()) &&
              noexcept(S<int>().binding()) && noexcept(S<int>().condition()) &&
              noexcept(S<int>().pattern()) && noexcept(S<int>::in_template<long>()));

struct Plain {
  int f(auto x) const noexcept(do -> bool { int p = 2; do_return p == 2; });
};
int Plain::f(auto x) const noexcept(do -> bool { int p = 2; do_return p == 2; }) { return x; }
static_assert(noexcept(Plain().f(1)));
