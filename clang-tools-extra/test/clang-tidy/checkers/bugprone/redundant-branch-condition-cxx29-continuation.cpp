// RUN: %check_clang_tidy -std=c++29 %s bugprone-redundant-branch-condition %t

// The rest of the condition after the `and` of a case condition (C++29) is in
// the instantiations of the case condition when the pattern selects between
// alternatives (an or-pattern): the condition of the if statement holds the
// case condition alone. The check looks at the rest of the condition where it
// looks at the operands of the `&&` of the plain form, for the outer and for
// the inner statement.

struct Pair {
  int first;
  int second;
};

bool cnd();
void sink(int);

void flag_in_the_rest_of_the_outer_condition_plain(Pair p, bool flag) {
  if (case [0, int a1] = p and flag) {
    if (flag) {
      sink(a1);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [0, int a1] = p and flag) {
// CHECK-FIXES-NOT: if (flag)
// CHECK-FIXES: sink(a1);

void flag_in_the_rest_of_the_outer_condition_expanded(Pair p, bool flag) {
  if (case [0, int a2] or [int a2, 0] = p and flag) {
    if (flag) {
      sink(a2);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [0, int a2] or [int a2, 0] = p and flag) {
// CHECK-FIXES-NOT: if (flag)
// CHECK-FIXES: sink(a2);

void flag_changed_in_the_rest_of_the_outer_condition_expanded(Pair p, bool flag) {
  if (case [0, int a3] or [int a3, 0] = p and (flag = cnd())) {
    if (flag) {
      sink(a3);
    }
  }
}

void flag_changed_between_the_conditions_expanded(Pair p, bool flag) {
  if (case [0, int a4] or [int a4, 0] = p and flag) {
    flag = cnd();
    if (flag) {
      sink(a4);
    }
  }
}

void flag_in_the_rest_of_the_inner_condition_plain(Pair p, bool flag) {
  if (flag) {
    if (case [0, int a5] = p and flag) {
      sink(a5);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [0, int a5] = p ) {

// The statement holds the case condition alone: the operand that is redundant
// is in the instantiations of the condition, and the fix that removes it from
// the text would edit what the statement does not map to. The check reports the
// condition and does not fix it.

void flag_in_the_rest_of_the_inner_condition_expanded(Pair p, bool flag) {
  if (flag) {
    if (case [0, int a6] or [int a6, 0] = p and flag) {
      sink(a6);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [0, int a6] or [int a6, 0] = p and flag) {
// CHECK-FIXES-NEXT: sink(a6);

void flag_in_the_rest_of_both_conditions_expanded(Pair p, bool flag) {
  if (case [0, int a7] or [int a7, 0] = p and flag) {
    if (case [1, int a8] or [int a8, 1] = p and flag) {
      sink(a8);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [1, int a8] or [int a8, 1] = p and flag) {
// CHECK-FIXES-NEXT: sink(a8);

void flag_in_the_rest_of_the_inner_condition_with_an_else_expanded(Pair p, bool flag) {
  if (flag) {
    if (case [0, int a9] or [int a9, 0] = p and flag) {
      sink(a9);
    } else {
      sink(2);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [0, int a9] or [int a9, 0] = p and flag) {
// CHECK-FIXES-NEXT: sink(a9);

void flag_in_the_rest_of_the_inner_condition_changed_before_expanded(Pair p, bool flag) {
  if (flag) {
    flag = cnd();
    if (case [0, int a10] or [int a10, 0] = p and flag) {
      sink(a10);
    }
  }
}

void unrelated_flag_in_the_rest_of_the_inner_condition_expanded(Pair p, bool flag, bool other) {
  if (flag) {
    if (case [0, int a11] or [int a11, 0] = p and other) {
      sink(a11);
    }
  }
}

void flag_in_a_disjunction_of_the_inner_condition_expanded(Pair p, bool flag) {
  if (flag) {
    if (case [0, int a12] or [int a12, 0] = p and (flag || cnd())) {
      sink(a12);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
// CHECK-FIXES: if (case [0, int a12] or [int a12, 0] = p and (flag || cnd())) {
// CHECK-FIXES-NEXT: sink(a12);

// A second case condition in the rest of the condition has a rest of its own,
// in each of its alternatives. The assignment to the flag is in the rest of the
// last case condition, as an expression in parentheses: the statement changes
// the flag before the inner one tests it, whichever case condition has
// alternatives.

void flag_changed_after_two_expanded_case_conditions(Pair p, bool flag, Pair r) {
  if (case [0, int v1] or [int v1, 0] = p and flag and case [0, int w1] or [int w1, 0] = r and (flag = false)) {
    if (flag) {
      sink(v1 + w1);
    }
  }
}

void flag_changed_after_an_expanded_and_a_plain_case_condition(Pair p, bool flag, Pair r) {
  if (case [0, int v2] or [int v2, 0] = p and flag and case [0, int w2] = r and (flag = false)) {
    if (flag) {
      sink(v2 + w2);
    }
  }
}

void flag_changed_after_a_plain_and_an_expanded_case_condition(Pair p, bool flag, Pair r) {
  if (case [0, int v3] = p and flag and case [0, int w3] or [int w3, 0] = r and (flag = false)) {
    if (flag) {
      sink(v3 + w3);
    }
  }
}

void flag_changed_after_two_plain_case_conditions(Pair p, bool flag, Pair r) {
  if (case [0, int v4] = p and flag and case [0, int w4] = r and (flag = false)) {
    if (flag) {
      sink(v4 + w4);
    }
  }
}

void flag_changed_after_three_expanded_case_conditions(Pair p, bool flag, Pair r, Pair s) {
  if (case [0, int v5] or [int v5, 0] = p and flag and case [0, int w5] or [int w5, 0] = r and
      case [0, int x5] or [int x5, 0] = s and (flag = false)) {
    if (flag) {
      sink(v5 + w5 + x5);
    }
  }
}

void flag_changed_with_a_compound_assignment_after_two_expanded_case_conditions(Pair p, bool flag, Pair r) {
  if (case [0, int v6] or [int v6, 0] = p and flag and case [0, int w6] or [int w6, 0] = r and (flag |= cnd())) {
    if (flag) {
      sink(v6 + w6);
    }
  }
}

// The flag is not changed: both case conditions leave it as it was.

void flag_not_changed_after_two_expanded_case_conditions(Pair p, bool flag, Pair r) {
  if (case [0, int v7] or [int v7, 0] = p and flag and case [0, int w7] or [int w7, 0] = r and cnd()) {
    if (flag) {
      sink(v7 + w7);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]

void flag_not_changed_after_an_expanded_and_a_plain_case_condition(Pair p, bool flag, Pair r) {
  if (case [0, int v8] or [int v8, 0] = p and flag and case [0, int w8] = r and cnd()) {
    if (flag) {
      sink(v8 + w8);
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]
