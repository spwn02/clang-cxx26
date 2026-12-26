// RUN: %check_clang_tidy -std=c++29 %s readability-inconsistent-ifelse-braces %t

// The then-statement of an if statement whose case condition selects between
// alternatives (an or-pattern) is an empty compound statement: the handler the
// check looks at is in the instantiations of the condition.

struct Pair {
  int first;
  int second;
};

int use(int);

void unbraced_then(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v)
    use(a1);
  else {
    use(2);
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:43: warning: statement should have braces [readability-inconsistent-ifelse-braces]
// CHECK-FIXES: if (case [0, int a1] or [int a1, 0] = v) {
// CHECK-FIXES-NEXT: use(a1);
// CHECK-FIXES-NEXT: } else {

void unbraced_else(Pair v) {
  if (case [0, int a2] or [int a2, 0] = v) {
    use(a2);
  } else
    use(2);
}
// CHECK-MESSAGES: :[[@LINE-3]]:9: warning: statement should have braces [readability-inconsistent-ifelse-braces]

void both_braced(Pair v) {
  if (case [0, int a3] or [int a3, 0] = v) {
    use(a3);
  } else {
    use(2);
  }
}

void both_unbraced(Pair v) {
  if (case [0, int a4] or [int a4, 0] = v)
    use(a4);
  else
    use(2);
}

void nested_unbraced(Pair v, int n) {
  if (case [0, int a5] or [int a5, 0] = v)
    if (n)
      use(a5);
    else
      use(3);
  else {
    use(2);
  }
}
// CHECK-MESSAGES: :[[@LINE-9]]:43: warning: statement should have braces [readability-inconsistent-ifelse-braces]

void else_if_unbraced_handler(Pair v, int n) {
  if (n) {
    use(n);
  } else if (case [0, int a6] or [int a6, 0] = v)
    use(a6);
  else {
    use(2);
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:50: warning: statement should have braces [readability-inconsistent-ifelse-braces]

void plain_unbraced_then(Pair v) {
  if (case [0, int a7] = v)
    use(a7);
  else {
    use(2);
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:28: warning: statement should have braces [readability-inconsistent-ifelse-braces]
