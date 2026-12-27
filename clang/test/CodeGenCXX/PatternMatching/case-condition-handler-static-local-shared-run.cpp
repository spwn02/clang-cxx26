// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The copies of the handler of an expanded case condition share the variable
// with static storage duration that the handler declares (see
// case-condition-handler-static-local-per-copy-run.cpp): one object, one guard,
// one destruction, and a thread_local one is one for each thread. A copy that
// has another type for the variable has another variable. The values are
// computed by hand.

#include <stdio.h>
#include <stdlib.h>

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    long Got = (CALL);                                                        \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %ld, expected %ld\n", NAME, Got, (long)(VALUE));        \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

struct P { int a, b; };
struct Q { int x; long y; };

static int ctors = 0, dtors = 0;
struct Obj {
  int x;
  Obj(int X) : x(X) { ++ctors; }
  ~Obj() { ++dtors; }
  int bump() { return ++x; }
};

// One object, constructed once from the v of the copy that is reached first,
// and destroyed once.
__attribute__((noinline)) int object(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static Obj o(v);
    return o.bump();
  }
  return -1;
}

__attribute__((noinline)) int thread_local_variable(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static thread_local int n = v;
    return ++n;
  }
  return -1;
}

template <class T> __attribute__((noinline)) int in_template(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static T n = v;
    return ++n;
  }
  return -1;
}

// What each alternative binds is of another type: the variable is of that type,
// and the alternatives are not one variable.
__attribute__((noinline)) long other_types(Q q) {
  if (case [auto a, 0] or [0, auto a] = q) {
    static decltype(a) n = 0;
    return ++n;
  }
  return -1;
}

// A case condition in the handler of another has copies of the copies.
__attribute__((noinline)) int nested(P p, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [0, int w] or [int w, 0] = r) {
      static int n = v + w;
      return ++n;
    }
  }
  return -1;
}

// The handler is the body of a loop: one variable for the iterations too.
__attribute__((noinline)) int loop(P p) {
  int sum = 0;
  for (int i = 0; i < 3; ++i)
    if (case [0, int v] or [int v, 0] = p) {
      static int n = v;
      sum += ++n;
    }
  return sum;
}

__attribute__((noinline)) int match_arm(P p) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do { static int n = v; do_return ++n; };
    case _ => -1;
  };
}

extern "C" void check_destructions() {
  if (ctors != 1 || dtors != 1) {
    printf("constructed %d times, destroyed %d times\n", ctors, dtors);
    _Exit(1);
  }
}

int main() {
  // Registered first, so that it runs after the destruction of the statics.
  atexit(check_destructions);

  EXPECT("object 0,5", object({0, 5}), 6);
  EXPECT("object 5,0", object({5, 0}), 7);
  EXPECT("object 0,9", object({0, 9}), 8);

  EXPECT("thread_local 0,5", thread_local_variable({0, 5}), 6);
  EXPECT("thread_local 5,0", thread_local_variable({5, 0}), 7);
  EXPECT("thread_local 0,9", thread_local_variable({0, 9}), 8);

  EXPECT("int 0,5", in_template<int>({0, 5}), 6);
  EXPECT("int 5,0", in_template<int>({5, 0}), 7);
  EXPECT("char 0,1", in_template<char>({0, 1}), 2);
  EXPECT("int 0,9", in_template<int>({0, 9}), 8);

  EXPECT("types int", other_types({3, 0}), 1);
  EXPECT("types long", other_types({0, 7}), 1);
  EXPECT("types int again", other_types({4, 0}), 2);
  EXPECT("types long again", other_types({0, 8}), 2);

  EXPECT("nested 0,1 0,2", nested({0, 1}, {0, 2}), 4);
  EXPECT("nested 1,0 2,0", nested({1, 0}, {2, 0}), 5);
  EXPECT("nested 0,9 0,9", nested({0, 9}, {0, 9}), 6);

  // v is 10: the three iterations count 11, 12, 13.
  EXPECT("loop", loop({0, 10}), 36);

  EXPECT("match 0,5", match_arm({0, 5}), 6);
  EXPECT("match 5,0", match_arm({5, 0}), 7);
  EXPECT("match 0,9", match_arm({0, 9}), 8);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
