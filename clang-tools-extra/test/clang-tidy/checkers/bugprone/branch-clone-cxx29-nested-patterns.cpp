// RUN: %check_clang_tidy -std=c++29 %s bugprone-branch-clone %t -- -- -fno-delayed-template-parsing

// The handler of an if statement whose case condition selects between
// alternatives (an or-pattern) is not the then-statement the statement holds
// (see branch-clone-cxx29-patterns.cpp). A statement in that handler has its
// own handler in the instantiations of its own condition: the check compares
// that handler too.

struct Pair {
  int first;
  int second;
};

int identical_inner_branches(Pair v, Pair w) {
  if (case [0, int value] or [int value, 0] = v) {
    if (case [1, int other] or [int other, 1] = w)
      // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: if with identical then and else branches [bugprone-branch-clone]
      return 1;
    else
      // CHECK-MESSAGES: :[[@LINE-1]]:5: note: else branch starts here
      return 1;
  }
  return 0;
}

int different_inner_branches(Pair v, Pair w) {
  if (case [0, int value] or [int value, 0] = v) {
    if (case [1, int other] or [int other, 1] = w)
      return value;
    else
      return 1;
  }
  return 0;
}

int different_inner_branches_using_the_binding(Pair v, Pair w) {
  if (case [0, int value] or [int value, 0] = v) {
    if (case [1, int other] or [int other, 1] = w)
      return other;
    else
      return value;
  }
  return 0;
}

int identical_inner_blocks(Pair v, Pair w) {
  if (case [0, int value] or [int value, 0] = v) {
    if (case [1, int other] or [int other, 1] = w) {
      // CHECK-MESSAGES: :[[@LINE-1]]:5: warning: if with identical then and else branches [bugprone-branch-clone]
      return 1;
    } else {
      // CHECK-MESSAGES: :[[@LINE-1]]:7: note: else branch starts here
      return 1;
    }
  }
  return 0;
}

int inner_else_if_chain(Pair v, Pair w, int flag) {
  if (case [0, int value] or [int value, 0] = v) {
    if (case [1, int other] or [int other, 1] = w)
      return 1;
      // CHECK-MESSAGES: :[[@LINE-1]]:7: warning: repeated branch body in conditional chain [bugprone-branch-clone]
      // CHECK-MESSAGES: :[[@LINE-2]]:15: note: end of the original
    else if (flag > 0)
      return 2;
    else
      return 1;
      // CHECK-MESSAGES: :[[@LINE-1]]:7: note: clone 1 starts here
  }
  return 0;
}

int inner_while_in_if(Pair v, Pair w) {
  if (case [0, int value] or [int value, 0] = v) {
    while (case [1, int other] or [int other, 1] = w) {
      return 1;
    }
    return 2;
  }
  return 0;
}
