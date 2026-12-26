// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A constant of the enclosing function that is an operand next to a match in a
// generic lambda is read, and not captured: the lambda has no capture-default,
// and the closure holds nothing.

struct P { int x, y; };

// O0: %{{.*}} = type { i8 }
// O0-NOT: %{{.*}} = type { i32 }

// O0-LABEL: define {{.*}} @use(
// O2-LABEL: define {{.*}} @use(
// O2: ret i32 28
extern "C" int use() {
  constexpr int k = 5;
  auto left = [](auto w) {
    return k + match (w) { case [auto &&a, auto &&b] if (a > 0) => a + b; case _ => 1; };
  };
  auto right = [](auto w) {
    return match (w) { case [auto &&a, auto &&b] if (a > 0) => a + b; case _ => 1; } + k;
  };
  return left(P{1, 2}) + left(3) + right(P{1, 2}) + right(3);
}

// The same in an immediate function context: a consteval lambda, and the
// `if consteval` branch of a lambda that is called in a constant expression
// (the branch that is not taken at run time is the one with 1000).

// O0-LABEL: define {{.*}} @use_immediate(
// O2-LABEL: define {{.*}} @use_immediate(
// O2: ret i32 1022
extern "C" int use_immediate() {
  constexpr int k = 5;
  constexpr auto in_consteval = [](auto w) consteval {
    return k + match (w) { case [auto &&a, auto &&b] if (a > 0) => a + b; case _ => 1; };
  };
  constexpr auto in_if_consteval = [](auto w) {
    if consteval {
      return k + match (w) { case [auto &&a, auto &&b] if (a > 0) => a + b; case _ => 1; };
    } else {
      return 1000;
    }
  };
  constexpr int a = in_consteval(P{1, 2});
  constexpr int b = in_consteval(3);
  constexpr int c = in_if_consteval(P{1, 2});
  return a + b + c + in_if_consteval(P{1, 2});
}
