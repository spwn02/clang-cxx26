// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-unknown-linux-gnu -emit-llvm -o - %s -O1 -disable-llvm-passes | FileCheck %s

int g();
int a(int n) { // chain
  int r = 0;
  x: y: for (int i = 0; i < n; ++i) { for (;;) { r += g(); break x; } }
  return r;
}

int h() { // label on an expansion statement
  int r = 0;
  e: template for (auto v : {1, 2, 3}) { if (v == 2) break e; r += v; }
  return r;
}

int p() { // break out of an expansion statement from an enclosing loop
  int r = 0;
  outer: for (int i = 0; i < 5; ++i) {
    template for (auto x : {1, 2, 3}) {
      if (x == 2) continue outer;
      if (i == 3) break outer;
      r += x;
    }
    r += 100;
  }
  return r;
}
// CHECK-LABEL: define {{.*}}@_Z1ai
// CHECK-LABEL: define {{.*}}@_Z1hv
// CHECK-LABEL: define {{.*}}@_Z1pv
