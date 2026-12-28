// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A variable with static storage duration that the body of an expansion
// statement declares is one variable for each iteration, however many copies of
// the handler of an expanded case condition the statement is in (the handler is
// one statement, so the expansion statement is one: the copies for the
// alternatives declare the variables of the iterations again, and the ones for
// an iteration are one variable when they have one type). The values are
// computed by hand.

#include <stdio.h>

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    int Got = (CALL);                                                         \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %d, expected %d\n", NAME, Got, (VALUE));                \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

struct P { int a, b; };

// One iteration, one variable: 1 2 3.
__attribute__((noinline)) int one_iteration(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    template for (auto x : {1}) {
      static int n = 0;
      return ++n;
    }
  }
  return -1;
}

// A variable for each of two iterations, and an initializer that names the
// element: n0 starts from 10 and n1 from 20, whichever alternative reaches
// them first. {0,10} and {10,0} are the two alternatives with v 10.
__attribute__((noinline)) int two_iterations(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    template for (auto x : {10, 20}) {
      static int n = x;
      if (v == x)
        return ++n;
    }
  }
  return -1;
}

// The closure type of a lambda that an iteration declares is one for the
// iteration, and so are its variable and its call operator: each call adds one
// to the variable of the closure type of each of the two iterations.
__attribute__((noinline)) int lambda_of_iteration(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = v * 0;
    template for (auto x : {1, 2}) {
      auto l = [] {
        static int n = 0;
        return ++n;
      };
      r += l();
    }
    return r;
  }
  return -1;
}

int main() {
  EXPECT("one 0,1", one_iteration({0, 1}), 1);
  EXPECT("one 1,0", one_iteration({1, 0}), 2);
  EXPECT("one 0,1 again", one_iteration({0, 1}), 3);

  EXPECT("two 0,10", two_iterations({0, 10}), 11);
  EXPECT("two 10,0", two_iterations({10, 0}), 12);
  EXPECT("two 0,20", two_iterations({0, 20}), 21);
  EXPECT("two 20,0", two_iterations({20, 0}), 22);
  EXPECT("two 0,10 again", two_iterations({0, 10}), 13);

  EXPECT("lambda 0,1", lambda_of_iteration({0, 1}), 2);
  EXPECT("lambda 1,0", lambda_of_iteration({1, 0}), 4);
  EXPECT("lambda 0,1 again", lambda_of_iteration({0, 1}), 6);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
