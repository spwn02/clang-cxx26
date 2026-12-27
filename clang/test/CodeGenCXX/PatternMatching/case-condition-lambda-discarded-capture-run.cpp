// RUN: %clangxx -std=c++29 -Wno-unused-value -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-unused-value -O2 %s -o %t
// RUN: %t

// A lambda in the handler of a case condition that is expanded for the
// candidates of an or-pattern (or in an arm of a match) is made again for each
// candidate, with a closure type and the captures of its own. A variable that
// the body names only as a discarded-value expression (`(void)q;`, `q;`) is
// captured by the capture-default of the original lambda, and its use was
// marked as not an odr-use after that: the copy reused the node, which marked
// again does nothing, and its closure type had no capture for the variable that
// the node named. Code generation asserted ("isa<BlockDecl>(CurCodeDecl)"; the
// declaration is not in the local declaration map in a release build). The same
// holds for the lambda of a plain function that a generic lambda instantiates.
// The values are computed by hand.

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

// The handler of an if statement.
__attribute__((noinline)) int ref(P p, int q) {
  if (case [0, int v] or [int v, 0] = p)
    return [&] { (void)q; return p.a + p.b; }();
  return -1;
}

__attribute__((noinline)) int copy(P p, int q) {
  if (case [0, int v] or [int v, 0] = p)
    return [=] { (void)q; return p.a + p.b; }();
  return -1;
}

// The operand of a discarded-value expression that is not a cast.
__attribute__((noinline)) int statement(P p, int q) {
  if (case [0, int v] or [int v, 0] = p)
    return [&] { q; return v + 1; }();
  return -1;
}

// What the lambda also uses as a value is captured either way.
__attribute__((noinline)) int mixed(P p, int q) {
  if (case [0, int v] or [int v, 0] = p)
    return [&] { (void)q; return v + q; }();
  return -1;
}

// A generic lambda.
__attribute__((noinline)) int generic(P p, int q) {
  if (case [0, int v] or [int v, 0] = p)
    return [&](auto x) { (void)q; return x + v; }(10);
  return -1;
}

// The handler of a while statement.
__attribute__((noinline)) int loop(P p, int q) {
  while (case [0, int v] or [int v, 0] = p)
    return [&] { (void)q; return v * 2; }();
  return -1;
}

// The handler and the increment of a for statement.
__attribute__((noinline)) int forLoop(P p, int q) {
  int sum = 0;
  for (P s = p; case [0, int v] or [int v, 0] = s;
       s = [&] { (void)q; return P{9, 9}; }())
    sum += v;
  return sum;
}

// An arm of a match.
__attribute__((noinline)) int arm(P p, int q) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => [&] { (void)q; return v + 100; }();
    case _ => -1;
  };
}

// The subject, and the rest of the condition.
__attribute__((noinline)) int subject(P p, int q) {
  if (case [0, int v] or [int v, 0] = [&] { (void)q; return p; }())
    return v;
  return -1;
}

__attribute__((noinline)) int continuation(P p, int q) {
  if (case [0, int v] or [int v, 0] = p and [&] { (void)q; return v > 0; }())
    return v;
  return -1;
}

// Not in an expansion at all: the lambda of a generic lambda's instantiation.
__attribute__((noinline)) int nested(int q) {
  auto L = [&](auto x) { return [&] { (void)q; return x; }(); };
  return L(7);
}

int main() {
  EXPECT("ref 0,5", ref({0, 5}, 9), 5);
  EXPECT("ref 5,0", ref({5, 0}, 9), 5);
  EXPECT("ref none", ref({1, 1}, 9), -1);
  EXPECT("copy 0,5", copy({0, 5}, 9), 5);
  EXPECT("copy 5,0", copy({5, 0}, 9), 5);
  EXPECT("statement 0,5", statement({0, 5}, 9), 6);
  EXPECT("statement 5,0", statement({5, 0}, 9), 6);
  EXPECT("mixed 0,5", mixed({0, 5}, 9), 14);
  EXPECT("mixed 5,0", mixed({5, 0}, 9), 14);
  EXPECT("generic 0,5", generic({0, 5}, 9), 15);
  EXPECT("generic 5,0", generic({5, 0}, 9), 15);
  EXPECT("loop 0,5", loop({0, 5}, 9), 10);
  EXPECT("loop 5,0", loop({5, 0}, 9), 10);
  EXPECT("for 0,5", forLoop({0, 5}, 9), 5);
  EXPECT("for 5,0", forLoop({5, 0}, 9), 5);
  EXPECT("for none", forLoop({1, 1}, 9), 0);
  EXPECT("arm 0,5", arm({0, 5}, 9), 105);
  EXPECT("arm 5,0", arm({5, 0}, 9), 105);
  EXPECT("arm none", arm({1, 1}, 9), -1);
  EXPECT("subject 0,5", subject({0, 5}, 9), 5);
  EXPECT("subject 5,0", subject({5, 0}, 9), 5);
  EXPECT("continuation 0,5", continuation({0, 5}, 9), 5);
  EXPECT("continuation 5,0", continuation({5, 0}, 9), 5);
  EXPECT("continuation 0,0", continuation({0, 0}, 9), -1);
  EXPECT("nested", nested(9), 7);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
