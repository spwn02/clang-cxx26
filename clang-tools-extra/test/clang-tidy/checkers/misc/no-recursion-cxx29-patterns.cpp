// RUN: %check_clang_tidy -std=c++29 %s misc-no-recursion %t

// The handler, the rest of the condition and the increment of an if, while or
// for statement whose case condition selects between alternatives (an
// or-pattern) are in the instantiations of the case condition: a call in them
// is a call of the function, as it is in the plain form.

struct Pair {
  int first;
  int second;
};

void sink(int);

void recursive_handler_expanded(Pair p, int d) {
  if (case [0, int a1] or [int a1, 0] = p) {
    recursive_handler_expanded(p, d - 1);
  }
}
// CHECK-NOTES: :[[@LINE-5]]:6: warning: function 'recursive_handler_expanded' is within a recursive call chain [misc-no-recursion]
// CHECK-NOTES: :[[@LINE-6]]:6: note: example recursive call chain, starting from function 'recursive_handler_expanded'
// CHECK-NOTES: :[[@LINE-5]]:5: note: Frame #1: function 'recursive_handler_expanded' calls function 'recursive_handler_expanded' here:
// CHECK-NOTES: :[[@LINE-6]]:5: note: ... which was the starting point of the recursive call chain; there may be other cycles

void recursive_handler_plain(Pair p, int d) {
  if (case [0, int a2] = p) {
    recursive_handler_plain(p, d - 1);
  }
}
// CHECK-NOTES: :[[@LINE-5]]:6: warning: function 'recursive_handler_plain' is within a recursive call chain [misc-no-recursion]
// CHECK-NOTES: :[[@LINE-6]]:6: note: example recursive call chain, starting from function 'recursive_handler_plain'
// CHECK-NOTES: :[[@LINE-5]]:5: note: Frame #1: function 'recursive_handler_plain' calls function 'recursive_handler_plain' here:
// CHECK-NOTES: :[[@LINE-6]]:5: note: ... which was the starting point of the recursive call chain; there may be other cycles

void recursive_while_expanded(Pair p, int d) {
  while (case [0, int a3] or [int a3, 0] = p) {
    recursive_while_expanded(p, d - 1);
    break;
  }
}
// CHECK-NOTES: :[[@LINE-6]]:6: warning: function 'recursive_while_expanded' is within a recursive call chain [misc-no-recursion]
// CHECK-NOTES: :[[@LINE-7]]:6: note: example recursive call chain, starting from function 'recursive_while_expanded'
// CHECK-NOTES: :[[@LINE-6]]:5: note: Frame #1: function 'recursive_while_expanded' calls function 'recursive_while_expanded' here:
// CHECK-NOTES: :[[@LINE-7]]:5: note: ... which was the starting point of the recursive call chain; there may be other cycles

void recursive_for_body_expanded(Pair p, int d) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = p; ++i) {
    recursive_for_body_expanded(p, d - 1);
    break;
  }
}
// CHECK-NOTES: :[[@LINE-6]]:6: warning: function 'recursive_for_body_expanded' is within a recursive call chain [misc-no-recursion]
// CHECK-NOTES: :[[@LINE-7]]:6: note: example recursive call chain, starting from function 'recursive_for_body_expanded'
// CHECK-NOTES: :[[@LINE-6]]:5: note: Frame #1: function 'recursive_for_body_expanded' calls function 'recursive_for_body_expanded' here:
// CHECK-NOTES: :[[@LINE-7]]:5: note: ... which was the starting point of the recursive call chain; there may be other cycles

void recursive_increment_expanded(Pair p, int d) {
  for (int i = 0; case [0, int a5] or [int a5, 0] = p; recursive_increment_expanded(p, d - 1)) {
    sink(a5);
  }
}
// CHECK-NOTES: :[[@LINE-5]]:6: warning: function 'recursive_increment_expanded' is within a recursive call chain [misc-no-recursion]
// CHECK-NOTES: :[[@LINE-6]]:6: note: example recursive call chain, starting from function 'recursive_increment_expanded'
// CHECK-NOTES: :[[@LINE-6]]:56: note: Frame #1: function 'recursive_increment_expanded' calls function 'recursive_increment_expanded' here:
// CHECK-NOTES: :[[@LINE-7]]:56: note: ... which was the starting point of the recursive call chain; there may be other cycles

bool recursive_rest_expanded(Pair p, int d);

void recursive_rest_caller_expanded(Pair p, int d) {
  if (case [0, int a6] or [int a6, 0] = p and recursive_rest_expanded(p, d - 1)) {
    sink(a6);
  }
}
// CHECK-NOTES: :[[@LINE-5]]:6: warning: function 'recursive_rest_caller_expanded' is within a recursive call chain [misc-no-recursion]

bool recursive_rest_expanded(Pair p, int d) {
  if (case [0, int a7] or [int a7, 0] = p and d > 0) {
    recursive_rest_caller_expanded(p, d);
  }
  return false;
}
// CHECK-NOTES: :[[@LINE-6]]:6: note: example recursive call chain, starting from function 'recursive_rest_expanded'
// CHECK-NOTES: :[[@LINE-5]]:5: note: Frame #1: function 'recursive_rest_expanded' calls function 'recursive_rest_caller_expanded' here:
// CHECK-NOTES: :[[@LINE-14]]:47: note: Frame #2: function 'recursive_rest_caller_expanded' calls function 'recursive_rest_expanded' here:
// CHECK-NOTES: :[[@LINE-15]]:47: note: ... which was the starting point of the recursive call chain; there may be other cycles
// CHECK-NOTES: :[[@LINE-10]]:6: warning: function 'recursive_rest_expanded' is within a recursive call chain [misc-no-recursion]

void not_recursive_expanded(Pair p, int d) {
  if (case [0, int a8] or [int a8, 0] = p) {
    sink(a8);
  }
}
