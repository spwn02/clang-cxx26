// RUN: %check_clang_tidy -std=c++29 %s bugprone-redundant-branch-condition %t

// The statements of the handler of an if statement whose case condition selects
// between alternatives (an or-pattern) are in the instantiations of the
// condition: the statement holds an empty compound statement where the handler
// was written.

struct Pair {
  int first;
  int second;
};

void g();

void inner_in_handler(Pair v, bool flag) {
  if (flag) {
    if (flag)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]

void outer_flag_handler_expanded(Pair v, bool flag) {
  if (flag) {
    if (case [0, int a1] or [int a1, 0] = v) {
      if (flag)
        g();
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:7: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]

void outer_flag_handler_plain(Pair v, bool flag) {
  if (flag) {
    if (case [0, int a2] = v) {
      if (flag)
        g();
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:7: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]

void flag_changed_in_handler(Pair v, bool flag) {
  if (flag) {
    if (case [0, int a3] or [int a3, 0] = v) {
      flag = false;
      if (flag)
        g();
    }
  }
}

void case_and_flag_outer(Pair v, bool flag) {
  if (flag && case [0, int a4] or [int a4, 0] = v) {
    if (flag)
      g();
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:5: warning: redundant condition 'flag' [bugprone-redundant-branch-condition]

// A reference to the variable is taken in a handler: the variable can be changed
// through it in the rest of the function.
void reference_taken_in_handler(Pair v, bool flag) {
  if (case [0, int a5] or [int a5, 0] = v) {
    bool &alias = flag;
    alias = false;
  }
  if (flag) {
    if (flag)
      g();
  }
}

void reference_taken_in_plain_handler(Pair v, bool flag) {
  if (case [0, int a6] = v) {
    bool &alias = flag;
    alias = false;
  }
  if (flag) {
    if (flag)
      g();
  }
}
