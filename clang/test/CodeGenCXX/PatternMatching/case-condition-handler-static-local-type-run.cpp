// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The copies of the handler of an expanded case condition share the variable
// with static storage duration that the handler declares, when the copies give
// it one type. A variable whose type depends on the alternative (the type of a
// binding that `auto` declares) is one variable for each type: the copies that
// were made for another type shared the first one, whose type is not theirs.
// The values are computed by hand.

#include <stdio.h>

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    long Got = (CALL);                                                        \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %ld, expected %ld\n", NAME, Got, (long)(VALUE));        \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

struct Q { int x; long y; };
struct R { int x; int y; };

// {5, 0} binds the int and {0, 5} the long.
__attribute__((noinline)) long size_of_static(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    static decltype(a) n = 0;
    return (long)sizeof(n);
  }
  return -1;
}

__attribute__((noinline)) long size_of_array(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    static char buf[sizeof(a)];
    return (long)sizeof(buf);
  }
  return -1;
}

template <class T> struct Counter {
  int n = 0;
  long bump() { return ++n + (long)sizeof(T) * 100; }
};

// One counter for each of the types.
__attribute__((noinline)) long count_of_type(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    static Counter<decltype(a)> c;
    return c.bump();
  }
  return -1;
}

// The alternatives give the variable the same type: it is one variable.
__attribute__((noinline)) long same_type(R r) {
  if (case [auto a, 0] or [0, auto a] = r) {
    static decltype(a) n = 0;
    return ++n;
  }
  return -1;
}

// The first and the third alternatives bind the same type.
__attribute__((noinline)) long three(Q q) {
  if (case [auto a, 1] or [1, auto a] or [auto a, 2] = q) {
    static Counter<decltype(a)> c;
    return c.bump();
  }
  return -1;
}

int main() {
  EXPECT("static int", size_of_static({5, 0}), 4);
  EXPECT("static long", size_of_static({0, 5}), 8);
  EXPECT("static int again", size_of_static({6, 0}), 4);
  EXPECT("static none", size_of_static({1, 1}), -1);
  EXPECT("array int", size_of_array({5, 0}), 4);
  EXPECT("array long", size_of_array({0, 5}), 8);
  EXPECT("counter int", count_of_type({5, 0}), 401);
  EXPECT("counter long", count_of_type({0, 5}), 801);
  EXPECT("counter long again", count_of_type({0, 6}), 802);
  EXPECT("counter int again", count_of_type({7, 0}), 402);
  EXPECT("same type 0,5", same_type({0, 5}), 1);
  EXPECT("same type 5,0", same_type({5, 0}), 2);
  EXPECT("same type 0,6", same_type({0, 6}), 3);
  // [auto a, 1] binds x (an int), [1, auto a] binds y (a long), and
  // [auto a, 2] binds x again.
  EXPECT("three first", three({5, 1}), 401);
  EXPECT("three second", three({1, 5}), 801);
  EXPECT("three third", three({6, 2}), 402);
  EXPECT("three second again", three({1, 6}), 802);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
