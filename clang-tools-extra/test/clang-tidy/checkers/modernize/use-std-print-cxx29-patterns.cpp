// RUN: %check_clang_tidy -std=c++29 %s modernize-use-std-print %t -- \
// RUN:   -- -isystem %clang_tidy_headers -fexceptions

// The statement an if, while or for statement whose case condition selects
// between alternatives (an or-pattern) controls, and the increment of such a for
// statement, are in the instantiations of the condition: the statement holds an
// empty compound statement where the handler was written, and no increment. The
// result of a call in such a place is not used.

#include <cstdio>
// CHECK-FIXES: #include <print>

struct Pair {
  int first;
  int second;
};

void if_handler(Pair v) {
  if (case [0, int a1] or [int a1, 0] = v)
    printf("%d\n", a1);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: use 'std::println' instead of 'printf' [modernize-use-std-print]
// CHECK-FIXES: std::println("{}", a1);

void else_handler(Pair v) {
  if (case [0, int a2] or [int a2, 0] = v) {
  } else
    printf("else\n");
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: use 'std::println' instead of 'printf' [modernize-use-std-print]

void while_handler(Pair v) {
  while (case [0, int a3] or [int a3, 0] = v)
    printf("%d\n", a3);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: use 'std::println' instead of 'printf' [modernize-use-std-print]

void for_handler(Pair v) {
  for (int i = 0; case [0, int a4] or [int a4, 0] = v; ++i)
    printf("%d\n", a4);
}
// CHECK-MESSAGES: :[[@LINE-2]]:5: warning: use 'std::println' instead of 'printf' [modernize-use-std-print]

void for_increment(Pair v) {
  for (int i = 0; case [0, int a5] or [int a5, 0] = v; printf("tick\n")) {
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:56: warning: use 'std::println' instead of 'printf' [modernize-use-std-print]
// CHECK-FIXES: for (int i = 0; case [0, int a5] or [int a5, 0] = v; std::println("tick")) {

void braced_handler(Pair v) {
  if (case [0, int a6] or [int a6, 0] = v) {
    printf("%d\n", a6);
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: use 'std::println' instead of 'printf' [modernize-use-std-print]

void used_result(Pair v) {
  if (case [0, int a7] or [int a7, 0] = v)
    (void)printf("%d\n", a7);
}
