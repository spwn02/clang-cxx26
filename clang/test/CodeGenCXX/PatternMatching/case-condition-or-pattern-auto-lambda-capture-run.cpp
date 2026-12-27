// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A lambda that copies a variable that an or-pattern declares with a
// placeholder (`auto a`) in a function that is not a template: the type of the
// variable is the one that the alternative selected deduces, which the
// expansion knows when it makes the copy of the lambda for that alternative.
// The closure type of the lambda that was parsed was not dependent but had a
// member of the type that is not known yet, and was laid out ("Unknown builtin
// type!"). The values are computed by hand.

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

__attribute__((noinline)) int copy_default(P s) {
  return match (s) {
    case [auto a, 2] or [3, auto a] => [=] { return a; }();
    case _ => -1;
  };
}

__attribute__((noinline)) int copy_named(P s) {
  return match (s) {
    case [auto a, 2] or [3, auto a] => [a] { return a; }();
    case _ => -1;
  };
}

__attribute__((noinline)) int init_capture(P s) {
  return match (s) {
    case [auto a, 2] or [3, auto a] => [a = a] { return a + 1; }();
    case _ => -1;
  };
}

__attribute__((noinline)) int const_binding(P s) {
  return match (s) {
    case [const auto a, 2] or [3, const auto a] => [=] { return a; }();
    case _ => -1;
  };
}

__attribute__((noinline)) int by_reference(P s) {
  return match (s) {
    case [auto a, 2] or [3, auto a] => [&] { return a; }();
    case _ => -1;
  };
}

__attribute__((noinline)) int mutable_copy(P s) {
  return match (s) {
    case [auto a, 2] or [3, auto a] => [=]() mutable { a += 10; return a; }();
    case _ => -1;
  };
}

__attribute__((noinline)) int in_if(P s) {
  if (case [auto a, 2] or [3, auto a] = s)
    return [=] { return a * 2; }();
  return -1;
}

__attribute__((noinline)) int in_while(P s) {
  while (case [auto a, 2] or [3, auto a] = s)
    return [a] { return a * 3; }();
  return -1;
}

__attribute__((noinline)) int in_for(P s) {
  int sum = 0;
  for (int i = 0; case [auto a, 2] or [3, auto a] = s; ++i) {
    sum += [=] { return a; }();
    if (i == 1)
      break;
  }
  return sum;
}

// A lambda that does not copy it is as it was.
__attribute__((noinline)) int size_only(P s) {
  return match (s) {
    case [auto a, 2] or [3, auto a] => [] { return (int)sizeof(a); }();
    case _ => -1;
  };
}

int main() {
  EXPECT("copy_default 7,2", copy_default({7, 2}), 7);
  EXPECT("copy_default 3,9", copy_default({3, 9}), 9);
  EXPECT("copy_default none", copy_default({1, 1}), -1);
  EXPECT("copy_named 7,2", copy_named({7, 2}), 7);
  EXPECT("copy_named 3,9", copy_named({3, 9}), 9);
  EXPECT("init_capture 7,2", init_capture({7, 2}), 8);
  EXPECT("init_capture 3,9", init_capture({3, 9}), 10);
  EXPECT("const_binding 7,2", const_binding({7, 2}), 7);
  EXPECT("const_binding 3,9", const_binding({3, 9}), 9);
  EXPECT("by_reference 7,2", by_reference({7, 2}), 7);
  EXPECT("by_reference 3,9", by_reference({3, 9}), 9);
  EXPECT("mutable_copy 7,2", mutable_copy({7, 2}), 17);
  EXPECT("mutable_copy 3,9", mutable_copy({3, 9}), 19);
  EXPECT("in_if 7,2", in_if({7, 2}), 14);
  EXPECT("in_if 3,9", in_if({3, 9}), 18);
  EXPECT("in_while 7,2", in_while({7, 2}), 21);
  EXPECT("in_while 3,9", in_while({3, 9}), 27);
  // {3, 2} matches the first alternative (a is 3), twice over the iterations.
  EXPECT("in_for 3,2", in_for({3, 2}), 6);
  EXPECT("size_only 7,2", size_only({7, 2}), 4);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
