// RUN: %check_clang_tidy -std=c++29 %s readability-function-size %t -- \
// RUN:     -config='{CheckOptions: { \
// RUN:         readability-function-size.VariableThreshold: 0 \
// RUN:     }}'

// A pattern of a case condition (C++29, P2688) that selects between
// alternatives (an or-pattern) binds each variable once, as the pattern with a
// single alternative does, but every alternative declares a variable of its own
// for it. The check counted one variable for each alternative: the same
// condition had twice (or three times) the variables of the single pattern.
//
// Bad formatting is intentional, don't run clang-format over the whole file!

struct Pair { int first; int second; };
bool cnd();
void sink(int);

void plain(Pair p) { if (case [0, int a] = p) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 1 variables (threshold 0)

void two_alternatives(Pair p) { if (case [0, int a] or [int a, 0] = p) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'two_alternatives' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 1 variables (threshold 0)

void three_alternatives(Pair p) { if (case [0, int a] or [int a, 0] or [1, int a] = p) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'three_alternatives' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 1 variables (threshold 0)

void alternatives_that_bind_two(Pair p) { if (case [int a, 0] or [0, int a] = p and case [int b, 1] or [1, int b] = p) { sink(a + b); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'alternatives_that_bind_two' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 2 variables (threshold 0)

void alternatives_that_bind_a_variable_not_used(Pair p) { if (case [0, int a] or [int a, 0] = p) { } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'alternatives_that_bind_a_variable_not_used' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 1 variables (threshold 0)

void alternatives_and_a_variable(Pair p) { int x = 0; if (case [0, int a] or [int a, 0] = p) { sink(a + x); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'alternatives_and_a_variable' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 2 variables (threshold 0)

void alternatives_in_a_while(Pair p) { while (case [0, int a] or [int a, 0] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'alternatives_in_a_while' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 1 variables (threshold 0)

void alternatives_that_bind_a_reference(Pair p) { if (case [int &a, 0] or [0, int &a] = p) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'alternatives_that_bind_a_reference' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 1 variables (threshold 0)
