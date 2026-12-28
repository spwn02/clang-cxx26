// The names of a block in the body of an expansion statement that has ended are
// not offered in a lambda after it.
int f() {
  int outer_name = 1;
  template for (auto element_name : {1, 2}) {
    { int gone_name = 2; (void)gone_name; }
    int inner_name = 3;
    auto l = [&] {
      return 0 +
      0;
    };
  }
  return outer_name;
}
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -code-completion-at=%s:10:7 %s | FileCheck %s
// CHECK-NOT: gone_name
// CHECK: COMPLETION: element_name : [#auto#]element_name
// CHECK-NOT: gone_name
// CHECK: COMPLETION: inner_name : [#int#]inner_name
// CHECK-NOT: gone_name
// CHECK: COMPLETION: outer_name : [#int#]outer_name
// CHECK-NOT: gone_name
