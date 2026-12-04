// RUN: %check_clang_tidy -std=c++29 %s readability-redundant-control-flow %t

void a(bool b) {
outer:
  for (int i = 0; i < 3; ++i) {
    for (int j = 0; j < 3; ++j) {
      if (b)
        break;
      // The labelled continue skips the rest of the outer loop: not redundant.
      continue outer;
    }
  }
}

void c() {
  for (int i = 0; i < 7; ++i) {
    continue;
  }
}
// CHECK-MESSAGES: :[[@LINE-3]]:5: warning: redundant continue statement at the end of loop statement
// CHECK-FIXES:      for (int i = 0; i < 7; ++i) {
// CHECK-FIXES-NEXT: }
