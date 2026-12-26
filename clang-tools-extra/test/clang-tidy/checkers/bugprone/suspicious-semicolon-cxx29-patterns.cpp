// RUN: %check_clang_tidy -std=c++29 %s bugprone-suspicious-semicolon %t

// The empty handler of an if, while or for statement whose case condition
// selects between alternatives (an or-pattern) is not the then-statement or the
// body the statement holds (an empty compound statement): the check looks at the
// handler that is in the instantiations of the condition.

struct Pair {
  int first;
  int second;
};

void use(int);

void if_semicolon(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v);
    use(1);
}
// CHECK-MESSAGES: :[[@LINE-3]]:43: warning: potentially unintended semicolon [bugprone-suspicious-semicolon]

void if_with_else(Pair v) {
  if (case [0, int a2] or [int a2, 0] = v);
  else
    use(1);
}

void while_semicolon(Pair v) {
  while (case [0, int a3] or [int a3, 0] = v);
    use(1);
}
// CHECK-MESSAGES: :[[@LINE-3]]:46: warning: potentially unintended semicolon [bugprone-suspicious-semicolon]

void for_semicolon(Pair v) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = v; ++i);
    use(1);
}
// CHECK-MESSAGES: :[[@LINE-3]]:60: warning: potentially unintended semicolon [bugprone-suspicious-semicolon]

void plain_semicolon(Pair v) {
  if (case [0, int a5] = v);
    use(1);
}
// CHECK-MESSAGES: :[[@LINE-3]]:28: warning: potentially unintended semicolon [bugprone-suspicious-semicolon]

void intended_empty_loop(Pair v) {
  while (case [0, int a6] or [int a6, 0] = v);
  use(1);
}

void handler_with_statement(Pair v) {
  if (case [0, int a7] or [int a7, 0] = v)
    use(a7);
  use(1);
}
