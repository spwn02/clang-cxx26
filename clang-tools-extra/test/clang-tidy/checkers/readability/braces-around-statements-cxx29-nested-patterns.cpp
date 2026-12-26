// RUN: %check_clang_tidy -std=c++29 %s readability-braces-around-statements %t

// A statement whose case condition selects between alternatives (an or-pattern)
// keeps its handler in the instantiations of the condition (see
// braces-around-statements-cxx29-patterns.cpp). A statement in that handler has
// its own handler there: the check finds it, and the closing parenthesis of its
// condition, as well.

struct Pair {
  int first;
  int second;
};

int nested_if(Pair v, Pair w) {
  if (case [0, int a1] or [int a1, 0] = v) {
    if (case [1, int b1] or [int b1, 1] = w)
      return a1 + b1;
    // CHECK-MESSAGES: :[[@LINE-2]]:45: warning: statement should be inside braces [readability-braces-around-statements]
    // CHECK-FIXES: if (case [1, int b1] or [int b1, 1] = w) {
    // CHECK-FIXES-NEXT: return a1 + b1;
    // CHECK-FIXES-NEXT: }
  }
  return 0;
}

int nested_if_unbraced_outer(Pair v, Pair w) {
  if (case [0, int a2] or [int a2, 0] = v)
    // CHECK-MESSAGES: :[[@LINE-1]]:43: warning: statement should be inside braces [readability-braces-around-statements]
    // CHECK-FIXES: if (case [0, int a2] or [int a2, 0] = v) {
    if (case [1, int b2] or [int b2, 1] = w)
      return a2 + b2;
  // CHECK-MESSAGES: :[[@LINE-2]]:45: warning: statement should be inside braces [readability-braces-around-statements]
  // CHECK-FIXES: if (case [1, int b2] or [int b2, 1] = w) {
  // CHECK-FIXES-NEXT: return a2 + b2;
  // CHECK-FIXES-NEXT: }
  // CHECK-FIXES-NEXT: }
  return 0;
}

int nested_if_in_braces(Pair v, Pair w) {
  if (case [0, int a3] or [int a3, 0] = v) {
    if (case [1, int b3] or [int b3, 1] = w) {
      return a3 + b3;
    }
  }
  return 0;
}

int nested_while(Pair v, Pair w) {
  int n = 0;
  while (case [0, int a4] or [int a4, 0] = v) {
    while (case [1, int b4] or [int b4, 1] = w)
      n += a4 + b4;
    // CHECK-MESSAGES: :[[@LINE-2]]:48: warning: statement should be inside braces [readability-braces-around-statements]
    // CHECK-FIXES: while (case [1, int b4] or [int b4, 1] = w) {
    // CHECK-FIXES-NEXT: n += a4 + b4;
    // CHECK-FIXES-NEXT: }
    break;
  }
  return n;
}

int nested_for(Pair v, Pair w) {
  int n = 0;
  if (case [0, int a5] or [int a5, 0] = v) {
    for (; case [1, int b5] or [int b5, 1] = w; ++n)
      n += a5 + b5;
    // CHECK-MESSAGES: :[[@LINE-2]]:53: warning: statement should be inside braces [readability-braces-around-statements]
    // CHECK-FIXES: for (; case [1, int b5] or [int b5, 1] = w; ++n) {
    // CHECK-FIXES-NEXT: n += a5 + b5;
    // CHECK-FIXES-NEXT: }
  }
  return n;
}

int nested_rest_of_the_condition(Pair v, Pair w, bool flag) {
  if (case [0, int a6] or [int a6, 0] = v and flag) {
    if (case [1, int b6] or [int b6, 1] = w and a6 > 0)
      return a6 + b6;
    // CHECK-MESSAGES: :[[@LINE-2]]:56: warning: statement should be inside braces [readability-braces-around-statements]
    // CHECK-FIXES: if (case [1, int b6] or [int b6, 1] = w and a6 > 0) {
    // CHECK-FIXES-NEXT: return a6 + b6;
    // CHECK-FIXES-NEXT: }
  }
  return 0;
}
