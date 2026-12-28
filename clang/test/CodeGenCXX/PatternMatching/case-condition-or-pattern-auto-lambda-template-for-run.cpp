// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A lambda in the handler of a case condition in a function that is not a
// template, with an expansion statement in its body, when the handler names a
// variable that an or-pattern declares with a placeholder (`auto v`): the
// lambda is built as the lambda of a template is (its closure type is not
// known until the handler is expanded), and the expansion statement is
// expanded where it is written. The variables of the lambda that are declared
// before the statement are the variables themselves, which the expansion does
// not substitute (it asserted that it had no instantiation for them). The
// values are computed by hand.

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

// 4 * c + 5 * c + v.
__attribute__((noinline)) int sum_in_lambda(P p, int c) {
  if (case [0, auto v] or [auto v, 0] = p) {
    auto l = [](int k) {
      int s = 0;
      template for (auto x : {4, 5}) {
        s += x * k;
      }
      return s;
    };
    return l(c) + v;
  }
  return -1;
}

// The lambda copies the variable: 100 * v + 4 + 5.
__attribute__((noinline)) int capture_and_expand(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    auto l = [v] {
      int s = v * 100;
      template for (auto x : {4, 5}) {
        s += x;
      }
      return s;
    };
    return l();
  }
  return -1;
}

// The first iteration returns.
__attribute__((noinline)) int return_in_iteration(P p, int c) {
  if (case [0, auto v] or [auto v, 0] = p) {
    auto l = [](int k) {
      template for (auto x : {4, 5}) {
        return k + x;
      }
      return 0;
    };
    return l(c) + v;
  }
  return -1;
}

__attribute__((noinline)) int in_match(P p, int c) {
  return match (p) {
    case [0, auto v] or [auto v, 0] => [](int k) {
      int s = 0;
      template for (auto x : {1, 2, 3}) {
        s += x * k;
      }
      return s;
    }(c) + v;
    case _ => -1;
  };
}

// The init-statement of the expansion statement is declared in the lambda, not
// in the function that the handler is in.
__attribute__((noinline)) int init_statement(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    auto l = [] {
      int total = 0;
      template for (int i = 10; auto x : {1, 2, 3}) {
        total += x * i;
      }
      return total;
    };
    return l() + v;
  }
  return -1;
}

int main() {
  // {0,5}: v is 5; {7,0}: v is 7. c is 2: 18 + v.
  EXPECT("sum 0,5", sum_in_lambda({0, 5}, 2), 23);
  EXPECT("sum 7,0", sum_in_lambda({7, 0}, 2), 25);
  EXPECT("capture 0,5", capture_and_expand({0, 5}), 509);
  EXPECT("capture 7,0", capture_and_expand({7, 0}), 709);
  EXPECT("return 0,5", return_in_iteration({0, 5}, 2), 11);
  EXPECT("return 7,0", return_in_iteration({7, 0}, 2), 13);
  EXPECT("init 0,5", init_statement({0, 5}), 65);
  EXPECT("init 7,0", init_statement({7, 0}), 67);
  EXPECT("match 0,5", in_match({0, 5}, 3), 23);
  EXPECT("match 7,0", in_match({7, 0}, 3), 25);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
