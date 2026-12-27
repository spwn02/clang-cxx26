// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A variable with static storage duration of the handler of an expanded case
// condition is one variable, whatever the number of the alternatives that have
// a copy of the handler ([stmt.dcl]: there is one for the declaration): the
// first copy that is reached initializes it, with the variables of that copy,
// and the others use it. The copies of the declaration that have one type are
// one variable (the copies that have another type are another, one for each).
// The values are computed by hand.
//
// KNOWN DEVIATION: the static variable of a lambda that the handler names
// (`auto l = [] { static int n; ... }`) is one for each copy of the handler,
// not one for the handler: the closure type of the lambda-expression is a type
// of each copy, and so is its call operator, and the variable is a member of
// it. The standard has one closure type for the lambda-expression, and the
// calls would count 1 2 3. The test pins the 1 1 2 of the compiler for that
// case until the copies share the closure type.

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

// KNOWN DEVIATION (see above): a lambda that is named has a closure type for
// each copy, and so a variable for each: the calls count 1 1 2; the standard
// has 1 2 3.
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

// The first copy that is reached initializes the variable, from its v: {0, 5}
// starts from 5, and {5, 0} and {0, 9} use it, they do not start from their v.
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

// An initializer that has a lambda-expression is one variable too (the first
// copy that is reached has its closure type): 11 12 13. The same is true of an
// initializer that has none: 11 12 13.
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
  EXPECT("pattern 5,0", from_pattern({5, 0}), 7);
  EXPECT("pattern 0,9", from_pattern({0, 9}), 8);

  EXPECT("object 0,5", object_from_pattern({0, 5}), 6);
  EXPECT("object 5,0", object_from_pattern({5, 0}), 7);
  EXPECT("object 0,9", object_from_pattern({0, 9}), 8);

  EXPECT("lambda 0,1", lambda_initializer({0, 1}), 11);
  EXPECT("lambda 1,0", lambda_initializer({1, 0}), 12);
  EXPECT("lambda 0,1 again", lambda_initializer({0, 1}), 13);

  EXPECT("do 0,1", do_initializer({0, 1}), 11);
  EXPECT("do 1,0", do_initializer({1, 0}), 12);
  EXPECT("do 0,1 again", do_initializer({0, 1}), 13);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
