// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O1 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O3 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -Os %s -o %t
// RUN: %t

// The labels of a body that is emitted more than once in a function: a handler
// of a match that the decision tree reaches by several paths, a default
// argument, a default member initializer. Each emission has labels of its own
// (a label is jumped to from the body alone), and the lexical scope that was
// told of a label when it was emitted, where there are cleanups (every -O but
// -O0 has the lifetime markers of the variables), finds it when it ends. The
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

__attribute__((noinline)) int rt(int X) { return X; }
struct Pair { int a; int b; };
__attribute__((noinline)) Pair mk(int A, int B) { return {A, B}; }

// A destructor that is seen: it adds ten to what the object was made with.
struct Seen {
  int *P;
  explicit Seen(int *P) : P(P) { ++*P; }
  ~Seen() { *P += 10; }
};

// ---- a handler of a match that is emitted once ------------------------------------

int handler_do() {
  { return match (rt(4)) -> int { case int q => do { goto L; L: do_return q + 1; }; }; }
}
int handler_statement_expression() {
  { return match (rt(4)) -> int { case int q => ({ goto L; L: q + 2; }); }; }
}
int handler_backward() {
  return match (rt(4)) -> int {
    case int q => do { int n = 0; B: ++n; if (n < 3) goto B; do_return q + n; };
  };
}
int handler_in_a_nested_block() {
  {
    {
      return match (rt(4)) -> int {
        case int q => do { { goto L; } L: do_return q + 4; };
      };
    }
  }
}

// ---- a handler that the decision tree emits on several paths -------------------

int shared_handler(int K) {
  return match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] => do { goto L; L: do_return v + 100; };
    case [int a, int b] if (a > 100) => a;
    case [int a, int b] => ({ int t = a + b; goto M; t = 0; M: t; });
  };
}
int shared_handler_with_cleanups(int *C, int K) {
  return match (mk(K, K + 1)) -> int {
    case [0, int v] or [int v, 5] => do {
      Seen S(C);
      goto L;
      L:
      do_return v + *C;
    };
    case _ => -1;
  };
}
int guard_with_a_label(int K) {
  return match (rt(K)) -> int {
    case int q if (({ goto L; L: q > 1; })) => q * 2;
    case int q => q + 100;
  };
}

// ---- a default argument ----------------------------------------------------------

int defaulted(int D = match (rt(4)) -> int {
  case int q => do { int t = q; goto L; t = 100; L: do_return t + 1; };
}) {
  return D;
}
int defaulted_do(int D = do { goto L; L: do_return 3; }) { return D; }
int defaulted_backward(int D = do { int n = 0; B: ++n; if (n < 4) goto B; do_return n; }) {
  return D;
}
int called_0() { return defaulted(7); }
int called_1() { return defaulted(); }
int called_2() { return defaulted() + defaulted(); }
int called_3() { return defaulted() + defaulted_do() + defaulted() + defaulted_do() + defaulted_backward(); }
int called_in_a_loop() {
  int S = 0;
  for (int I = 0; I < 3; ++I)
    S += defaulted() + defaulted_do();
  return S;
}
int called_in_blocks() {
  int S = 0;
  {
    S += defaulted_do();
    {
      S += defaulted_do();
    }
    S += defaulted_do();
  }
  return S;
}
int called_with_cleanups(int *C) {
  Seen A(C);
  int V = defaulted_do();
  Seen B(C);
  return V + defaulted_do() + *C;
}
template <class T>
T defaulted_template(T D = match (rt(4)) -> T {
  case int q => do { goto L; L: do_return T(q + 1); };
}) {
  return D;
}

// ---- a default member initializer -------------------------------------------------

struct Member {
  int M = do { goto L; L: do_return 1; };
  int N = match (rt(5)) -> int { case int q => do { goto L; L: do_return q; }; };
};
template <class T> struct MemberTemplate {
  T M = do { goto L; L: do_return T(2); };
  T N = match (rt(5)) -> T { case int q => do { goto L; L: do_return T(q); }; };
};
struct WithCleanups {
  int *C;
  int M = do { Seen S(C); goto L; L: do_return *C; };
  explicit WithCleanups(int *C) : C(C) {}
};

// ---- a label in a lambda in a handler ---------------------------------------------

int in_a_lambda() {
  return match (rt(4)) -> int {
    case int q => [q] { goto L; L: return q + 9; }();
  };
}
int lambda_in_a_default_argument(int D = [] { goto L; L: return 5; }()) { return D; }

int main() {
  EXPECT("handler_do", handler_do(), 5);
  EXPECT("handler_statement_expression", handler_statement_expression(), 6);
  EXPECT("handler_backward", handler_backward(), 7);
  EXPECT("handler_in_a_nested_block", handler_in_a_nested_block(), 8);

  EXPECT("shared_handler(0)", shared_handler(0), 101);
  EXPECT("shared_handler(4)", shared_handler(4), 104);
  EXPECT("shared_handler(7)", shared_handler(7), 15);
  EXPECT("shared_handler(200)", shared_handler(200), 200);
  {
    int C = 0;
    EXPECT("shared_handler_with_cleanups(0)", shared_handler_with_cleanups(&C, 0), 2);
    EXPECT("cleanups ran (0)", C, 11);
    C = 0;
    EXPECT("shared_handler_with_cleanups(4)", shared_handler_with_cleanups(&C, 4), 5);
    EXPECT("cleanups ran (4)", C, 11);
    C = 0;
    EXPECT("shared_handler_with_cleanups(9)", shared_handler_with_cleanups(&C, 9), -1);
    EXPECT("no cleanups (9)", C, 0);
  }
  EXPECT("guard_with_a_label(5)", guard_with_a_label(5), 10);
  EXPECT("guard_with_a_label(1)", guard_with_a_label(1), 101);

  EXPECT("called_0", called_0(), 7);
  EXPECT("called_1", called_1(), 5);
  EXPECT("called_2", called_2(), 10);
  EXPECT("called_3", called_3(), 5 + 3 + 5 + 3 + 4);
  EXPECT("called_in_a_loop", called_in_a_loop(), 3 * (5 + 3));
  EXPECT("called_in_blocks", called_in_blocks(), 9);
  {
    int C = 0;
    // The value is read before the destructors run: 1, 2, then 12 and 22.
    EXPECT("called_with_cleanups", called_with_cleanups(&C), 3 + 3 + 2);
    EXPECT("called_with_cleanups C", C, 22);
  }
  EXPECT("defaulted_template<int>", defaulted_template<int>(), 5);
  EXPECT("defaulted_template<long>", (int)defaulted_template<long>(), 5);
  EXPECT("defaulted_template twice", defaulted_template<int>() + defaulted_template<int>(), 10);

  {
    Member A, B, C;
    EXPECT("Member::M", A.M + B.M + C.M, 3);
    EXPECT("Member::N", A.N + B.N + C.N, 15);
    MemberTemplate<int> TA, TB;
    MemberTemplate<long> TC;
    EXPECT("MemberTemplate<int>::M", TA.M + TB.M, 4);
    EXPECT("MemberTemplate<int>::N", TA.N + TB.N, 10);
    EXPECT("MemberTemplate<long>::M", (int)TC.M, 2);
    EXPECT("MemberTemplate<long>::N", (int)TC.N, 5);
    int Counter = 0;
    WithCleanups W1(&Counter);
    EXPECT("WithCleanups 1", W1.M, 1);
    WithCleanups W2(&Counter);
    EXPECT("WithCleanups 2", W2.M, 12);
    EXPECT("WithCleanups C", Counter, 22);
  }

  EXPECT("in_a_lambda", in_a_lambda(), 13);
  EXPECT("lambda_in_a_default_argument", lambda_in_a_default_argument() + lambda_in_a_default_argument(), 10);

  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
