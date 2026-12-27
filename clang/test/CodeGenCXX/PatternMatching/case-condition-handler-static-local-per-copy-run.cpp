// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// What the copies of the handler of an expanded case condition do not share:
// a variable with static storage duration whose initializer is not the same
// code in each copy (it names a variable of the pattern, or has a lambda
// expression, whose closure type each copy has of its own), and the variable
// with static storage duration of a lambda that the handler names. Each
// alternative has a variable of its own. The standard has one for the
// handler, initialized by the first copy that is reached; making that so
// needs the initializer to be evaluated by the copy that is reached first,
// from the variables of that copy, and the variables of the others are not
// there. This test pins what the compiler does, to be changed with it.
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

// A lambda that is named has a closure type for each copy, and so a variable
// for each: the calls count 1 1 2.
__attribute__((noinline)) int named_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [] {
      static int n = 0;
      return ++n;
    };
    return l();
  }
  return -1;
}

// The first copy that is reached initializes the variable of its alternative,
// from its v: {0, 5} and {5, 0} start from 5 each.
__attribute__((noinline)) int from_pattern(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = v;
    return ++n;
  }
  return -1;
}

struct Obj {
  int x;
  Obj(int X) : x(X) {}
  int bump() { return ++x; }
};

__attribute__((noinline)) int object_from_pattern(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static Obj o(v);
    return o.bump();
  }
  return -1;
}

__attribute__((noinline)) int lambda_initializer(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = [] { return 10; }();
    return ++n;
  }
  return -1;
}

// An initializer without such a name is one variable: 11 12 13.
__attribute__((noinline)) int do_initializer(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = do { do_return 10; };
    return ++n;
  }
  return -1;
}

int main() {
  EXPECT("named 0,1", named_lambda({0, 1}), 1);
  EXPECT("named 1,0", named_lambda({1, 0}), 1);
  EXPECT("named 0,1 again", named_lambda({0, 1}), 2);

  EXPECT("pattern 0,5", from_pattern({0, 5}), 6);
  EXPECT("pattern 5,0", from_pattern({5, 0}), 6);
  EXPECT("pattern 0,9", from_pattern({0, 9}), 7);

  EXPECT("object 0,5", object_from_pattern({0, 5}), 6);
  EXPECT("object 5,0", object_from_pattern({5, 0}), 6);
  EXPECT("object 0,9", object_from_pattern({0, 9}), 7);

  EXPECT("lambda 0,1", lambda_initializer({0, 1}), 11);
  EXPECT("lambda 1,0", lambda_initializer({1, 0}), 11);
  EXPECT("lambda 0,1 again", lambda_initializer({0, 1}), 12);

  EXPECT("do 0,1", do_initializer({0, 1}), 11);
  EXPECT("do 1,0", do_initializer({1, 0}), 12);
  EXPECT("do 0,1 again", do_initializer({0, 1}), 13);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
