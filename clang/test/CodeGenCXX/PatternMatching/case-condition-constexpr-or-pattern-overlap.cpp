// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A constexpr condition whose or-pattern has several alternatives that match
// runs the handler with the variables of the first one.

struct Pair { int a; int b; };

int overlap() {
  constexpr Pair v{0, 0};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a + 1; } else { return -1; }
}

int first_binds() {
  constexpr Pair v{3, 4};
  if constexpr (case [int a, _] or [_, int a] = v) { return a; } else { return -1; }
}

int only_second() {
  constexpr Pair v{0, 5};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a; } else { return -1; }
}

template <class T>
int in_lambda(T) {
  constexpr Pair v{3, 4};
  auto l = [&](auto) {
    if constexpr (case [int a, _] or [_, int a] = v) { return a; } else { return -1; }
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use(
// O2-LABEL: define {{.*}} @use(
// O2: ret i32 3331
extern "C" int use() {
  return overlap() + 10 * first_binds() + 100 * (only_second() - 2) + 1000 * in_lambda(1);
}
