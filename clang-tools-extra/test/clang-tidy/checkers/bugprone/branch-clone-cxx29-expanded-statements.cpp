// RUN: %check_clang_tidy -std=c++29 %s bugprone-branch-clone %t -- -- -fno-delayed-template-parsing

// Two statements that hold a case condition whose pattern selects between
// alternatives (an or-pattern) (C++29) look alike when the part of them that
// tells them apart is in the instantiations of the condition: the statement
// holds the case condition and an empty compound statement where the handler
// was written, and the rest of the condition after the `and` and the increment
// of a for statement are in the instantiations too. The check compares them
// there (see branch-clone-cxx29-patterns.cpp for the handler of the statement
// that the check examines).

struct Pair {
  int first;
  int second;
};

bool cnd();
int func();
void sink(int);

void if_handlers_differ(Pair p, bool b) {
  if (b) {
    if (case [0, int a1] or [int a1, 0] = p) {
      sink(1);
    }
  } else {
    if (case [0, int a1] or [int a1, 0] = p) {
      sink(2);
    }
  }
}

void if_handlers_equal(Pair p, bool b) {
  if (b) {
    if (case [0, int a2] or [int a2, 0] = p) {
      sink(1);
    }
  } else {
    // CHECK-MESSAGES: :[[@LINE-5]]:3: warning: if with identical then and else branches [bugprone-branch-clone]
    // CHECK-MESSAGES: :[[@LINE-2]]:5: note: else branch starts here
    if (case [0, int a2] or [int a2, 0] = p) {
      sink(1);
    }
  }
}

void while_handlers_differ(Pair p, bool b) {
  if (b) {
    while (case [0, int a3] or [int a3, 0] = p) {
      sink(1);
    }
  } else {
    while (case [0, int a3] or [int a3, 0] = p) {
      sink(2);
    }
  }
}

void while_handlers_equal(Pair p, bool b) {
  if (b) {
    while (case [0, int a4] or [int a4, 0] = p) {
      sink(1);
    }
  } else {
    // CHECK-MESSAGES: :[[@LINE-5]]:3: warning: if with identical then and else branches [bugprone-branch-clone]
    // CHECK-MESSAGES: :[[@LINE-2]]:5: note: else branch starts here
    while (case [0, int a4] or [int a4, 0] = p) {
      sink(1);
    }
  }
}

void while_bodies_decrement_and_increment(Pair p, int i, bool b) {
  if (b) {
    while (case [0, int a5] or [int a5, 0] = p) {
      i--;
    }
  } else {
    while (case [0, int a5] or [int a5, 0] = p) {
      i++;
    }
  }
}

void for_handlers_differ(Pair p, bool b) {
  if (b) {
    for (; case [0, int a6] or [int a6, 0] = p;) {
      sink(1);
    }
  } else {
    for (; case [0, int a6] or [int a6, 0] = p;) {
      sink(2);
    }
  }
}

void for_increments_differ(Pair p, bool b) {
  if (b) {
    for (; case [0, int a7] or [int a7, 0] = p; sink(1)) {
    }
  } else {
    for (; case [0, int a7] or [int a7, 0] = p; sink(2)) {
    }
  }
}

void statements_after_a_common_statement_differ(Pair p, bool b) {
  if (b) {
    sink(0);
    if (case [0, int a8] or [int a8, 0] = p) {
      sink(1);
    }
  } else {
    sink(0);
    if (case [0, int a8] or [int a8, 0] = p) {
      sink(2);
    }
  }
}

void rest_of_the_condition_differs(Pair p, bool b) {
  if (b) {
    if (case [0, int a9] or [int a9, 0] = p and cnd()) {
      sink(1);
    }
  } else {
    if (case [0, int a9] or [int a9, 0] = p and func() > 0) {
      sink(1);
    }
  }
}

void rest_of_the_condition_equal(Pair p, bool b) {
  if (b) {
    if (case [0, int a10] or [int a10, 0] = p and cnd()) {
      sink(1);
    }
  } else {
    // CHECK-MESSAGES: :[[@LINE-5]]:3: warning: if with identical then and else branches [bugprone-branch-clone]
    // CHECK-MESSAGES: :[[@LINE-2]]:5: note: else branch starts here
    if (case [0, int a10] or [int a10, 0] = p and cnd()) {
      sink(1);
    }
  }
}

void else_handlers_differ(Pair p, bool b) {
  if (b) {
    if (case [0, int a11] or [int a11, 0] = p) {
      sink(1);
    } else {
      sink(3);
    }
  } else {
    if (case [0, int a11] or [int a11, 0] = p) {
      sink(1);
    } else {
      sink(4);
    }
  }
}

void switch_cases_differ(Pair p) {
  switch (func()) {
  case 1:
    if (case [0, int a12] or [int a12, 0] = p) {
      sink(1);
    }
    break;
  case 2:
    if (case [0, int a12] or [int a12, 0] = p) {
      sink(2);
    }
    break;
  }
}

void switch_cases_equal(Pair p) {
  switch (func()) {
  case 1:
    if (case [0, int a13] or [int a13, 0] = p) {
      sink(1);
    }
    break;
  case 2:
    // CHECK-MESSAGES: :[[@LINE-6]]:3: warning: switch has 2 consecutive identical branches [bugprone-branch-clone]
    if (case [0, int a13] or [int a13, 0] = p) {
      sink(1);
    }
    break;
  }
}

void plain_handlers_differ(Pair p, bool b) {
  if (b) {
    if (case [0, int a14] = p) {
      sink(1);
    }
  } else {
    if (case [0, int a14] = p) {
      sink(2);
    }
  }
}
