// RUN: %check_clang_tidy -std=c++29 %s readability-misleading-indentation %t -- -- -fno-delayed-template-parsing

// The statement an if, while or for statement whose case condition selects
// between alternatives (an or-pattern) controls is not the then-statement or the
// body the statement holds (an empty compound statement): the check looks at the
// handler that is in the instantiations of the condition.

struct Pair {
  int first;
  int second;
};

int use(int);

void if_handler(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v)
    use(a1);
    use(2);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: misleading indentation: statement is indented too deeply [readability-misleading-indentation]

void while_handler(Pair v) {
  while (case [0, int a2] or [int a2, 0] = v)
    use(a2);
    use(2);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: misleading indentation: statement is indented too deeply [readability-misleading-indentation]

void for_handler(Pair v) {
  for (int i = 0; case [0, int a3] or [int a3, 0] = v; ++i)
    use(a3);
    use(2);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: misleading indentation: statement is indented too deeply [readability-misleading-indentation]

void plain_handler(Pair v) {
  if (case [0, int a4] = v)
    use(a4);
    use(2);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: misleading indentation: statement is indented too deeply [readability-misleading-indentation]

void braced_handler(Pair v) {
  if (case [0, int a5] or [int a5, 0] = v) {
    use(a5);
  }
  use(2);
}

void aligned_statement(Pair v) {
  if (case [0, int a6] or [int a6, 0] = v)
    use(a6);
  use(2);
}

void dangling_else(Pair v) {
  if (case [0, int a7] or [int a7, 0] = v) {
    use(a7);
  }
    else {
    use(2);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:5: warning: different indentation for 'if' and corresponding 'else' [readability-misleading-indentation]

void dangling_else_aligned(Pair v) {
  if (case [0, int a8] or [int a8, 0] = v) {
    use(a8);
  }
  else {
    use(2);
  }
}
