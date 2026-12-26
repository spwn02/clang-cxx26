// RUN: %check_clang_tidy -std=c++29 %s bugprone-sizeof-expression %t

// The rest of the condition of a while or for statement whose case condition
// selects between alternatives (an or-pattern) is in the instantiations of the
// case condition, and the statement holds the case condition alone. A sizeof in
// the rest of the condition of a loop is as suspicious as it is in the plain
// form, where the rest is the right operand of an '&&'.

struct Pair {
  int first;
  int second;
};

void sink(int);

void while_expanded(Pair p) {
  int arr[4];
  while (case [0, int a1] or [int a1, 0] = p and sizeof(arr) < 3) {
    sink(a1);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:50: warning: suspicious usage of 'sizeof' in the loop [bugprone-sizeof-expression]

void while_plain(Pair p) {
  int arr[4];
  while (case [0, int a2] = p and sizeof(arr) < 3) {
    sink(a2);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:35: warning: suspicious usage of 'sizeof' in the loop [bugprone-sizeof-expression]

void for_expanded(Pair p) {
  int arr[4];
  for (int i = 0; case [0, int a3] or [int a3, 0] = p and sizeof(arr) < 3; ++i) {
    sink(a3);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:59: warning: suspicious usage of 'sizeof' in the loop [bugprone-sizeof-expression]

void for_plain(Pair p) {
  int arr[4];
  for (int i = 0; case [0, int a4] = p and sizeof(arr) < 3; ++i) {
    sink(a4);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:44: warning: suspicious usage of 'sizeof' in the loop [bugprone-sizeof-expression]

void sizeof_in_handler_expanded(Pair p) {
  int arr[4];
  while (case [0, int a5] or [int a5, 0] = p) {
    sink(sizeof(arr));
  }
}

void sizeof_in_handler_plain(Pair p) {
  int arr[4];
  while (case [0, int a6] = p) {
    sink(sizeof(arr));
  }
}

void no_sizeof_in_rest_expanded(Pair p, int n) {
  while (case [0, int a7] or [int a7, 0] = p and n < 3) {
    sink(a7);
  }
}
