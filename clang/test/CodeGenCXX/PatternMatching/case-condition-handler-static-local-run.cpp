// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A variable with static storage duration that the handler of an expanded case
// condition declares is one variable, whichever of the candidates the handler
// runs for: the handler is one statement, and the copies that the expansion
// makes of it are not. Each copy declared a variable of its own, and the
// counters below went 1 1 2 2 (one for each of the two alternatives) where they
// go 1 2 3 4. The values are computed by hand.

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

// The alternatives are tried in turn, so {0, 5} runs the handler for the first
// and {5, 0} for the second.
__attribute__((noinline)) int counter(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = 0;
    return ++n;
  }
  return -1;
}

__attribute__((noinline)) int three(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    static int n = 10;
    return ++n;
  }
  return -1;
}

__attribute__((noinline)) int thread_counter(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static thread_local int n = 0;
    return ++n;
  }
  return -1;
}

// A static variable whose initialization is dynamic is initialized once.
int init_count = 0;
__attribute__((noinline)) int make() { return ++init_count * 100; }
__attribute__((noinline)) int dynamic(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int base = make();
    return base + 1;
  }
  return -1;
}

__attribute__((noinline)) int in_while(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    static int n = 0;
    return ++n;
  }
  return -1;
}

// A static variable of a lambda in the handler.
__attribute__((noinline)) int in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [&] {
      static int n = 0;
      return ++n;
    }();
  return -1;
}

// An arm of a match.
__attribute__((noinline)) int arm(P p) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      static int n = 0;
      do_return ++n;
    };
    case _ => -1;
  };
}

// Two functions do not share one.
__attribute__((noinline)) int other(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = 1000;
    return ++n;
  }
  return -1;
}

int main() {
  EXPECT("counter 0,5", counter({0, 5}), 1);
  EXPECT("counter 5,0", counter({5, 0}), 2);
  EXPECT("counter 0,6", counter({0, 6}), 3);
  EXPECT("counter 7,0", counter({7, 0}), 4);
  EXPECT("counter none", counter({1, 1}), -1);
  EXPECT("three first", three({0, 5}), 11);
  EXPECT("three second", three({5, 0}), 12);
  EXPECT("three third", three({3, 9}), 13);
  EXPECT("three again", three({0, 1}), 14);
  EXPECT("thread 0,5", thread_counter({0, 5}), 1);
  EXPECT("thread 5,0", thread_counter({5, 0}), 2);
  EXPECT("thread 0,6", thread_counter({0, 6}), 3);
  EXPECT("dynamic 0,5", dynamic({0, 5}), 101);
  EXPECT("dynamic 5,0", dynamic({5, 0}), 101);
  EXPECT("dynamic initialized once", init_count, 1);
  EXPECT("while 0,5", in_while({0, 5}), 1);
  EXPECT("while 5,0", in_while({5, 0}), 2);
  EXPECT("lambda 0,5", in_lambda({0, 5}), 1);
  EXPECT("lambda 5,0", in_lambda({5, 0}), 2);
  EXPECT("arm 0,5", arm({0, 5}), 1);
  EXPECT("arm 5,0", arm({5, 0}), 2);
  EXPECT("other 0,5", other({0, 5}), 1001);
  EXPECT("other 5,0", other({5, 0}), 1002);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
