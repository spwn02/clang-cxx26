// RUN: %check_clang_tidy -std=c++29 %s bugprone-infinite-loop %t -- -- -fexceptions

// The handler, the rest of the condition and the increment of a loop whose case
// condition selects between alternatives (an or-pattern) are in the
// instantiations of the case condition: the loop holds the case condition
// alone, an empty compound statement as its body and no increment. The check
// gives the loops the result it gives the loops with the plain condition.

struct Pair {
  int first;
  int second;
};

void sink(int);
bool cnd();
[[noreturn]] void die();
int side();

void return_in_handler_expanded(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a1] or [int a1, 0] = p) {
    return;
  }
}

void return_in_handler_plain(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a2] = p) {
    return;
  }
}

void break_in_handler_expanded(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a3] or [int a3, 0] = p) {
    break;
  }
}

void throw_in_handler_expanded(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a4] or [int a4, 0] = p) {
    throw 1;
  }
}

void goto_in_handler_expanded(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a5] or [int a5, 0] = p) {
    goto end;
  }
end:;
}

void noreturn_call_in_handler_expanded(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a6] or [int a6, 0] = p) {
    die();
  }
}

void for_updates_in_handler_expanded(Pair p) {
  int i = 0;
  for (; i < 10 and case [0, int a7] or [int a7, 0] = p;) {
    ++i;
  }
}

void for_updates_in_handler_plain(Pair p) {
  int i = 0;
  for (; i < 10 and case [0, int a8] = p;) {
    ++i;
  }
}

void call_in_rest_expanded(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a9] or [int a9, 0] = p and cnd()) {
    sink(a9);
  }
}

void call_in_rest_plain(Pair p) {
  int i = 0;
  while (i < 10 and case [0, int a10] = p and cnd()) {
    sink(a10);
  }
}

void variable_only_in_rest_expanded(Pair p) {
  int i = 0;
  while (case [0, int a11] or [int a11, 0] = p and i < 10) {
    sink(a11);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:3: warning: this loop is infinite; none of its condition variables (i) are updated in the loop body [bugprone-infinite-loop]

void variable_only_in_rest_plain(Pair p) {
  int i = 0;
  while (case [0, int a12] = p and i < 10) {
    sink(a12);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:3: warning: this loop is infinite; none of its condition variables (i) are updated in the loop body [bugprone-infinite-loop]

void for_variable_only_in_rest_expanded(Pair p) {
  for (int i = 0; case [0, int a13] or [int a13, 0] = p and i < 10;) {
    sink(a13);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:3: warning: this loop is infinite; none of its condition variables (i) are updated in the loop body [bugprone-infinite-loop]

void for_variable_only_in_rest_plain(Pair p) {
  for (int i = 0; case [0, int a14] = p and i < 10;) {
    sink(a14);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:3: warning: this loop is infinite; none of its condition variables (i) are updated in the loop body [bugprone-infinite-loop]

void updated_in_handler_expanded(Pair p) {
  int i = 0;
  while (case [0, int a15] or [int a15, 0] = p and i < 10) {
    ++i;
  }
}

void updated_in_handler_plain(Pair p) {
  int i = 0;
  while (case [0, int a16] = p and i < 10) {
    ++i;
  }
}

void updated_in_increment_expanded(Pair p) {
  for (int i = 0; case [0, int a17] or [int a17, 0] = p and i < 10; ++i) {
    sink(a17);
  }
}

void updated_in_increment_plain(Pair p) {
  for (int i = 0; case [0, int a18] = p and i < 10; ++i) {
    sink(a18);
  }
}

void updated_in_rest_expanded(Pair p) {
  int i = 0;
  while (case [0, int a19] or [int a19, 0] = p and i++ < 10) {
    sink(a19);
  }
}

void updated_in_rest_plain(Pair p) {
  int i = 0;
  while (case [0, int a20] = p and i++ < 10) {
    sink(a20);
  }
}

void call_updates_in_rest_expanded(Pair p) {
  int i = 0;
  while (case [0, int a21] or [int a21, 0] = p and i < side()) {
    sink(a21);
  }
}

void updated_in_nested_loop_expanded(Pair p) {
  int i = 0;
  while (case [0, int a22] or [int a22, 0] = p and i < 10) {
    for (;;) {
      ++i;
      break;
    }
  }
}
