// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// P2688R6 [stmt.pre]: the handler of a case condition is one statement, and the
// closure type of a lambda-expression that it has is one type however many
// candidates the condition has. When the condition is in the body of an
// expansion statement, and the handler has an expansion statement of its own,
// the inner statement is substituted for each iteration of the outer one first,
// and then for each of its own: the closure type is the one of the iteration
// (of the inner statement, in that of the outer) that the copy is made for, not
// the closure type of the pattern of the inner statement that the outer
// iteration made, which has the same position and name. The call of the lambda
// stayed dependent (CodeGen: the callee was not a function), and the lambda
// that is not called in the handler of an iteration asserted.

extern "C" int printf(const char *, ...);
struct P { int a, b; };

int cond(int k) {
  template for (auto u : {1}) {
    if (case 0 = k) {
      int r = 0;
      template for (auto x : {1, 2}) { r += [x] { return x; }(); }
      return r;
    }
  }
  return -1;
}

int match_arm(int k) {
  template for (auto u : {1}) {
    match (k) {
      case 0 => { template for (auto x : {1, 2}) { [] {}(); } return 3; }
      case _ => ;
    }
  }
  return -1;
}

template <class T> int function_template(T p) {
  template for (auto u : {1, 2}) {
    if (case [0, int v] or [int v, 0] = p) {
      int r = 0;
      template for (auto x : {1, 2}) { r += [v, x] { return v * x; }(); }
      return r + u;
    }
  }
  return -1;
}

int captures(P p) {
  template for (auto u : {1}) {
    if (case [0, int v] or [int v, 0] = p) {
      int r = 0;
      template for (auto x : {1, 2}) { auto l = [&] { r += v; return x; }; r += l(); }
      return r;
    }
  }
  return -1;
}

int generic(P p) {
  template for (auto u : {1}) {
    if (case [0, int v] or [int v, 0] = p) {
      int r = 0;
      template for (auto x : {1, 2}) { auto l = [&](auto z) { return z + x + v; }; r += l(1); }
      return r;
    }
  }
  return -1;
}

int returns_from_inner(P p) {
  template for (auto u : {1}) {
    if (case [0, int v] or [int v, 0] = p) {
      template for (auto x : {1, 2}) { auto l = [] { return 1; }; return l() + x; }
    }
  }
  return -1;
}

int main() {
  printf("%d %d\n", cond(0), cond(4));
  // CHECK: 3 -1
  printf("%d %d\n", match_arm(0), match_arm(4));
  // CHECK-NEXT: 3 -1
  printf("%d %d %d\n", function_template(P{0, 5}), function_template(P{5, 0}), function_template(P{1, 1}));
  // CHECK-NEXT: 16 16 -1
  printf("%d %d %d\n", captures(P{0, 7}), captures(P{9, 0}), captures(P{1, 1}));
  // CHECK-NEXT: 17 21 -1
  printf("%d %d %d\n", generic(P{0, 7}), generic(P{9, 0}), generic(P{1, 1}));
  // CHECK-NEXT: 19 23 -1
  printf("%d %d %d\n", returns_from_inner(P{0, 7}), returns_from_inner(P{9, 0}), returns_from_inner(P{1, 1}));
  // CHECK-NEXT: 2 2 -1
}
