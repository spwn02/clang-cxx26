// RUN: %check_clang_tidy -std=c++29 %s bugprone-bool-pointer-implicit-conversion %t

// The rest of the condition of an if statement whose case condition selects
// between alternatives (an or-pattern) is in the instantiations of the case
// condition, and the statement holds the case condition alone. A 'bool *'
// converted to 'bool' in the rest of the condition is as dubious as it is in
// the plain form, where the rest is the right operand of an '&&'.

struct Pair {
  int first;
  int second;
};

void sink(int);
bool cnd();

void bool_pointer_in_rest_expanded(Pair p, bool *b) {
  if (case [0, int a1] or [int a1, 0] = p and b) {
    sink(a1);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:47: warning: dubious check of 'bool *' against 'nullptr', did you mean to dereference it? [bugprone-bool-pointer-implicit-conversion]
// CHECK-FIXES: {{^}}  if (case [0, int a1] or [int a1, 0] = p and *b) {

void bool_pointer_in_rest_plain(Pair p, bool *b) {
  if (case [0, int a2] = p and b) {
    sink(a2);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:32: warning: dubious check of 'bool *' against 'nullptr', did you mean to dereference it? [bugprone-bool-pointer-implicit-conversion]
// CHECK-FIXES: {{^}}  if (case [0, int a2] = p and *b) {

void bool_pointer_in_second_part_expanded(Pair p, bool *b) {
  if (case [0, int a3] or [int a3, 0] = p and cnd() and b) {
    sink(a3);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:57: warning: dubious check of 'bool *' against 'nullptr', did you mean to dereference it? [bugprone-bool-pointer-implicit-conversion]
// CHECK-FIXES: {{^}}  if (case [0, int a3] or [int a3, 0] = p and cnd() and *b) {

void bool_pointer_in_second_part_plain(Pair p, bool *b) {
  if (case [0, int a4] = p and cnd() and b) {
    sink(a4);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:42: warning: dubious check of 'bool *' against 'nullptr', did you mean to dereference it? [bugprone-bool-pointer-implicit-conversion]
// CHECK-FIXES: {{^}}  if (case [0, int a4] = p and cnd() and *b) {

void dereferenced_in_handler_expanded(Pair p, bool *b) {
  if (case [0, int a5] or [int a5, 0] = p and b) {
    sink(*b);
  }
}

void dereferenced_in_handler_plain(Pair p, bool *b) {
  if (case [0, int a6] = p and b) {
    sink(*b);
  }
}

void negated_in_rest_expanded(Pair p, bool *b) {
  if (case [0, int a7] or [int a7, 0] = p and !b) {
    sink(a7);
  }
}

void negated_in_rest_plain(Pair p, bool *b) {
  if (case [0, int a8] = p and !b) {
    sink(a8);
  }
}
