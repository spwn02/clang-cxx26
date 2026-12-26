// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A constexpr match in a generic lambda of a template: the arms that are not
// selected take no part in the result type. A match in such a lambda skips an
// arm whose pattern does not apply to the subject of the call.

struct Pair { int a; int b; };
struct Agg1 { int x1; };
struct Agg2 { int x1; int x2; };

template <class T>
double first_arm(T) {
  constexpr Pair v{0, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 5] => 2.5; case _ => 1; };
  };
  return l(0);
}

template <class T>
double later_arm(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 0] => a; case _ => 1.5; };
  };
  return l(0);
}

template <class T>
int arity(T) {
  auto l = [](auto w) {
    return match (w) { case [auto &&a, auto &&b] => a + b; case _ => -1; };
  };
  return l(Agg1{1}) + 10 * l(Agg2{1, 2});
}

// O0-LABEL: define {{.*}} @use(
// O2-LABEL: define {{.*}} @use(
// O2: ret i32 2953
extern "C" int use() {
  return (int)(later_arm(0) * 2) + 10 * (int)(first_arm(0) * 2) + 100 * arity(0);
}
