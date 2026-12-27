// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wunused-value -verify %s

// What a copy of the handler of an expanded case condition makes necessary is
// code of its own: the template that the copy instantiates (a constexpr
// function, a function whose return type is deduced, a member of a class, the
// call operator of a generic lambda that is declared outside) is instantiated
// for the type of each alternative, and what it tells (a warning at a place in
// the template) is told for each of those types. It is not the diagnostic of
// the copy that is told once for the copies: there are as many as the types.

struct Q { int x; long y; };

template <class T> constexpr int gc(T x) {
  x + 1; // expected-warning 2 {{expression result unused}}
  return 1;
}

template <class T> auto ga(T x) {
  x + 1; // expected-warning 2 {{expression result unused}}
  return 1;
}

template <class T> struct S {
  constexpr int m(T x) const {
    x + 1; // expected-warning 2 {{expression result unused}}
    return 1;
  }
};

auto gl = [](auto x) {
  x + 1; // expected-warning 2 {{expression result unused}}
  return 1;
};

long e1(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    return gc(a); // expected-note 2 {{in instantiation of function template specialization 'gc<}}
  }
  return -1;
}

long e2(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    return ga(a); // expected-note 2 {{in instantiation of function template specialization 'ga<}}
  }
  return -1;
}

long e3(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    return S<decltype(a)>{}.m(a); // expected-note 2 {{in instantiation of member function 'S<}}
  }
  return -1;
}

long e4(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    return gl(a); // expected-note 2 {{in instantiation of function template specialization '(lambda)::operator()<}}
  }
  return -1;
}

// A diagnostic of the handler itself is told once, whatever the number of the
// alternatives.
long e5(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    a + 1; // expected-warning {{expression result unused}}
    return 1;
  }
  return -1;
}

// The same type in each alternative is one instantiation, and tells once.
template <class T> constexpr int gd(T x) {
  x + 1; // expected-warning {{expression result unused}}
  return 1;
}

struct R { int x; int y; };

long e6(R r) {
  if (case [int a, 0] or [0, int a] = r) {
    return gd(a); // expected-note {{in instantiation of function template specialization 'gd<int>' requested here}}
  }
  return -1;
}
