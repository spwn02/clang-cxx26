// RUN: %check_clang_tidy -std=c++29 %s bugprone-float-loop-counter %t

// The increment of a for statement whose case condition selects between
// alternatives (an or-pattern) is not the increment the statement holds (none):
// the check looks at the increment that is in the instantiations of the
// condition.

struct Pair {
  int first;
  int second;
};

Pair get(float);
void g();

void float_counter_expanded() {
  for (float f = 0.0f; case [0, int a1] or [int a1, 0] = get(f); f += 0.1f)
    g();
}
// CHECK-MESSAGES: :[[@LINE-3]]:66: warning: loop induction expression should not have floating-point type [bugprone-float-loop-counter]

void float_counter_plain() {
  for (float f = 0.0f; case [0, int a2] = get(f); f += 0.1f)
    g();
}
// CHECK-MESSAGES: :[[@LINE-3]]:51: warning: loop induction expression should not have floating-point type [bugprone-float-loop-counter]

void int_counter_expanded() {
  for (int i = 0; case [0, int a3] or [int a3, 0] = get(i); ++i)
    g();
}

// The rest of the condition after the `and` is in the instantiations of the
// case condition too, and it is the part of the condition that compares the
// counter: the check matches the counter of the increment with the counter of
// the condition there, as it does in the operands of the `&&` of the plain form.

void float_counter_in_the_rest_of_the_condition_expanded() {
  for (float f = 0.0f; case [0, int a4] or [int a4, 0] = get(0.0f) and f < 1.0f; f += 0.1f)
    g();
}
// CHECK-MESSAGES: :[[@LINE-3]]:82: warning: loop induction expression should not have floating-point type [bugprone-float-loop-counter]

void float_counter_in_the_rest_of_the_condition_plain() {
  for (float f = 0.0f; case [0, int a5] = get(0.0f) and f < 1.0f; f += 0.1f)
    g();
}
// CHECK-MESSAGES: :[[@LINE-3]]:67: warning: loop induction expression should not have floating-point type [bugprone-float-loop-counter]

void float_counter_pre_increment_expanded() {
  for (float f = 0.0f; case [0, int a6] or [int a6, 0] = get(0.0f) and f < 1.0f; ++f)
    g();
}
// CHECK-MESSAGES: :[[@LINE-3]]:82: warning: loop induction expression should not have floating-point type [bugprone-float-loop-counter]

void other_counter_in_the_rest_of_the_condition_expanded(float limit) {
  for (int i = 0; case [0, int a7] or [int a7, 0] = get(0.0f) and limit < 1.0f; ++i)
    g();
}
