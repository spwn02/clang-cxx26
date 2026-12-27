// RUN: %check_clang_tidy -std=c++29 %s altera-id-dependent-backward-branch %t

// The loops whose condition holds a case condition (C++29): the rest of the
// condition after the `and`, the part that decides how often the loop runs
// besides the pattern, is in the instantiations of the case condition when the
// pattern selects between alternatives (an or-pattern), and not in the
// condition of the statement. The check looks at it there, as it looks at the
// operands of the `&&` of the plain form.

struct Pair {
  int first;
  int second;
};

// The result is converted to the type of the variable that holds it, as the
// result of the function of OpenCL is (the check looks for the call below the
// conversion).
unsigned long get_local_id(unsigned);
void use(int);

void while_plain(Pair p) {
  int j = 0;
  while (case [0, int a1] = p and j < get_local_id(0)) {
    use(j);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:10: warning: backward branch (while loop) is ID-dependent due to ID function call and may cause performance degradation [altera-id-dependent-backward-branch]

void while_expanded(Pair p) {
  int j = 0;
  while (case [0, int a2] or [int a2, 0] = p and j < get_local_id(0)) {
    use(j);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:10: warning: backward branch (while loop) is ID-dependent due to ID function call and may cause performance degradation [altera-id-dependent-backward-branch]

void for_plain(Pair p) {
  for (int i = 0; case [0, int a3] = p and i < get_local_id(0); i++) {
    use(i);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:19: warning: backward branch (for loop) is ID-dependent due to ID function call and may cause performance degradation [altera-id-dependent-backward-branch]

void for_expanded(Pair p) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = p and i < get_local_id(0); i++) {
    use(i);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:19: warning: backward branch (for loop) is ID-dependent due to ID function call and may cause performance degradation [altera-id-dependent-backward-branch]

void while_with_an_id_variable_expanded(Pair p) {
  int limit = get_local_id(0);
  int j = 0;
  while (case [0, int a5] or [int a5, 0] = p and j < limit) {
    use(j);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:10: warning: backward branch (while loop) is ID-dependent due to variable reference to 'limit' and may cause performance degradation [altera-id-dependent-backward-branch]
// CHECK-MESSAGES: :[[@LINE-7]]:3: note: assignment of ID-dependent variable limit

void for_with_an_id_variable_expanded(Pair p) {
  int limit = get_local_id(0);
  for (int i = 0; case [0, int a6] or [int a6, 0] = p and i < limit; i++) {
    use(i);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:19: warning: backward branch (for loop) is ID-dependent due to variable reference to 'limit' and may cause performance degradation [altera-id-dependent-backward-branch]
// CHECK-MESSAGES: :[[@LINE-6]]:3: note: assignment of ID-dependent variable limit

void while_with_a_variable_made_dependent_in_the_handler_expanded(Pair p) {
  int limit = 0;
  int j = 0;
  while (case [0, int a7] or [int a7, 0] = p and j < limit) {
    limit = get_local_id(0);
    use(j);
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:10: warning: backward branch (while loop) is ID-dependent due to variable reference to 'limit' and may cause performance degradation [altera-id-dependent-backward-branch]
// CHECK-MESSAGES: :[[@LINE-8]]:3: note: assignment of ID-dependent variable limit

void while_not_dependent_on_an_id_expanded(Pair p, int n) {
  int j = 0;
  while (case [0, int a8] or [int a8, 0] = p and j < n) {
    use(j);
  }
}

void for_not_dependent_on_an_id_expanded(Pair p, int n) {
  for (int i = 0; case [0, int a9] or [int a9, 0] = p and i < n; i++) {
    use(i);
  }
}
