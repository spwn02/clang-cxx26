// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A lambda in the handler of an expanded case condition (or in what follows
// the condition) that is an argument of a call of a function template is made
// again for each candidate, with a closure type of its own, and the call that
// the copy makes is a call of the specialization for that type: the callee was
// a specialization for the closure type of the lambda that was parsed, and
// kept being it ("no viable conversion from '(lambda)' to '(lambda)'"). The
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

template <class F> int byval(F f) { return f(); }
template <class F> int byref(F &f) { return f(); }
template <class F> int byfwd(F &&f) { return static_cast<F &&>(f)(); }
template <class F> int twice(F f) { return f() + f(); }

struct Runner {
  int base;
  template <class F> int run(F f) { return base + f(); }
};

// A sort that takes the comparison as a template argument, as the algorithms of
// the library do.
template <class Compare> void sort3(int (&a)[3], Compare less) {
  for (int i = 0; i < 3; ++i)
    for (int j = i + 1; j < 3; ++j)
      if (less(a[j], a[i])) {
        int t = a[i];
        a[i] = a[j];
        a[j] = t;
      }
}

__attribute__((noinline)) int by_value(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return byval([&] { return v + 1; });
  return -1;
}

__attribute__((noinline)) int by_name(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return v + 2; };
    return byval(l);
  }
  return -1;
}

__attribute__((noinline)) int by_reference(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { return v + 3; };
    return byref(l);
  }
  return -1;
}

__attribute__((noinline)) int forwarded(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return byfwd([&] { return v + 4; });
  return -1;
}

__attribute__((noinline)) int more_than_once(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return twice([=] { return v; });
  return -1;
}

// A member function template.
__attribute__((noinline)) int member(P p) {
  Runner r{100};
  if (case [0, int v] or [int v, 0] = p)
    return r.run([&] { return v; });
  return -1;
}

// The comparison of a sort.
__attribute__((noinline)) int sorted(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int a[3] = {v, 7, 1};
    sort3(a, [](int x, int y) { return x < y; });
    return a[0] * 100 + a[1] * 10 + a[2];
  }
  return -1;
}

// The body of a loop.
__attribute__((noinline)) int in_while(P p) {
  while (case [0, int v] or [int v, 0] = p)
    return byval([&] { return v * 3; });
  return -1;
}

// What follows the condition.
__attribute__((noinline)) int continuation(P p) {
  if (case [0, int v] or [int v, 0] = p and byval([&] { return v > 4; }))
    return v;
  return -1;
}

// An arm of a match.
__attribute__((noinline)) int arm(P p) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => byval([&] { return v + 50; });
    case _ => -1;
  };
}

int main() {
  EXPECT("by_value 0,5", by_value({0, 5}), 6);
  EXPECT("by_value 5,0", by_value({5, 0}), 6);
  EXPECT("by_value none", by_value({1, 1}), -1);
  EXPECT("by_name 0,5", by_name({0, 5}), 7);
  EXPECT("by_name 5,0", by_name({5, 0}), 7);
  EXPECT("by_reference 0,5", by_reference({0, 5}), 8);
  EXPECT("by_reference 5,0", by_reference({5, 0}), 8);
  EXPECT("forwarded 0,5", forwarded({0, 5}), 9);
  EXPECT("forwarded 5,0", forwarded({5, 0}), 9);
  EXPECT("more_than_once 0,5", more_than_once({0, 5}), 10);
  EXPECT("more_than_once 5,0", more_than_once({5, 0}), 10);
  EXPECT("member 0,5", member({0, 5}), 105);
  EXPECT("member 5,0", member({5, 0}), 105);
  // {0, 9}: v is 9, the array is {9, 7, 1}, sorted 1 7 9.
  EXPECT("sorted 0,9", sorted({0, 9}), 179);
  EXPECT("sorted 9,0", sorted({9, 0}), 179);
  EXPECT("in_while 0,5", in_while({0, 5}), 15);
  EXPECT("in_while 5,0", in_while({5, 0}), 15);
  EXPECT("continuation 0,5", continuation({0, 5}), 5);
  EXPECT("continuation 5,0", continuation({5, 0}), 5);
  EXPECT("continuation 0,3", continuation({0, 3}), -1);
  EXPECT("arm 0,5", arm({0, 5}), 55);
  EXPECT("arm 5,0", arm({5, 0}), 55);
  EXPECT("arm none", arm({1, 1}), -1);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
