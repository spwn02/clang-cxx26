// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A match that is the operand of a fold expansion, whatever of it names the
// pack: an expression pattern (`case Ns`), the binding of a test, a subject
// that is one of several. The subjects are read at run time (a volatile
// object), the values are computed by hand, each shape runs at -O0 and -O2.

#include <stdio.h>

static volatile int v0 = 0, v1 = 1, v2 = 2, v3 = 3, v5 = 5, v9 = 9;
static int bad = 0;
#define CHECK(EXPR, EXPECTED)                                                  \
  do {                                                                         \
    int got = (EXPR);                                                          \
    if (got != (EXPECTED)) {                                                   \
      printf(#EXPR " = %d, expected %d\n", got, (EXPECTED));                   \
      ++bad;                                                                   \
    }                                                                          \
  } while (0)

// The number of the elements of the pack that the subject is.
template <int... Ns> int count_of_arms(int v) {
  return ((match (v) -> int { case Ns => 1; case _ => 0; }) + ...);
}

// The subject of a constexpr match is a constant: 2.
template <int... Ns> int count_of_constexpr_arms() {
  return ((match constexpr (2) -> int { case Ns => 1; case _ => 0; }) + ...);
}

template <int... Ns> bool any_is(int v) {
  return (... || (match (v, case Ns)));
}

// A binding in the test of each element, with a guard.
template <class... Ts> int count_above_one(Ts... ts) {
  return (0 + ... + (match (ts, case int q if (q > 1)) ? 1 : 0));
}

// The pack is one of two subjects.
template <int... Ns> int sum_of_products(int v) {
  return ((match (v, Ns) -> int {
            case [1, 5] => 10;
            case [int x, int y] => x * 100 + y;
          }) + ...);
}

template <class... Ts> int sum_of_argument_products(Ts... ts) {
  return ((match (ts, 5) -> int {
            case [1, 5] => 10;
            case [int x, int y] => x + y;
          }) + ...);
}

template <int... Ns> int count_of_product_tests(int v) {
  return (0 + ... + (match (v, Ns, case [2, 5]) ? 1 : 0));
}

int main() {
  // Elements equal to the subject: {1, 2, 2, 5} has two 2s, one 5.
  CHECK((count_of_arms<1, 2, 2, 5>(v2)), 2);
  CHECK((count_of_arms<1, 2, 2, 5>(v5)), 1);
  CHECK((count_of_arms<1, 2, 2, 5>(v9)), 0);
  CHECK((count_of_constexpr_arms<1, 2, 2, 5>()), 2);
  CHECK((count_of_constexpr_arms<1, 3>()), 0);
  CHECK((any_is<1, 2>(v2)), 1);
  CHECK((any_is<1, 2>(v3)), 0);
  CHECK(any_is<>(v3), 0);

  // The elements above one: 2 and 3 of (1, 2, 3).
  CHECK(count_above_one(v1, v2, v3), 2);
  CHECK(count_above_one(v1), 0);
  CHECK(count_above_one(v3), 1);

  // (1, 5) is the first arm: 10; (1, 7) is the second: 107. With 2: 205 + 207.
  CHECK((sum_of_products<5, 7>(v1)), 10 + 107);
  CHECK((sum_of_products<5, 7>(v2)), 205 + 207);
  CHECK((sum_of_products<5>(v1)), 10);

  // (1, 5) is 10; (2, 5) is 7; (3, 5) is 8.
  CHECK(sum_of_argument_products(v1, v2), 10 + 7);
  CHECK(sum_of_argument_products(v3), 8);
  CHECK(sum_of_argument_products(v1, v2, v3), 10 + 7 + 8);

  // (v, N, case [2, 5]) is true for v = 2 and N = 5.
  CHECK((count_of_product_tests<5, 1, 5>(v2)), 2);
  CHECK((count_of_product_tests<5, 1, 5>(v1)), 0);
  return bad;
}
