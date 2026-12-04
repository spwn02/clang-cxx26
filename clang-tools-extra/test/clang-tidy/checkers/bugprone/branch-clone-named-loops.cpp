// RUN: %check_clang_tidy -std=c++29 %s bugprone-branch-clone %t

void f(bool b, bool c) {
a:
  for (;;) {
  inner:
    for (;;) {
      // Different jump targets: not clones.
      if (b)
        break a;
      else
        break inner;

      if (c)
        continue a;
      else
        continue inner;

      // Same target: clones.
      if (b)
        break a;
      else
        break a;
      // CHECK-MESSAGES: [[@LINE-4]]:7: warning: if with identical then and else branches [bugprone-branch-clone]
      // CHECK-MESSAGES: [[@LINE-3]]:7: note: else branch starts here
    }
  }
}
