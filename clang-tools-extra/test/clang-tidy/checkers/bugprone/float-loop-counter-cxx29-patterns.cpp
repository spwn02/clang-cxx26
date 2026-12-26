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
