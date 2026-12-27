// RUN: %check_clang_tidy -std=c++29 %s readability-simplify-boolean-expr %t

// A case condition (C++29) is a condition and not an expression: it cannot be
// returned or assigned, and an if statement whose condition has one, alone or
// as an operand of '&&', is not simplified into a return statement or an
// assignment of its condition. The expanded form (an or-pattern) holds an empty
// compound statement as its then-statement and was never simplified; the plain
// form was, with a fix-it that does not compile.

struct Pair {
  int first;
  int second;
};

bool cnd();

bool if_else_return_plain(Pair p) {
  if (case [0, int a1] = p) {
    return true;
  } else {
    return false;
  }
}

bool if_else_return_expanded(Pair p) {
  if (case [0, int a2] or [int a2, 0] = p) {
    return true;
  } else {
    return false;
  }
}

bool if_else_return_false_true_plain(Pair p) {
  if (case [0, int a3] = p) {
    return false;
  } else {
    return true;
  }
}

bool if_else_return_and_plain(Pair p) {
  if (case [0, int a4] = p and cnd()) {
    return true;
  } else {
    return false;
  }
}

bool if_else_return_and_expanded(Pair p) {
  if (case [0, int a5] or [int a5, 0] = p and cnd()) {
    return true;
  } else {
    return false;
  }
}

bool if_else_return_prefix_plain(Pair p) {
  if (cnd() and case [0, int a6] = p) {
    return true;
  } else {
    return false;
  }
}

bool if_else_return_prefix_expanded(Pair p) {
  if (cnd() and case [0, int a7] or [int a7, 0] = p) {
    return true;
  } else {
    return false;
  }
}

bool if_return_plain(Pair p) {
  if (case [0, int a8] = p)
    return true;
  return false;
}

bool if_return_expanded(Pair p) {
  if (case [0, int a9] or [int a9, 0] = p)
    return true;
  return false;
}

bool if_return_and_plain(Pair p) {
  if (case [0, int a10] = p and cnd())
    return true;
  return false;
}

bool if_return_prefix_plain(Pair p) {
  if (cnd() and case [0, int a11] = p)
    return true;
  return false;
}

bool label_return_plain(Pair p) {
label:
  if (case [0, int a12] = p)
    return true;
  return false;
}

bool switch_case_return_plain(Pair p, int n) {
  switch (n) {
  case 1:
    if (case [0, int a13] = p)
      return true;
    return false;
  }
  return false;
}

void assignment_plain(Pair p, bool &b) {
  if (case [0, int a14] = p) {
    b = true;
  } else {
    b = false;
  }
}

void assignment_expanded(Pair p, bool &b) {
  if (case [0, int a15] or [int a15, 0] = p) {
    b = true;
  } else {
    b = false;
  }
}

void assignment_and_plain(Pair p, bool &b) {
  if (case [0, int a16] = p and cnd()) {
    b = true;
  } else {
    b = false;
  }
}

void assignment_prefix_plain(Pair p, bool &b) {
  if (cnd() and case [0, int a17] = p) {
    b = true;
  } else {
    b = false;
  }
}

bool chained_plain(Pair p, bool x) {
  if (x) {
    return true;
  } else if (case [0, int a18] = p) {
    return true;
  } else {
    return false;
  }
}

bool still_simplified_without_a_case_condition(bool x) {
  if (x) {
    return true;
  } else {
    return false;
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:12: warning: redundant boolean literal in conditional return statement [readability-simplify-boolean-expr]
// CHECK-FIXES: {{^}}  return x;

bool still_simplified_beside_a_case_condition(Pair p, bool x) {
  if (case [0, int a19] = p) {
    if (x) {
      return true;
    } else {
      return false;
    }
  }
  return false;
}
// CHECK-MESSAGES: :[[@LINE-7]]:14: warning: redundant boolean literal in conditional return statement [readability-simplify-boolean-expr]
// CHECK-FIXES: {{^}}    return x;

// A literal operand that replaces the whole of the operator (`x && false` is
// `false`, `x || true` is `true`) drops the other operand. A case condition in
// it declares the variables the handler uses: the replacement would leave them
// undeclared, and the check leaves such an operator alone. The operand a
// literal leaves in place (`x && true` is `x`) is not dropped. In the expanded
// form (an or-pattern) the rest of the condition is not the operand of an
// operator the statement holds: the operator of the rest is what the check
// simplifies, and the case condition stays.

void sink(int);

void and_false_plain(Pair p) {
  if (case [0, int a20] = p and cnd() and false) {
    sink(a20);
  }
}

void and_false_expanded(Pair p) {
  if (case [0, int a21] or [int a21, 0] = p and cnd() and false) {
    sink(a21);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:59: warning: redundant boolean literal supplied to boolean operator [readability-simplify-boolean-expr]
// CHECK-FIXES: if (case [0, int a21] or [int a21, 0] = p and false) {

void and_false_after_a_case_condition_in_a_while_expanded(Pair p) {
  while (case [0, int a22] or [int a22, 0] = p and cnd() and false) {
    sink(a22);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:62: warning: redundant boolean literal supplied to boolean operator [readability-simplify-boolean-expr]
// CHECK-FIXES: while (case [0, int a22] or [int a22, 0] = p and false) {

void and_false_after_a_case_condition_in_a_while_plain(Pair p) {
  while (case [0, int a23] = p and false) {
    sink(a23);
  }
}

void and_false_after_a_case_condition_in_a_for_plain(Pair p) {
  for (; case [0, int a24] = p and false;) {
    sink(a24);
  }
}

void false_before_a_case_condition_plain(Pair p) {
  if (false and case [0, int a25] = p) {
    sink(a25);
  }
}

void and_true_plain(Pair p) {
  if (case [0, int a26] = p and cnd() and true) {
    sink(a26);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:43: warning: redundant boolean literal supplied to boolean operator [readability-simplify-boolean-expr]
// CHECK-FIXES: if (case [0, int a26] = p and cnd()) {

void and_true_expanded(Pair p) {
  if (case [0, int a27] or [int a27, 0] = p and cnd() and true) {
    sink(a27);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:59: warning: redundant boolean literal supplied to boolean operator [readability-simplify-boolean-expr]
// CHECK-FIXES: if (case [0, int a27] or [int a27, 0] = p and cnd()) {

void false_dropping_an_operand_without_a_case_condition(Pair p) {
  if (case [0, int a28] = p and (cnd() and false)) {
    sink(a28);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:44: warning: redundant boolean literal supplied to boolean operator [readability-simplify-boolean-expr]
// CHECK-FIXES: if (case [0, int a28] = p and (false)) {
