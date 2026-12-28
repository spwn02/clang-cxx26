// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O1 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O3 %s -o %t
// RUN: %t

// A jump out of the handler of a match expression, to a label that the
// function has after the match, goes through the cleanups of the match before
// the label is emitted: the value of the match, which the path that does not
// jump carries out, was computed before the cleanups, and the jump was not seen
// as a branch that leaves the scope, so it was not reloaded after them (the
// module did not verify: "Instruction does not dominate all uses!", with an
// optimized build; even with one path). The destructors of what the handler and
// the match have run when the jump leaves them. The values are computed by
// hand. (The variable is declared before the match: a jump out of its initializer
// to a label in its scope is an error.)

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
struct Pair { int a; int b; };
__attribute__((noinline)) Pair mk(int A, int B) { return {A, B}; }

// A destructor that is seen: it adds ten to what the object was made with.
struct Seen {
  int *P;
  explicit Seen(int *P) : P(P) { ++*P; }
  ~Seen() { *P += 10; }
};

// ---- a jump out of a handler of several paths -------------------------------------

int jump_out(int K) {
  int R;
  R = match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] => do { if (v > 1) goto done; do_return v * 10; };
    case _ => -1;
  };
  return R;
done:
  return 1;
}
int jump_out_single(int K) {
  int R;
  R = match (rt(K)) -> int {
    case int v => do { if (v > 1) goto done; do_return v * 10; };
  };
  return R;
done:
  return 1;
}
int jump_out_two_cases(int K) {
  int R;
  R = match (rt(K)) -> int {
    case 0 => 5;
    case int v => do { if (v > 1) goto done; do_return v * 10; };
  };
  return R;
done:
  return 1;
}
// The destructors of the handler and of the match run when it is left by a jump.
int jump_out_with_cleanups(int *C, int K) {
  int R;
  R = match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] => do {
      Seen S(C);
      if (v > 1) goto done;
      do_return v * 10 + *C;
    };
    case _ => -1;
  };
  return R;
done:
  return 1000 + *C;
}
// The jump leaves the match from a statement.
int jump_out_of_a_statement(int *C, int K) {
  match (mk(K, K + 1)) {
    case [0, int v] or [int v, 5] => {
      Seen S(C);
      if (v > 1) goto done;
      *C += 100;
    }
    case _ => {}
  }
  return 7;
done:
  return 8;
}
// A match in an expression with a temporary, and a jump from its guard.
int jump_out_of_a_guard(int K) {
  int R;
  R = match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] if (({ if (v > 1) goto done; true; })) => v + 20;
    case _ => -1;
  };
  return R;
done:
  return 2;
}

int main() {
  // K = 0: v = 1, no jump: 10. K = 4: v = 4 > 1, the jump: 1. K = 9: -1.
  EXPECT("jump_out(0)", jump_out(0), 10);
  EXPECT("jump_out(4)", jump_out(4), 1);
  EXPECT("jump_out(9)", jump_out(9), -1);
  EXPECT("jump_out_single(1)", jump_out_single(1), 10);
  EXPECT("jump_out_single(5)", jump_out_single(5), 1);
  EXPECT("jump_out_two_cases(0)", jump_out_two_cases(0), 5);
  EXPECT("jump_out_two_cases(1)", jump_out_two_cases(1), 10);
  EXPECT("jump_out_two_cases(5)", jump_out_two_cases(5), 1);
  {
    // Seen: 1, then 11 when it is destroyed. The value is read before that
    // (10 * 1 + 1), and after the jump the destructor has run (1001 + 10).
    int C = 0;
    EXPECT("jump_out_with_cleanups(0)", jump_out_with_cleanups(&C, 0), 10 * 1 + 1);
    EXPECT("jump_out_with_cleanups(0) C", C, 11);
    C = 0;
    EXPECT("jump_out_with_cleanups(4)", jump_out_with_cleanups(&C, 4), 1000 + 11);
    EXPECT("jump_out_with_cleanups(4) C", C, 11);
    C = 0;
    EXPECT("jump_out_with_cleanups(9)", jump_out_with_cleanups(&C, 9), -1);
    EXPECT("jump_out_with_cleanups(9) C", C, 0);
    C = 0;
    EXPECT("jump_out_of_a_statement(0)", jump_out_of_a_statement(&C, 0), 7);
    EXPECT("jump_out_of_a_statement(0) C", C, 111);
    C = 0;
    EXPECT("jump_out_of_a_statement(4)", jump_out_of_a_statement(&C, 4), 8);
    EXPECT("jump_out_of_a_statement(4) C", C, 11);
    C = 0;
    EXPECT("jump_out_of_a_statement(9)", jump_out_of_a_statement(&C, 9), 7);
    EXPECT("jump_out_of_a_statement(9) C", C, 0);
  }
  // v = 1: the guard holds: 21. v = 4: the jump. 9: the second case.
  EXPECT("jump_out_of_a_guard(0)", jump_out_of_a_guard(0), 21);
  EXPECT("jump_out_of_a_guard(4)", jump_out_of_a_guard(4), 2);
  EXPECT("jump_out_of_a_guard(9)", jump_out_of_a_guard(9), -1);

  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
