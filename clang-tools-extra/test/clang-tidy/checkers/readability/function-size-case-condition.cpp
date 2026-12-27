// RUN: %check_clang_tidy -std=c++29 %s readability-function-size %t -- \
// RUN:     -config='{CheckOptions: { \
// RUN:         readability-function-size.StatementThreshold: 0 \
// RUN:     }}'

// The rest of the condition after a case condition (C++29, P2688) is in the
// instantiations of the case condition when the pattern selects between
// alternatives (an or-pattern). The traversal of the statement visits it as a
// child of the statement, and the check counted it as a statement of its own:
// the same condition counted one statement more (one for every rest) for the
// alternatives than for the single pattern.
//
// Bad formatting is intentional, don't run clang-format over the whole file!

struct Pair { int first; int second; };
bool cnd();
void sink(int);

void plain_without_a_rest(Pair p, Pair q) { if (case [0, int a] = p) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain_without_a_rest' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void expanded_without_a_rest(Pair p, Pair q) { if (case [0, int a] or [int a, 0] = p) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'expanded_without_a_rest' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void plain_with_a_rest(Pair p, Pair q) { if (case [0, int a] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain_with_a_rest' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void expanded_with_a_rest(Pair p, Pair q) { if (case [0, int a] or [int a, 0] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'expanded_with_a_rest' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void plain_after_a_term(Pair p, Pair q) { if (cnd() and case [0, int a] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain_after_a_term' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void expanded_after_a_term(Pair p, Pair q) { if (cnd() and case [0, int a] or [int a, 0] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'expanded_after_a_term' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void plain_two_case_conditions(Pair p, Pair q) { if (case [0, int a] = p and case [int b, 1] = q and cnd()) { sink(a + b); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain_two_case_conditions' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void expanded_two_case_conditions(Pair p, Pair q) { if (case [0, int a] or [int a, 0] = p and case [int b, 1] or [1, int b] = q and cnd()) { sink(a + b); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'expanded_two_case_conditions' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void plain_while(Pair p, Pair q) { while (case [0, int a] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain_while' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void expanded_while(Pair p, Pair q) { while (case [0, int a] or [int a, 0] = p and cnd()) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'expanded_while' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 3 statements (threshold 0)

void plain_for(Pair p, Pair q) { for (int i = 0; case [0, int a] = p and cnd(); ++i) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'plain_for' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 5 statements (threshold 0)

void expanded_for(Pair p, Pair q) { for (int i = 0; case [0, int a] or [int a, 0] = p and cnd(); ++i) { sink(a); } }
// CHECK-MESSAGES: :[[@LINE-1]]:6: warning: function 'expanded_for' exceeds recommended size/complexity thresholds [readability-function-size]
// CHECK-MESSAGES: :[[@LINE-2]]:6: note: 5 statements (threshold 0)

