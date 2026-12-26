// RUN: %check_clang_tidy -std=c++29 %s bugprone-suspicious-string-compare %t

// The rest of the condition of an if, while or for statement whose case
// condition selects between alternatives (an or-pattern) is in the
// instantiations of the case condition, and the statement holds the case
// condition alone. A string comparison whose result is not compared in the rest
// of the condition is as suspicious as it is in the plain form, where the rest
// is the right operand of an '&&'.

struct Pair {
  int first;
  int second;
};

int strcmp(const char *, const char *);
void sink(int);

void if_expanded(Pair p) {
  if (case [0, int a1] or [int a1, 0] = p and strcmp("a", "b")) {
    sink(a1);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:47: warning: function 'strcmp' is called without explicitly comparing result [bugprone-suspicious-string-compare]
// CHECK-FIXES: {{^}}  if (case [0, int a1] or [int a1, 0] = p and strcmp("a", "b") != 0) {

void if_plain(Pair p) {
  if (case [0, int a2] = p and strcmp("a", "b")) {
    sink(a2);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:32: warning: function 'strcmp' is called without explicitly comparing result [bugprone-suspicious-string-compare]
// CHECK-FIXES: {{^}}  if (case [0, int a2] = p and strcmp("a", "b") != 0) {

void while_expanded(Pair p) {
  while (case [0, int a3] or [int a3, 0] = p and strcmp("a", "b")) {
    sink(a3);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:50: warning: function 'strcmp' is called without explicitly comparing result [bugprone-suspicious-string-compare]
// CHECK-FIXES: {{^}}  while (case [0, int a3] or [int a3, 0] = p and strcmp("a", "b") != 0) {

void while_plain(Pair p) {
  while (case [0, int a4] = p and strcmp("a", "b")) {
    sink(a4);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:35: warning: function 'strcmp' is called without explicitly comparing result [bugprone-suspicious-string-compare]
// CHECK-FIXES: {{^}}  while (case [0, int a4] = p and strcmp("a", "b") != 0) {

void for_expanded(Pair p) {
  for (int i = 0; case [0, int a5] or [int a5, 0] = p and strcmp("a", "b"); ++i) {
    sink(a5);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:59: warning: function 'strcmp' is called without explicitly comparing result [bugprone-suspicious-string-compare]
// CHECK-FIXES: {{^}}  for (int i = 0; case [0, int a5] or [int a5, 0] = p and strcmp("a", "b") != 0; ++i) {

void for_plain(Pair p) {
  for (int i = 0; case [0, int a6] = p and strcmp("a", "b"); ++i) {
    sink(a6);
  }
}
// CHECK-MESSAGES: :[[@LINE-4]]:44: warning: function 'strcmp' is called without explicitly comparing result [bugprone-suspicious-string-compare]
// CHECK-FIXES: {{^}}  for (int i = 0; case [0, int a6] = p and strcmp("a", "b") != 0; ++i) {

void compared_expanded(Pair p) {
  if (case [0, int a7] or [int a7, 0] = p and strcmp("a", "b") == 0) {
    sink(a7);
  }
}

void compared_plain(Pair p) {
  if (case [0, int a8] = p and strcmp("a", "b") == 0) {
    sink(a8);
  }
}

void logical_not_expanded(Pair p) {
  if (case [0, int a9] or [int a9, 0] = p and !strcmp("a", "b")) {
    sink(a9);
  }
}

void logical_not_plain(Pair p) {
  if (case [0, int a10] = p and !strcmp("a", "b")) {
    sink(a10);
  }
}
