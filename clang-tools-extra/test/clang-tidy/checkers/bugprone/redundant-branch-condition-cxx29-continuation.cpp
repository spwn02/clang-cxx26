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
