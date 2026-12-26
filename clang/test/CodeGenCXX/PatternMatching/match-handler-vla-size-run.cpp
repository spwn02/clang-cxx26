// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O1 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Wno-vla-cxx-extension -O3 %s -o %t
// RUN: %t

// The body of a match handler is emitted once for each path of the decision
// tree that reaches it, and the body of a default argument is emitted at each
// call: each emission is a body of its own. A variable length array in it has
// a size that is computed by the emission. The size was kept by the AST of the
// size, and the next emission found the one of the first: the value of a path
// that does not dominate the next one (the module did not verify), or, for a
// default argument that was used twice, the value that the first call computed
// ("sized_twice" was 202). The values are computed by hand.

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

// ---- the size of a variable length array, in a default argument ------------------

int Counter = 0;
__attribute__((noinline)) int next() { return ++Counter + 1; }

int sized(int N = do {
  int n = next();
  int a[n];
  a[0] = 1;
  do_return (int)(sizeof(a) / sizeof(int));
}) {
  return N;
}
int sized_in_a_match(int N = match (rt(5)) -> int {
  case int q => do { int n = q + next(); int a[n]; a[0] = 0; do_return (int)(sizeof(a) / sizeof(int)); };
}) {
  return N;
}
int sized_twice() {
  Counter = 0;
  int P = sized();
  int Q = sized();
  return P * 100 + Q;
}
int sized_in_a_loop() {
  Counter = 0;
  int S = 0;
  for (int I = 0; I < 4; ++I)
    S = S * 10 + sized();
  return S;
}
int sized_match_twice() {
  Counter = 0;
  int P = sized_in_a_match();
  int Q = sized_in_a_match();
  return P * 100 + Q;
}

// ---- the size of a variable length array, in a handler of several paths ----------

// [0, v] and [v, 5] are two alternatives: v is b when a is 0, a when b is 5.
int sized_handler(int K) {
  return match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] => do {
      int a[v + 2];
      for (int I = 0; I < v + 2; ++I)
        a[I] = I;
      do_return (int)(sizeof(a) / sizeof(int)) * 100 + a[v + 1];
    };
    case _ => -1;
  };
}
int sized_handler_statement_expression(int K) {
  return match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] => ({ int n = v + 3; int a[n]; a[n - 1] = 7; (int)(sizeof(a) / sizeof(int)) * 10 + a[n - 1]; });
    case _ => -1;
  };
}
// Three cases that all select the same handler through different paths.
int sized_handler_three_paths(int K) {
  return match (mk(K, K)) -> int {
    case [0, int v] or [int v, 0] or [1, int v] => do { int a[v + 1]; a[v] = v; do_return (int)(sizeof(a) / sizeof(int)) + a[v]; };
    case _ => -1;
  };
}

int main() {
  // The first call computes 2, the second 3: the size is the one of its emission.
  EXPECT("sized_twice", sized_twice(), 2 * 100 + 3);
  // 2, 3, 4, 5.
  EXPECT("sized_in_a_loop", sized_in_a_loop(), 2345);
  // q is 5: 5 + 2 = 7, and 5 + 3 = 8.
  EXPECT("sized_match_twice", sized_match_twice(), 7 * 100 + 8);

  // K = 0: [0, 1], v is 1: 3 elements, the last one is 2. K = 4: [4, 5], v is
  // 4: 6 elements, the last is 5. K = 9: neither.
  EXPECT("sized_handler(0)", sized_handler(0), 3 * 100 + 2);
  EXPECT("sized_handler(4)", sized_handler(4), 6 * 100 + 5);
  EXPECT("sized_handler(9)", sized_handler(9), -1);
  // v + 3 elements, the last one is 7: 4 * 10 + 7 and 7 * 10 + 7.
  EXPECT("sized_handler_statement_expression(0)", sized_handler_statement_expression(0), 4 * 10 + 7);
  EXPECT("sized_handler_statement_expression(4)", sized_handler_statement_expression(4), 7 * 10 + 7);
  EXPECT("sized_handler_statement_expression(9)", sized_handler_statement_expression(9), -1);
  // K = 0: [0, 0], v = 0: 1 element, a[0] = 0: 1. K = 1: [1, 1]: [v, 0] no,
  // [1, v], v = 1: 2 elements, a[1] = 1: 3. K = 2: no case.
  EXPECT("sized_handler_three_paths(0)", sized_handler_three_paths(0), 1);
  EXPECT("sized_handler_three_paths(1)", sized_handler_three_paths(1), 3);
  EXPECT("sized_handler_three_paths(2)", sized_handler_three_paths(2), -1);

  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
