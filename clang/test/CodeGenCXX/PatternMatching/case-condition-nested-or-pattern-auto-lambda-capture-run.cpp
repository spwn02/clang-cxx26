// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A lambda in the handler of an expanded case condition that copies a variable
// that the or-pattern of an enclosing one declares with a placeholder
// (`auto a`), in a function that is not a template: the inner condition is
// expanded when it is parsed, before the outer one is, and the type of the
// variable is not known then. The closure type that the expansion made for the
// copy was not dependent, but had a member of that type, and was laid out
// ("Unknown builtin type!"). The values are computed by hand.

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

__attribute__((noinline)) int by_copy(P z, P z2) {
  if (case [auto a, 0] or [0, auto a] = z)
    if (case [int b, 0] or [0, int b] = z2)
      return [=] { return a + b; }();
  return -1;
}

__attribute__((noinline)) int named_captures(P z, P z2) {
  if (case [auto a, 0] or [0, auto a] = z)
    if (case [int b, 0] or [0, int b] = z2)
      return [a, b] { return a * 10 + b; }();
  return -1;
}

__attribute__((noinline)) int in_while(P z, P z2) {
  while (case [auto a, 0] or [0, auto a] = z)
    while (case [int b, 0] or [0, int b] = z2)
      return [=] { return a + b; }();
  return -1;
}

// The inner one is a match in an arm, and the outer one too.
__attribute__((noinline)) int in_match(P z, P z2) {
  return match (z) {
    case [auto a, 0] or [0, auto a] => match (z2) {
      case [int b, 0] or [0, int b] => [=] { return a + b; }();
      case _ => -2;
    };
    case _ => -1;
  };
}

__attribute__((noinline)) int three_levels(P z, P z2, P z3) {
  if (case [auto a, 0] or [0, auto a] = z)
    if (case [int b, 0] or [0, int b] = z2)
      if (case [int c, 0] or [0, int c] = z3)
        return [=] { return a + b + c; }();
  return -1;
}

__attribute__((noinline)) int in_handler(P z, P z2) {
  if (case [auto a, 0] or [0, auto a] = z) {
    if (case [int b, 0] or [0, int b] = z2)
      return [=] { return a + b; }();
  }
  return -1;
}

int main() {
  // {1, 0} binds a to the first member and {0, 3} to the second.
  EXPECT("copy 1,0 2,0", by_copy({1, 0}, {2, 0}), 3);
  EXPECT("copy 0,3 0,4", by_copy({0, 3}, {0, 4}), 7);
  EXPECT("copy 1,0 0,4", by_copy({1, 0}, {0, 4}), 5);
  EXPECT("copy none outer", by_copy({1, 1}, {2, 0}), -1);
  EXPECT("copy none inner", by_copy({1, 0}, {5, 5}), -1);
  EXPECT("named 1,0 2,0", named_captures({1, 0}, {2, 0}), 12);
  EXPECT("named 0,3 0,4", named_captures({0, 3}, {0, 4}), 34);
  EXPECT("while 1,0 2,0", in_while({1, 0}, {2, 0}), 3);
  EXPECT("while 0,3 0,4", in_while({0, 3}, {0, 4}), 7);
  EXPECT("match 1,0 2,0", in_match({1, 0}, {2, 0}), 3);
  EXPECT("match 0,3 0,4", in_match({0, 3}, {0, 4}), 7);
  EXPECT("match none outer", in_match({1, 1}, {2, 0}), -1);
  EXPECT("match none inner", in_match({1, 0}, {5, 5}), -2);
  EXPECT("three 1,0 2,0 4,0", three_levels({1, 0}, {2, 0}, {4, 0}), 7);
  EXPECT("three 0,3 0,4 0,6", three_levels({0, 3}, {0, 4}, {0, 6}), 13);
  EXPECT("handler 1,0 2,0", in_handler({1, 0}, {2, 0}), 3);
  EXPECT("handler 0,3 0,4", in_handler({0, 3}, {0, 4}), 7);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
