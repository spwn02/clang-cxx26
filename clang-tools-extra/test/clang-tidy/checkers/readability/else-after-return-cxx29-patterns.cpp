// RUN: %check_clang_tidy -std=c++29 %s readability-else-after-return %t -- -- -fexceptions

// The handler of an if statement whose case condition selects between
// alternatives (an or-pattern) is not the then-statement the statement holds (an
// empty compound statement): the check looks at the written handler, and at the
// handlers of the expanded case conditions in the else branch for the uses of
// the variables of the condition.

struct Pair {
  int first;
  int second;
};

int use(int);
int make();

int if_return(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v) {
    return a1;
  } else {
    return 2;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:5: warning: do not use 'else' after 'return' [readability-else-after-return]

int if_return_unbraced(Pair v) {
  if (case [0, int a2] or [int a2, 0] = v)
    return a2;
  else
    return 2;
}
// CHECK-MESSAGES: :[[@LINE-3]]:3: warning: do not use 'else' after 'return' [readability-else-after-return]

int if_return_in_scope(Pair v) {
  if (case [0, int a3] or [int a3, 0] = v) {
    return a3;
  } else {
    use(1);
  }
  return 0;
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: do not use 'else' after 'return' [readability-else-after-return]

void loop_continue(Pair v, int n) {
  for (int i = 0; i < n; ++i) {
    if (case [0, int a4] or [int a4, 0] = v) {
      continue;
    } else {
      use(i);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:7: warning: do not use 'else' after 'continue' [readability-else-after-return]

int plain_return(Pair v) {
  if (case [0, int a5] = v) {
    return a5;
  } else {
    return 2;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:5: warning: do not use 'else' after 'return' [readability-else-after-return]

int no_interruption(Pair v) {
  if (case [0, int a6] or [int a6, 0] = v) {
    use(a6);
  } else {
    return 2;
  }
  return 0;
}

// The condition variable is used inside the handler of an expanded case
// condition in the else branch: the declaration cannot stay in the if.
int variable_used_in_nested_handler(Pair v) {
  if (int x = make()) {
    return 1;
  } else {
    if (case [0, int a8] or [int a8, 0] = v) {
      return x;
    }
    return 2;
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:5: warning: do not use 'else' after 'return' [readability-else-after-return]
// CHECK-FIXES: int x = make();
// CHECK-FIXES-NEXT: if (x) {

int init_used_in_nested_handler(Pair v) {
  if (int y = make(); y > 1) {
    return 1;
  } else {
    if (case [0, int a9] or [int a9, 0] = v) {
      return y;
    }
    return 2;
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:5: warning: do not use 'else' after 'return' [readability-else-after-return]
// CHECK-FIXES: int y = make();
// CHECK-FIXES-NEXT: {{.*}}y > 1) {

int variable_used_in_nested_plain_handler(Pair v) {
  if (int z = make()) {
    return 1;
  } else {
    if (case [0, int a10] = v) {
      return z;
    }
    return 2;
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:5: warning: do not use 'else' after 'return' [readability-else-after-return]
// CHECK-FIXES: int z = make();
// CHECK-FIXES-NEXT: if (z) {
