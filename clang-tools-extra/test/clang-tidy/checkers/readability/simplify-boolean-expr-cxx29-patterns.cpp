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
