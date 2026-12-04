void f() {
outer:
  while (true) {
  middle:
    inner:
    for (;;) {
      break ;
      continue ;
    }
    sw: switch (0) {
    case 0:
      break ;
    }
    break ;
  }
}

void g() {
  // A label of another function is not a target.
  break ;
}

// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-at=%s:7:13 %s -o - | FileCheck -check-prefix=CHECK-BREAK %s
// CHECK-BREAK-NOT: COMPLETION: f
// CHECK-BREAK: COMPLETION: inner : inner
// CHECK-BREAK: COMPLETION: middle : middle
// CHECK-BREAK: COMPLETION: outer : outer
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-at=%s:8:16 %s -o - | FileCheck -check-prefix=CHECK-CONTINUE %s
// CHECK-CONTINUE: COMPLETION: inner : inner
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-at=%s:12:13 %s -o - | FileCheck -check-prefix=CHECK-SWITCH %s
// CHECK-SWITCH-NOT: COMPLETION: inner
// CHECK-SWITCH-NOT: COMPLETION: middle
// CHECK-SWITCH: COMPLETION: outer : outer
// CHECK-SWITCH: COMPLETION: sw : sw
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-at=%s:14:11 %s -o - | FileCheck -check-prefix=CHECK-OUTER %s
// CHECK-OUTER-NOT: COMPLETION: inner
// CHECK-OUTER-NOT: COMPLETION: middle
// CHECK-OUTER: COMPLETION: outer : outer
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -code-completion-at=%s:20:9 %s -o - | FileCheck -check-prefix=CHECK-NONE --allow-empty %s
// CHECK-NONE-NOT: COMPLETION
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -code-completion-at=%s:7:13 %s -o - | FileCheck -check-prefix=CHECK-CXX26 --allow-empty %s
// CHECK-CXX26-NOT: COMPLETION: inner
