// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The handler of an expanded case condition has a copy for each candidate, and
// the closure type of a lambda-expression of the handler is a type of the
// copy. A function template that returns a closure type of its own (its return
// type is deduced) has a specialization for the type of the lambda of the copy,
// and the closure type that it returns is the one of that specialization:
// `twice(twice(l))` is a call of a specialization for the type of the call that
// is its argument, in each copy. The values are computed by hand.

#include <stdio.h>

struct P { int a, b; };

template <class F> auto twice(F f) {
  return [f](auto x) { return f(f(x)); };
}

template <class F, class G> auto compose(F f, G g) {
  return [f, g](auto x) { return f(g(x)); };
}

// l(x) = x + v; twice(l)(x) = x + 2v; twice(twice(l))(x) = x + 4v.
__attribute__((noinline)) int two_levels(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](int x) { return x + v; };
    return twice(twice(l))(1);
  }
  return -1;
}

__attribute__((noinline)) int three_levels(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](int x) { return x + v; };
    return twice(twice(twice(l)))(1);
  }
  return -1;
}

// compose(twice(l), compose(l, l))(1) = twice(l)(1 + 2v) = 1 + 4v.
__attribute__((noinline)) int composed(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](int x) { return x + v; };
    return compose(twice(l), compose(l, l))(1);
  }
  return -1;
}

// In the arm of a match.
__attribute__((noinline)) int in_match(P p) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      auto l = [&](int x) { return x + v; };
      do_return twice(twice(l))(1);
    };
    case _ => -1;
  };
}

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    int Got = (CALL);                                                         \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %d, expected %d\n", NAME, Got, (VALUE));                \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

int main() {
  EXPECT("two 0,5", two_levels({0, 5}), 21);
  EXPECT("two 3,0", two_levels({3, 0}), 13);
  EXPECT("three 0,5", three_levels({0, 5}), 41);
  EXPECT("three 3,0", three_levels({3, 0}), 25);
  EXPECT("compose 0,5", composed({0, 5}), 21);
  EXPECT("compose 3,0", composed({3, 0}), 13);
  EXPECT("match 0,5", in_match({0, 5}), 21);
  EXPECT("match 3,0", in_match({3, 0}), 13);
  EXPECT("none", two_levels({1, 1}), -1);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
