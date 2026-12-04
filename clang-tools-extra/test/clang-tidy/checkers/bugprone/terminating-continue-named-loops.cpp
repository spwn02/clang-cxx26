// RUN: %check_clang_tidy -std=c++29 %s bugprone-terminating-continue %t

void f(bool b) {
outer:
  for (int i = 0; i < 3; ++i) {
    do {
      if (b)
        continue outer; // continues the labelled loop: fine
    } while (false);
  }
  do {
    continue;
    // CHECK-MESSAGES: [[@LINE-1]]:5: warning: 'continue' in loop with false condition is equivalent to 'break' [bugprone-terminating-continue]
    // CHECK-FIXES: break;
  } while (false);
}
