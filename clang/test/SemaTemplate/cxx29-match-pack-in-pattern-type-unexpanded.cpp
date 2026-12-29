// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

template <class... T> int f(int X) {
  return match (X) -> int { case T Y => Y; }; // expected-error {{contains unexpanded parameter pack 'T'}}
}
