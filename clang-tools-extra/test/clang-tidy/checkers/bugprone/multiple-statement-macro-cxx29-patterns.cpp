// RUN: %check_clang_tidy -std=c++29 %s bugprone-multiple-statement-macro %t

// The statement an if, while or for statement whose case condition selects
// between alternatives (an or-pattern) controls is not the then-statement or the
// body the statement holds (an empty compound statement): the check looks at the
// handler that is in the instantiations of the condition, and at the statement
// that follows the statement it is in.

struct Pair {
  int first;
  int second;
};

void f();
void g();
int next;

#define TWO f(); g()

void if_handler(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v)
    TWO;
  next++;
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: multiple statement macro used without braces; some statements will be unconditionally executed [bugprone-multiple-statement-macro]

void while_handler(Pair v) {
  while (case [0, int a2] or [int a2, 0] = v)
    TWO;
  next++;
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: multiple statement macro used without braces; some statements will be unconditionally executed [bugprone-multiple-statement-macro]

void for_handler(Pair v) {
  for (int i = 0; case [0, int a3] or [int a3, 0] = v; ++i)
    TWO;
  next++;
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: multiple statement macro used without braces; some statements will be unconditionally executed [bugprone-multiple-statement-macro]

void plain_handler(Pair v) {
  if (case [0, int a4] = v)
    TWO;
  next++;
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: multiple statement macro used without braces; some statements will be unconditionally executed [bugprone-multiple-statement-macro]

void braced_handler(Pair v) {
  if (case [0, int a5] or [int a5, 0] = v) {
    TWO;
  }
  next++;
}

void nested_if_handler(Pair v) {
  if (case [0, int a6] or [int a6, 0] = v)
    if (next)
      TWO;
  next++;
}
// CHECK-MESSAGES: :[[@LINE-3]]:7: warning: multiple statement macro used without braces; some statements will be unconditionally executed [bugprone-multiple-statement-macro]
