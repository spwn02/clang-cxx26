// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The flow of the body of a do-expression is analyzed in a template: the value
// of a label that depends on a parameter is not known there.

template <int N> constexpr int label() {
  return do -> int {
    switch (3) {
    case N: do_return 1;
    default: do_return 2;
    }
  };
}
static_assert(label<3>() == 1);
static_assert(label<4>() == 2);

template <int N> constexpr int nextToKnownLabels() {
  return do -> int {
    switch (3) {
    case 2: do_return 0;
    case N: do_return 1;
    case 3: do_return 2;
    }
  };
}
static_assert(nextToKnownLabels<5>() == 2);

template <int N, int M> constexpr int range() {
  return do -> int {
    switch (3) {
    case N ... M: do_return 1;
    default: do_return 2;
    }
  };
}
static_assert(range<1, 5>() == 1);
static_assert(range<4, 5>() == 2);

template <int N> constexpr int inLambda() {
  return [](auto x) {
    return do -> int {
      switch (3) {
      case N + sizeof(x): do_return 1;
      default: do_return 2;
      }
    };
  }('a');
}
static_assert(inLambda<2>() == 1);
static_assert(inLambda<3>() == 2);
