// RUN: %check_clang_tidy -std=c++29 %s readability-function-cognitive-complexity %t -- \
// RUN:   -config='{CheckOptions: {readability-function-cognitive-complexity.Threshold: 0}}'

void plain() {
  // CHECK-NOTES: :[[@LINE-1]]:6: warning: function 'plain' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]
  for (;;) {
    // CHECK-NOTES: :[[@LINE-1]]:3: note: +1, including nesting penalty of 0, nesting level increased to 1
    for (;;) {
      // CHECK-NOTES: :[[@LINE-1]]:5: note: +2, including nesting penalty of 1, nesting level increased to 2
      break; // an unlabeled jump costs nothing
    }
  }
}

void labelled() {
  // CHECK-NOTES: :[[@LINE-1]]:6: warning: function 'labelled' has cognitive complexity of 4 (threshold 0) [readability-function-cognitive-complexity]
outer:
  for (;;) {
    // CHECK-NOTES: :[[@LINE-1]]:3: note: +1, including nesting penalty of 0, nesting level increased to 1
    for (;;) {
      // CHECK-NOTES: :[[@LINE-1]]:5: note: +2, including nesting penalty of 1, nesting level increased to 2
      break outer;
      // CHECK-NOTES: :[[@LINE-1]]:7: note: +1
    }
  }
}
