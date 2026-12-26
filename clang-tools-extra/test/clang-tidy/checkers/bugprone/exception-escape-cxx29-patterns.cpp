// RUN: %check_clang_tidy -std=c++29 %s bugprone-exception-escape %t -- -- -fexceptions

// The handler of an if, while or for statement whose case condition selects
// between alternatives (an or-pattern), and the else branch of such an if, are
// in the instantiations of the condition: the statement holds an empty compound
// statement where the handler was written. A throw in a handler escapes from
// the function as a throw in the statement does.

struct Pair {
  int first;
  int second;
};

void if_handler(Pair v) noexcept {
  if (case [0, int a1] or [int a1, 0] = v) {
    throw 1;
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: an exception may be thrown in function 'if_handler' which should not throw exceptions [bugprone-exception-escape]

void while_handler(Pair v) noexcept {
  while (case [0, int a2] or [int a2, 0] = v) {
    throw 2.0;
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: an exception may be thrown in function 'while_handler' which should not throw exceptions [bugprone-exception-escape]

void for_handler(Pair v) noexcept {
  for (int i = 0; case [0, int a3] or [int a3, 0] = v; ++i) {
    throw 'c';
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: an exception may be thrown in function 'for_handler' which should not throw exceptions [bugprone-exception-escape]

void else_handler(Pair v) noexcept {
  if (case [0, int a4] or [int a4, 0] = v) {
  } else {
    throw 4;
  }
}
// CHECK-MESSAGES: :[[@LINE-6]]:6: warning: an exception may be thrown in function 'else_handler' which should not throw exceptions [bugprone-exception-escape]

void nested_handler(Pair v) noexcept {
  if (case [0, int a5] or [int a5, 0] = v) {
    if (case [0, int b5] or [int b5, 0] = v) {
      throw 5L;
    }
  }
}
// CHECK-MESSAGES: :[[@LINE-7]]:6: warning: an exception may be thrown in function 'nested_handler' which should not throw exceptions [bugprone-exception-escape]

void plain_handler(Pair v) noexcept {
  if (case [0, int a6] = v) {
    throw 6u;
  }
}
// CHECK-MESSAGES: :[[@LINE-5]]:6: warning: an exception may be thrown in function 'plain_handler' which should not throw exceptions [bugprone-exception-escape]

void caught_in_handler(Pair v) noexcept {
  if (case [0, int a7] or [int a7, 0] = v) {
    try {
      throw 7;
    } catch (int) {
    }
  }
}

void no_throw(Pair v) noexcept {
  if (case [0, int a8] or [int a8, 0] = v) {
  }
}
