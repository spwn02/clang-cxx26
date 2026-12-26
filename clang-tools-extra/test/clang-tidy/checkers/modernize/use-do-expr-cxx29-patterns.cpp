// RUN: %check_clang_tidy -std=c++29 %s modernize-use-do-expr %t

// The handler of an if, while or for statement whose case condition selects
// between alternatives (an or-pattern) is in the instantiations of the
// condition. The call of the lambda is the statement in the handler as it is in
// a plain handler: no 'do' expression can follow the 'if' without parentheses
// there, and its value is not used.

struct Pair {
  int first;
  int second;
};

void if_handler(Pair v, int a) {
  if (case [0, int a1] or [int a1, 0] = v)
    [&] { return a; }();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: immediately-invoked lambda can be replaced by a 'do' expression (category: simple) [modernize-use-do-expr]
// CHECK-FIXES: (void)(do { do_return a; });

void while_handler(Pair v, int a) {
  while (case [0, int a2] or [int a2, 0] = v)
    [&] { return a; }();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: immediately-invoked lambda can be replaced by a 'do' expression (category: simple) [modernize-use-do-expr]
// CHECK-FIXES: (void)(do { do_return a; });

void for_handler(Pair v, int a) {
  for (int i = 0; case [0, int a3] or [int a3, 0] = v; ++i)
    [&] { return a; }();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: immediately-invoked lambda can be replaced by a 'do' expression (category: simple) [modernize-use-do-expr]
// CHECK-FIXES: (void)(do { do_return a; });

void plain_handler(Pair v, int a) {
  if (case [0, int a4] = v)
    [&] { return a; }();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: immediately-invoked lambda can be replaced by a 'do' expression (category: simple) [modernize-use-do-expr]
// CHECK-FIXES: (void)(do { do_return a; });

void else_branch(Pair v, int a) {
  if (case [0, int a5] or [int a5, 0] = v) {
  } else
    [&] { return a; }();
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: immediately-invoked lambda can be replaced by a 'do' expression (category: simple) [modernize-use-do-expr]
// CHECK-FIXES: (void)(do { do_return a; });
