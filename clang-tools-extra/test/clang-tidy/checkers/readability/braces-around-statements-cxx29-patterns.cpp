// RUN: %check_clang_tidy -std=c++29 %s readability-braces-around-statements %t

// The handler of a statement whose case condition selects between alternatives
// (an or-pattern, a pack) is not the body the statement holds (an empty
// compound statement): the check looks at the written handler, and finds the
// closing parenthesis of a condition that continues after the case condition.

struct Single {
  int first;
};

struct Pair {
  int first;
  int second;
};

int if_handler(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v)
    return a1;
  // CHECK-MESSAGES: :[[@LINE-2]]:43: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-FIXES: if (case [0, int a1] or [int a1, 0] = v) {
  // CHECK-FIXES-NEXT: return a1;
  // CHECK-FIXES-NEXT: }
  return 0;
}

int if_handler_in_braces(Pair v) {
  if (case [0, int a2] or [int a2, 0] = v) {
    return a2;
  }
  return 0;
}

int if_handler_with_else(Pair v) {
  if (case [0, int a3] or [int a3, 0] = v)
    return a3;
  else
    return 0;
  // CHECK-MESSAGES: :[[@LINE-4]]:43: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-MESSAGES: :[[@LINE-3]]:7: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-FIXES: if (case [0, int a3] or [int a3, 0] = v) {
  // CHECK-FIXES-NEXT: return a3;
  // CHECK-FIXES-NEXT: } else {
  // CHECK-FIXES-NEXT: return 0;
  // CHECK-FIXES-NEXT: }
}

int while_handler(Pair v) {
  int n = 0;
  while (case [0, int a4] or [int a4, 0] = v)
    n += a4;
  // CHECK-MESSAGES: :[[@LINE-2]]:46: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-FIXES: while (case [0, int a4] or [int a4, 0] = v) {
  // CHECK-FIXES-NEXT: n += a4;
  // CHECK-FIXES-NEXT: }
  return n;
}

int for_handler(Pair v) {
  int n = 0;
  for (; case [0, int a5] or [int a5, 0] = v; ++n)
    n += a5;
  // CHECK-MESSAGES: :[[@LINE-2]]:51: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-FIXES: for (; case [0, int a5] or [int a5, 0] = v; ++n) {
  // CHECK-FIXES-NEXT: n += a5;
  // CHECK-FIXES-NEXT: }
  return n;
}

int if_rest_of_the_condition(Pair subject, Single other) {
  if (case [int a6, auto ...rest] = subject and case [int more] = other and a6 > more)
    return a6 + more;
  // CHECK-MESSAGES: :[[@LINE-2]]:87: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-FIXES: if (case [int a6, auto ...rest] = subject and case [int more] = other and a6 > more) {
  // CHECK-FIXES-NEXT: return a6 + more;
  // CHECK-FIXES-NEXT: }
  return 0;
}
