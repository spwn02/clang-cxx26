// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// An `if constexpr` with a case condition that is false in a function that is
// not a template emits no handler: the else branch runs, or nothing.

struct Pair { int a; int b; };

// O0-LABEL: define {{.*}} @false_value(
// O2-LABEL: define {{.*}} @false_value(
// O2: ret i32 1
extern "C" int false_value() {
  constexpr int v = 3;
  int r = 1;
  if constexpr (case 4 = v) { r = 5; }
  return r;
}

// O0-LABEL: define {{.*}} @false_value_else(
// O2-LABEL: define {{.*}} @false_value_else(
// O2: ret i32 7
extern "C" int false_value_else() {
  constexpr int v = 3;
  int r = 1;
  if constexpr (case 4 = v) { r = 5; }
  else { r = 7; }
  return r;
}

// O0-LABEL: define {{.*}} @false_pattern(
// O2-LABEL: define {{.*}} @false_pattern(
// O2: ret i32 1
extern "C" int false_pattern() {
  constexpr Pair v{4, 5};
  int r = 1;
  if constexpr (case [int first, 0] = v) { r = first; }
  return r;
}

// O0-LABEL: define {{.*}} @false_pattern_else(
// O2-LABEL: define {{.*}} @false_pattern_else(
// O2: ret i32 -1
extern "C" int false_pattern_else() {
  constexpr Pair v{4, 5};
  if constexpr (case [int first, 0] = v) { return first; }
  else { return -1; }
}

// The true condition still runs its handler.
// O0-LABEL: define {{.*}} @true_pattern(
// O2-LABEL: define {{.*}} @true_pattern(
// O2: ret i32 4
extern "C" int true_pattern() {
  constexpr Pair v{4, 0};
  if constexpr (case [int first, 0] = v) { return first; }
  else { return -1; }
}

template <class T>
int in_template(T) {
  constexpr int v = 3;
  int r = 1;
  if constexpr (case 4 = v) { r = 5; }
  else { r = 7; }
  return r;
}

// O0-LABEL: define {{.*}} @use_in_template(
// O2-LABEL: define {{.*}} @use_in_template(
// O2: ret i32 7
extern "C" int use_in_template() { return in_template(1); }
