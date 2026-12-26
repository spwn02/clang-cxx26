// RUN: %check_clang_tidy -std=c++29 %s bugprone-assignment-in-if-condition %t

// The rest of the condition of an if statement whose case condition selects
// between alternatives (an or-pattern) is in the instantiations of the case
// condition, and the statement holds the case condition alone. An assignment in
// the rest of the condition is an assignment in the condition, as it is in the
// plain form, where the rest is the right operand of an '&&'.

struct Pair {
  int first;
  int second;
};

int side();
bool cnd();

void assignment_in_rest_expanded(Pair p, int x) {
  if (case [0, int a1] or [int a1, 0] = p and (x = side())) {
    x = a1;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:50: warning: an assignment within an 'if' condition is bug-prone [bugprone-assignment-in-if-condition]

void assignment_in_rest_plain(Pair p, int x) {
  if (case [0, int a2] = p and (x = side())) {
    x = a2;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:35: warning: an assignment within an 'if' condition is bug-prone [bugprone-assignment-in-if-condition]

void assignment_in_second_part_expanded(Pair p, int x) {
  if (case [0, int a3] or [int a3, 0] = p and cnd() and (x = side())) {
    x = a3;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:60: warning: an assignment within an 'if' condition is bug-prone [bugprone-assignment-in-if-condition]

void assignment_in_second_part_plain(Pair p, int x) {
  if (case [0, int a4] = p and cnd() and (x = side())) {
    x = a4;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:45: warning: an assignment within an 'if' condition is bug-prone [bugprone-assignment-in-if-condition]

void assignment_after_prefix_expanded(Pair p, int x) {
  if (cnd() and case [0, int a5] or [int a5, 0] = p and (x = side())) {
    x = a5;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:60: warning: an assignment within an 'if' condition is bug-prone [bugprone-assignment-in-if-condition]

void assignment_after_prefix_plain(Pair p, int x) {
  if (cnd() and case [0, int a11] = p and (x = side())) {
    x = a11;
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:46: warning: an assignment within an 'if' condition is bug-prone [bugprone-assignment-in-if-condition]

void assignment_in_handler_is_not_in_the_condition(Pair p, int x) {
  if (case [0, int a6] or [int a6, 0] = p and cnd()) {
    x = a6;
  }
}

void comparison_in_rest_expanded(Pair p, int x) {
  if (case [0, int a7] or [int a7, 0] = p and x == side()) {
    x = a7;
  }
}

void comparison_in_rest_plain(Pair p, int x) {
  if (case [0, int a8] = p and x == side()) {
    x = a8;
  }
}

void assignment_in_lambda_of_rest_expanded(Pair p, int x) {
  if (case [0, int a9] or [int a9, 0] = p and [&] { return x = side(); }()) {
    x = a9;
  }
}

void assignment_in_lambda_of_rest_plain(Pair p, int x) {
  if (case [0, int a10] = p and [&] { return x = side(); }()) {
    x = a10;
  }
}
