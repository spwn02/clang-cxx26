// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A variable that the body of an expansion statement uses is captured by the
// lambda that holds the statement, and the expressions of the lambda that
// follow the statement have no capture left to make: the full expression at
// the end of the body of the statement did not finish the potential captures
// of the lambda (the declaration of the expansion statement is not the context
// of the lambda), and the next one (`return s;`) asserted on them, in the
// lambda and in the generic lambda. The values are computed by hand, each shape
// runs at -O0 and -O2.

#include <stdio.h>

static volatile int v1 = 1, v2 = 2, v3 = 3, v5 = 5, v10 = 10;
static int bad = 0;
#define CHECK(EXPR, EXPECTED)                                                  \
  do {                                                                         \
    int got = (EXPR);                                                          \
    if (got != (EXPECTED)) {                                                   \
      printf(#EXPR " = %d, expected %d\n", got, (EXPECTED));                   \
      ++bad;                                                                   \
    }                                                                          \
  } while (0)

int by_reference(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) { s += a + v; }
    return s;
  };
  return l();
}

int by_copy(int a) {
  auto l = [=] {
    int s = 0;
    template for (auto v : {1, 2}) { s += a * v; }
    return s + a;
  };
  return l();
}

int more_statements_after(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) { s += v + a; }
    s += 1;
    return s * 2;
  };
  return l();
}

int nested(int a) {
  auto l = [&] {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {10, 20}) { s += a * w + v; }
    }
    return s;
  };
  return l();
}

int generic(int a, int b) {
  auto l = [&](auto x) {
    int s = 0;
    template for (auto v : {a, b}) { s += v; }
    return s + x;
  };
  return l(100);
}

int generic_captured_in_body(int a) {
  auto l = [&](auto x) {
    int s = 0;
    template for (auto v : {1, 2}) { s += a; }
    return s + x;
  };
  return l(100);
}

int generic_nested(int a, int b) {
  auto l = [&](auto x) {
    int s = 0;
    template for (auto v : {a, b}) {
      template for (auto w : {a, b}) { s += v * w; }
    }
    return s + x;
  };
  return l(1);
}

template <class T> int in_template(T a) {
  auto l = [&](auto x) {
    int s = 0;
    template for (auto v : {1, 2}) {
      template for (auto w : {a, a}) { s += v * w; }
    }
    return s + x;
  };
  return l(7);
}

int main() {
  CHECK(by_reference(v10), 23);              // (10 + 1) + (10 + 2)
  CHECK(by_copy(v3), 12);                    // 3 * 1 + 3 * 2 + 3
  CHECK(more_statements_after(v5), 28);     // ((1 + 5) + (2 + 5) + 1) * 2
  CHECK(nested(v2), 126);                    // v = 1: 21 + 41, v = 2: 22 + 42
  CHECK(generic(v2, v3), 105);               // 2 + 3 + 100
  CHECK(generic_captured_in_body(v5), 110);  // 5 + 5 + 100
  CHECK(generic_nested(v2, v3), 26);         // 4 + 6 + 6 + 9 + 1
  CHECK(in_template(v3), 25);                // (1 * 3 + 1 * 3) + (2 * 3 + 2 * 3) + 7
  return bad;
}
