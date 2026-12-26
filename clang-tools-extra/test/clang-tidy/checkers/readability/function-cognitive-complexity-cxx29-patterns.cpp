// RUN: %check_clang_tidy -std=c++29 %s readability-function-cognitive-complexity %t -- \
// RUN:   -config='{CheckOptions: {readability-function-cognitive-complexity.Threshold: 0}}' -- -fblocks -fexceptions -w

// The handler of an if, while or for statement whose case condition selects
// between alternatives (an or-pattern) is not the statement the statement holds
// (an empty compound statement): the handler and the rest of the condition are
// in the instantiations of the condition, and are part of the complexity of the
// function. Each of the functions below is as complex as the function with the
// same name and the plain condition.

struct Pair {
  int first;
  int second;
};

void g();

void handler_nests_a_loop(Pair v, bool x) {
  if (case [0, int a1] or [int a1, 0] = v) {
    for (;;) {
      if (x)
        g();
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-8]]:6: warning: function 'handler_nests_a_loop' has cognitive complexity of 6 (threshold 0) [readability-function-cognitive-complexity]

void plain_handler_nests_a_loop(Pair v, bool x) {
  if (case [0, int a2] = v) {
    for (;;) {
      if (x)
        g();
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-8]]:6: warning: function 'plain_handler_nests_a_loop' has cognitive complexity of 6 (threshold 0) [readability-function-cognitive-complexity]

void rest_of_condition(Pair v, bool x, bool y) {
  if (case [0, int a3] or [int a3, 0] = v and (x || y)) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'rest_of_condition' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void else_if_with_handler(Pair v, bool x) {
  if (x) {
    g();
  } else if (case [0, int a4] or [int a4, 0] = v) {
    while (x)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-8]]:6: warning: function 'else_if_with_handler' has cognitive complexity of 4 (threshold 0) [readability-function-cognitive-complexity]

void while_handler(Pair v, bool x) {
  while (case [0, int a5] or [int a5, 0] = v) {
    if (x)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:6: warning: function 'while_handler' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void empty_handler(Pair v) {
  if (case [0, int a6] or [int a6, 0] = v) {
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:6: warning: function 'empty_handler' has cognitive complexity of 1 (threshold 0) [readability-function-cognitive-complexity]

void plain_rest_of_condition(Pair v, bool x, bool y) {
  if (case [0, int a7] = v and (x || y)) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_rest_of_condition' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void same_operator_in_rest(Pair v, bool x, bool y) {
  if (case [0, int a8] or [int a8, 0] = v and x && y) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'same_operator_in_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_same_operator_in_rest(Pair v, bool x, bool y) {
  if (case [0, int a9] = v and x && y) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_same_operator_in_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void else_if_rest_of_condition(Pair v, bool x, bool y) {
  if (x) {
    g();
  } else if (case [0, int a10] or [int a10, 0] = v and (x || y)) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: function 'else_if_rest_of_condition' has cognitive complexity of 4 (threshold 0) [readability-function-cognitive-complexity]

void plain_else_if_rest_of_condition(Pair v, bool x, bool y) {
  if (x) {
    g();
  } else if (case [0, int a11] = v and (x || y)) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: function 'plain_else_if_rest_of_condition' has cognitive complexity of 4 (threshold 0) [readability-function-cognitive-complexity]

void for_handler(Pair v, bool x) {
  for (int i = 0; case [0, int a12] or [int a12, 0] = v; ++i) {
    if (x)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:6: warning: function 'for_handler' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void plain_for_handler(Pair v, bool x) {
  for (int i = 0; case [0, int a13] = v; ++i) {
    if (x)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:6: warning: function 'plain_for_handler' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

// The 'and' that joins the rest of an expanded case condition to the pattern has
// no node of its own: it is accounted for as the '&&' that joins them in the
// plain form. It continues the sequence of '&&' that the condition already is
// (`x and case ... and y` is `(x && case ...) && y`) and does not count a second
// time, and the rest of the condition of a loop counts as the rest of the
// condition of an if statement does.

bool cnd();

void while_one_continuation(Pair v) {
  while (case [0, int b1] or [int b1, 0] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'while_one_continuation' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_one_continuation(Pair v) {
  while (case [0, int b2] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_while_one_continuation' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void for_one_continuation(Pair v) {
  for (int i = 0; case [0, int b3] or [int b3, 0] = v and cnd(); ++i) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'for_one_continuation' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_for_one_continuation(Pair v) {
  for (int i = 0; case [0, int b4] = v and cnd(); ++i) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_for_one_continuation' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void while_same_operator_in_rest(Pair v, bool x, bool y) {
  while (case [0, int b5] or [int b5, 0] = v and x && y) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'while_same_operator_in_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_same_operator_in_rest(Pair v, bool x, bool y) {
  while (case [0, int b6] = v and x && y) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_while_same_operator_in_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void while_other_operator_in_rest(Pair v, bool x, bool y) {
  while (case [0, int b7] or [int b7, 0] = v and (x || y)) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'while_other_operator_in_rest' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_other_operator_in_rest(Pair v, bool x, bool y) {
  while (case [0, int b8] = v and (x || y)) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_while_other_operator_in_rest' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void while_prefix_and_rest(Pair v, bool x) {
  while (x and case [0, int b9] or [int b9, 0] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'while_prefix_and_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_prefix_and_rest(Pair v, bool x) {
  while (x and case [0, int b10] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_while_prefix_and_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void for_prefix_and_rest(Pair v, bool x) {
  for (int i = 0; x and case [0, int b11] or [int b11, 0] = v and cnd(); ++i) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'for_prefix_and_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_for_prefix_and_rest(Pair v, bool x) {
  for (int i = 0; x and case [0, int b12] = v and cnd(); ++i) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_for_prefix_and_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void if_prefix_and_rest(Pair v, bool x) {
  if (x and case [0, int b13] or [int b13, 0] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'if_prefix_and_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_if_prefix_and_rest(Pair v, bool x) {
  if (x and case [0, int b14] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_if_prefix_and_rest' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void else_if_prefix_and_rest(Pair v, bool x) {
  if (x) {
    g();
  } else if (x and case [0, int b15] or [int b15, 0] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: function 'else_if_prefix_and_rest' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void plain_else_if_prefix_and_rest(Pair v, bool x) {
  if (x) {
    g();
  } else if (x and case [0, int b16] = v and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: function 'plain_else_if_prefix_and_rest' has cognitive complexity of 3 (threshold 0) [readability-function-cognitive-complexity]

void while_call_in_rest(Pair v, bool x) {
  while (case [0, int b17] or [int b17, 0] = v and (x || cnd())) {
    if (x)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:6: warning: function 'while_call_in_rest' has cognitive complexity of 5 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_call_in_rest(Pair v, bool x) {
  while (case [0, int b18] = v and (x || cnd())) {
    if (x)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:6: warning: function 'plain_while_call_in_rest' has cognitive complexity of 5 (threshold 0) [readability-function-cognitive-complexity]

void while_two_cases(Pair v, Pair w) {
  while (case [0, int b19] or [int b19, 0] = v and case [0, int b20] or [int b20, 0] = w and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'while_two_cases' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_two_cases(Pair v, Pair w) {
  while (case [0, int b21] = v and case [0, int b22] = w and cnd()) {
    g();
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: function 'plain_while_two_cases' has cognitive complexity of 2 (threshold 0) [readability-function-cognitive-complexity]

void while_nested_in_if(Pair v, bool x) {
  if (x) {
    while (case [0, int b23] or [int b23, 0] = v and cnd()) {
      g();
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: function 'while_nested_in_if' has cognitive complexity of 4 (threshold 0) [readability-function-cognitive-complexity]

void plain_while_nested_in_if(Pair v, bool x) {
  if (x) {
    while (case [0, int b24] = v and cnd()) {
      g();
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: function 'plain_while_nested_in_if' has cognitive complexity of 4 (threshold 0) [readability-function-cognitive-complexity]
