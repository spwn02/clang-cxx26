// RUN: %clang_analyze_cc1 -std=c++26 -analyzer-checker=debug.DumpCFG %s 2>&1 | FileCheck %s

// The variable that holds the iterator to the begin of the range is declared
// after the one that holds the range, in front of the instantiations.

struct Range {
  int a[2];
  constexpr const int *begin() const { return a; }
  constexpr const int *end() const { return a + 2; }
};
constexpr Range range{{1, 2}};
void use(int);

// CHECK-LABEL: void f()
// CHECK: [B1]
// CHECK: auto x;
// CHECK: Preds (1): B2
// CHECK: [B2]
// CHECK: auto x;
// CHECK: Preds (1): B3
// CHECK: [B3]
// CHECK: __begin = __range.begin();
// CHECK: Preds (1): B4
// CHECK: [B4]
// CHECK: __range = range;
void f() {
  template for (auto x : range) { use(x); }
}
