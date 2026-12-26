// RUN: %check_clang_tidy -std=c++29 %s readability-redundant-control-flow %t

// The body of a while or for statement whose case condition selects between
// alternatives (an or-pattern) is not the body the statement holds (an empty
// compound statement): the check looks at the handler that is in the
// instantiations of the condition.

struct Pair {
  int first;
  int second;
};

void side();

void while_continue(Pair v) {
  while (case [0, int a1] or [int a1, 0] = v) {
    side();
    continue;
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: redundant continue statement at the end of loop statement [readability-redundant-control-flow]

void for_continue(Pair v) {
  for (int i = 0; case [0, int a2] or [int a2, 0] = v; ++i) {
    side();
    continue;
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: redundant continue statement at the end of loop statement [readability-redundant-control-flow]

void plain_continue(Pair v) {
  while (case [0, int a3] = v) {
    side();
    continue;
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: redundant continue statement at the end of loop statement [readability-redundant-control-flow]

void not_at_the_end(Pair v) {
  while (case [0, int a4] or [int a4, 0] = v) {
    continue;
    side();
  }
}

void labelled_outer(Pair v) {
  outer:
  while (case [0, int a5] or [int a5, 0] = v) {
    while (case [0, int a6] or [int a6, 0] = v) {
      side();
      continue outer;
    }
  }
}

void nested_in_handler(Pair v) {
  while (case [0, int a7] or [int a7, 0] = v) {
    for (int i = 0; i < 3; ++i) {
      side();
      continue;
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:7: warning: redundant continue statement at the end of loop statement [readability-redundant-control-flow]
