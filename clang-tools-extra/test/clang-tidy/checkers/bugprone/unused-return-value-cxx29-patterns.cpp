// RUN: %check_clang_tidy -std=c++29 %s bugprone-unused-return-value %t -- \
// RUN:   --config="{CheckOptions: {bugprone-unused-return-value.CheckedFunctions: '::ret'}}" -- -fexceptions

// The statement an if, while or for statement whose case condition selects
// between alternatives (an or-pattern) controls, and the increment of such a for
// statement, are in the instantiations of the condition: the statement holds an
// empty compound statement where the handler was written, and no increment.

struct Pair {
  int first;
  int second;
};

[[nodiscard]] int ret();
int use(int);

void if_handler(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v)
    ret();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void else_handler(Pair v) {
  if (case [0, int a2] or [int a2, 0] = v)
    use(a2);
  else
    ret();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void while_handler(Pair v) {
  while (case [0, int a3] or [int a3, 0] = v)
    ret();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void for_handler(Pair v) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = v; ++i)
    ret();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void for_increment(Pair v) {
  for (int i = 0; case [0, int a5] or [int a5, 0] = v; ret()) {
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:56: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void plain_for_increment(Pair v) {
  for (int i = 0; case [0, int a6] = v; ret()) {
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:41: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void braced_handler(Pair v) {
  if (case [0, int a7] or [int a7, 0] = v) {
    ret();
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: the value returned by this function should not be disregarded; neglecting it may lead to errors [bugprone-unused-return-value]

void used_value(Pair v) {
  if (case [0, int a8] or [int a8, 0] = v)
    use(ret());
}
