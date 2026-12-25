// RUN: %check_clang_tidy -std=c++29 %s bugprone-branch-clone %t -- -- -fno-delayed-template-parsing

// The handler of an if statement whose case condition selects between
// alternatives (an or-pattern) is not the then-statement the statement holds
// (an empty compound statement): the check compares the written handler.

struct Pair {
  int first;
  int second;
};

int identical_branches(Pair v) {
  if (case [0, int value] or [int value, 0] = v)
    // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: if with identical then and else branches [bugprone-branch-clone]
    return 1;
  else
    // CHECK-MESSAGES: :[[@LINE-1]]:3: note: else branch starts here
    return 1;
}

int identical_blocks(Pair v) {
  if (case [0, int value] or [int value, 0] = v) {
    // CHECK-MESSAGES: :[[@LINE-1]]:3: warning: if with identical then and else branches [bugprone-branch-clone]
    return 1;
  } else {
    // CHECK-MESSAGES: :[[@LINE-1]]:5: note: else branch starts here
    return 1;
  }
}

int different_branches(Pair v) {
  if (case [0, int value] or [int value, 0] = v)
    return 1;
  else
    return 2;
}

int different_branches_using_the_binding(Pair v) {
  if (case [0, int value] or [int value, 0] = v)
    return value;
  else
    return 2;
}

int else_if_chain(Pair v, int flag) {
  if (case [0, int value] or [int value, 0] = v)
    return 1;
    // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: repeated branch body in conditional chain [bugprone-branch-clone]
    // CHECK-MESSAGES: :[[@LINE-2]]:13: note: end of the original
  else if (flag > 0)
    return 2;
  else
    return 1;
    // CHECK-MESSAGES: :[[@LINE-1]]:5: note: clone 1 starts here
}
