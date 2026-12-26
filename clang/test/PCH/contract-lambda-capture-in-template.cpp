// The contract specifier of a lambda in a template, substituted with the lambda
// (Contracts/contract-lambda-capture-in-template.cpp), is part of the AST that a
// precompiled header holds: a lambda that was instantiated, including one that
// outlived the function that made it, still checks its contract after the round
// trip, and a lambda instantiated after it is read has it too.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++26 -x c++-header -emit-pch -o %t/h.pch %t/h.h
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h.pch -fsyntax-only -verify %t/u.cpp
// Also with templates instantiated while building the PCH.
// RUN: %clang_cc1 -std=c++26 -fpch-instantiate-templates -x c++-header -emit-pch -o %t/h2.pch %t/h.h
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h2.pch -fsyntax-only -verify %t/u.cpp

//--- h.h
template <class T> constexpr int g(T) {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; };
  auto lg = [n](auto a) pre(a > n) { return a + n; };
  return l(4) + lg(5);
}
inline constexpr int in_header = g(1);
template <class T> constexpr auto mk(T) {
  int n = 3;
  return [n](auto a) pre(a > n) { return a + n; };
}
inline constexpr auto stored = mk(1);
template <class T> constexpr auto mk_plain(T) {
  int n = 3;
  return [n](int a) pre(a > n) { return a + n; };
}
inline constexpr auto stored_plain = mk_plain(1);
//--- u.cpp
// expected-error@* 3 {{contract failed during execution of constexpr function}}
static_assert(in_header == 4 + 3 + 5 + 3);
static_assert(g(1L) == 15);
static_assert(stored(4) == 7);
static_assert(stored_plain(4) == 7);
constexpr int bad = stored(2); // expected-error {{must be initialized by a constant expression}} expected-note {{in call to}}
constexpr int bad_plain = stored_plain(2); // expected-error {{must be initialized by a constant expression}} expected-note {{in call to}}
constexpr auto fresh = mk(1.0);
static_assert(fresh(5) == 8);
constexpr int bad_fresh = fresh(1); // expected-error {{must be initialized by a constant expression}} expected-note {{in call to}}
