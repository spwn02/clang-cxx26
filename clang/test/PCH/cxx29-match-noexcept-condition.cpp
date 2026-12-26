// RUN: %clang_cc1 -std=c++2d -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++2d -include-pch %t -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -emit-pch -o %t.header -x c++-header %s
// RUN: %clang_cc1 -std=c++2d -include-pch %t.header -fsyntax-only -verify %s
// expected-no-diagnostics

// A match in the noexcept specifier of a function template and of a generic
// lambda. The type of the function holds the specifier, and reading the type
// profiles it: the profile of the match reads the initializer of its hidden
// variable, which is a lazily loaded declaration statement, while the reader is
// in the middle of reading the type.

#ifndef HEADER
#define HEADER

template <class T>
constexpr int g(T w) noexcept(match (sizeof(w)) -> bool {
  case 4 => true;
  case _ => false;
}) {
  return 1;
}

inline constexpr auto lam = [](auto w) noexcept(match (sizeof(w)) -> bool {
  case 4 => true;
  case _ => false;
}) {
  return 2;
};

struct S {
  template <class T>
  static constexpr int h(T w) noexcept(match (w) -> bool {
    case int => true;
    case _ => false;
  }) {
    return 3;
  }
};

#else

static_assert(noexcept(g(1)));
static_assert(!noexcept(g(1.0)));
static_assert(noexcept(lam(1)));
static_assert(!noexcept(lam(1.0)));
static_assert(noexcept(S::h(1)));
static_assert(!noexcept(S::h(1.0)));
static_assert(g(1) + lam(1.0) + S::h(2) == 6);

#endif
