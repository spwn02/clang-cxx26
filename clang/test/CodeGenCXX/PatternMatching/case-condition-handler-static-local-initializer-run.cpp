// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The copies that the expansion of a case condition makes of its handler share
// the variable with static storage duration that the handler declares. An
// initializer with code that declares variables of its own (a match with a
// subject that is not constant has the variable of the subject) is one
// expression, and each path to the declaration emitted it: the second emission
// found the variables of the first one still declared, and the compiler
// stopped. The variable is initialized once, by the path that is reached first.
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

int subject = 3;
int calls = 0;
__attribute__((noinline)) int weigh(int X) {
  ++calls;
  return X * 10;
}

__attribute__((noinline)) int in_if(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = match (subject) -> int {
      case 3 => weigh(7);
      case _ => 1;
    };
    return n + v;
  }
  return -1;
}

__attribute__((noinline)) int in_while(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    static int n = match (subject) -> int { case _ => weigh(2); };
    return n + v;
  }
  return -1;
}

__attribute__((noinline)) int in_for(P p) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    static int n = match (subject) -> int {
      case 3 => weigh(1);
      case _ => 0;
    };
    return n + v + i;
  }
  return -1;
}

// The match is an operand of the initializer.
__attribute__((noinline)) int in_call(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    static int n = weigh(match (subject) -> int { case _ => 5; });
    return n + v;
  }
  return -1;
}

// An arm of a match.
__attribute__((noinline)) int in_arm(P p) {
  return match (p) -> int {
    case [0, int v] or [int v, 0] => do {
      static int n = match (subject) -> int {
        case 3 => weigh(4);
        case _ => 0;
      };
      do_return n + v;
    };
    case _ => -1;
  };
}

int main() {
  // 70 + 5, then the variable is there: 70 + 6.
  EXPECT("if 0,5", in_if({0, 5}), 75);
  EXPECT("if 6,0", in_if({6, 0}), 76);
  EXPECT("if none", in_if({1, 1}), -1);
  EXPECT("if initialized once", calls, 1);

  EXPECT("while 5,0", in_while({5, 0}), 25);
  EXPECT("while 0,6", in_while({0, 6}), 26);
  EXPECT("while initialized once", calls, 2);

  // 10 + v + i, with i = 0.
  EXPECT("for 0,5", in_for({0, 5}), 15);
  EXPECT("for 6,0", in_for({6, 0}), 16);
  EXPECT("for initialized once", calls, 3);

  EXPECT("call 0,1", in_call({0, 1}), 51);
  EXPECT("call 2,0", in_call({2, 0}), 52);
  EXPECT("call initialized once", calls, 4);

  EXPECT("arm 0,5", in_arm({0, 5}), 45);
  EXPECT("arm 6,0", in_arm({6, 0}), 46);
  EXPECT("arm none", in_arm({1, 1}), -1);
  EXPECT("arm initialized once", calls, 5);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
