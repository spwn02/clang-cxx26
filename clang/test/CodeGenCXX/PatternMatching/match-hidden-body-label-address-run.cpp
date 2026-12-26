// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O1 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O3 %s -o %t
// RUN: %t

// The address of a label in a body that is emitted once in a function (the
// body of a default argument that each function uses once, a handler that one
// path of the decision tree reaches) is what the indirect branch of the
// function jumps to. The values are computed by hand.
// (match-hidden-body-label-address-emitted-twice.cpp has the bodies that are
// emitted twice in one function, which are an error.)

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

__attribute__((noinline)) int rt(int X) { return X; }

// The table has the two labels: goto *t[1] is B, where r is 1 + 5 less 1
// (r += 5 only): rt(1) = 1: B: r = 0 + 5.
int dflt(int x = do {
  void *t[] = { &&A, &&B };
  int r = 0;
  goto *t[rt(1)];
A:
  r = 1;
B:
  r += 5;
  do_return r;
}) {
  return x;
}
int use_a() { return dflt(); }
int use_b() { return dflt() + 100; }
int use_given() { return dflt(7) + dflt(); }

// A handler of one path.
int handler(int k) {
  return match (k) -> int {
    case 0 => do {
      void *t[] = { &&A, &&B };
      int r = 10;
      goto *t[rt(0)];
    A:
      r += 1;
    B:
      r += 2;
      do_return r;
    };
    case _ => 4;
  };
}

int main() {
  // B: r = 0 + 5.
  EXPECT("use_a", use_a(), 5);
  EXPECT("use_b", use_b(), 105);
  // The first is given: 7, the second is the default: 5.
  EXPECT("use_given", use_given(), 12);
  // t[0] is A: r = 10 + 1 + 2 = 13.
  EXPECT("handler(0)", handler(0), 13);
  EXPECT("handler(1)", handler(1), 4);
  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
