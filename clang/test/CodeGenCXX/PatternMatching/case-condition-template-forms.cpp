// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A case condition that is transformed more than once, because it is in a
// generic lambda or in the body of an expansion statement of a template, runs
// the handler of the alternative that matched, with the variables of its
// pattern declared.

struct Pair { int a; int b; };

// ---- an or-pattern that declares a variable ---------------------------------

template <class T, int N>
int or_in_expansion(T (&ps)[N]) {
  int s = 0;
  template for (case [int v, 0] or [0, int v] : ps) { s += v; }
  return s;
}

// O0-LABEL: define {{.*}} @use_or_in_expansion(
// O2-LABEL: define {{.*}} @use_or_in_expansion(
// O2: ret i32 11
extern "C" int use_or_in_expansion() {
  Pair ps[] = {{5, 0}, {0, 6}, {1, 1}};
  return or_in_expansion(ps);
}

template <class T>
int or_in_generic_lambda(T seed) {
  auto l = [](auto v) {
    int r = -1;
    if (case [int a, 0] or [0, int a] = v) { r = a; }
    return r;
  };
  return l(seed);
}

// O0-LABEL: define {{.*}} @use_or_in_generic_lambda(
// O2-LABEL: define {{.*}} @use_or_in_generic_lambda(
// O2: ret i32 -90993
extern "C" int use_or_in_generic_lambda() {
  return or_in_generic_lambda(Pair{0, 7}) + 1000 * or_in_generic_lambda(Pair{9, 0}) +
         100000 * or_in_generic_lambda(Pair{1, 1});
}

// ---- a subject that does not depend on a parameter --------------------------

template <class T>
int independent_subject(T) {
  int r = 5;
  if (case [int first, 0] = Pair{42, 0}) { r = first; }
  return r;
}

// O0-LABEL: define {{.*}} @use_independent_subject(
// O2-LABEL: define {{.*}} @use_independent_subject(
// O2: ret i32 42
extern "C" int use_independent_subject() { return independent_subject(1); }

template <class T>
int independent_subject_loop(T) {
  int r = 0, n = 0;
  while (case int v = n) { r += v; if (++n == 4) break; }
  for (int i = 0; case int w = i + 10; ++i) { r += w; if (i == 2) break; }
  return r;
}

// O0-LABEL: define {{.*}} @use_independent_subject_loop(
// O2-LABEL: define {{.*}} @use_independent_subject_loop(
// O2: ret i32 39
extern "C" int use_independent_subject_loop() { return independent_subject_loop(1); }

// The same in the body of an expansion statement of a function that is not a
// template.
// O0-LABEL: define {{.*}} @independent_subject_in_expansion(
// O2-LABEL: define {{.*}} @independent_subject_in_expansion(
// O2: ret i32 92
extern "C" int independent_subject_in_expansion() {
  int r = 5;
  template for (auto x : {1, 2}) {
    if (case [int first, 0] = Pair{42, 0}) { r += first + x; }
  }
  return r;
}

// A subject that is not a constant is tested before the handler runs.
template <class T>
int runtime_subject(T n) {
  int r = 0;
  if (case [auto c, 0] = Pair{n, 0}) { r += c + 1; }
  if (case [int d, 1] = Pair{n, 0}) { r += 1000; } else { r += 100; }
  return r;
}

// O0-LABEL: define {{.*}} @use_runtime_subject(
// O2-LABEL: define {{.*}} @use_runtime_subject(
// O2: ret i32 107
extern "C" int use_runtime_subject() { return runtime_subject(6); }

// ---- a chain of a known and an unknown subject ------------------------------

template <class T>
int mixed_chain(T) {
  int r = 0;
  int k = 2;
  auto l = [&](auto y) {
    if (case int a = k && case int b = y) { r = a + b; }
  };
  l(3);
  return r;
}

// O0-LABEL: define {{.*}} @use_mixed_chain(
// O2-LABEL: define {{.*}} @use_mixed_chain(
// O2: ret i32 5
extern "C" int use_mixed_chain() { return mixed_chain(1); }

template <class T>
int mixed_chain_loop(T) {
  int r = 0, n = 0;
  auto l = [&](auto y) {
    while (case int a = n && case int b = y) {
      r += a + b;
      if (++n == 3) break;
    }
    for (int i = 0; case int a = i && case int b = y; ++i) {
      r += 100 * (a + b);
      if (i == 1) break;
    }
  };
  l(10);
  return r;
}

// O0-LABEL: define {{.*}} @use_mixed_chain_loop(
// O2-LABEL: define {{.*}} @use_mixed_chain_loop(
// O2: ret i32 2133
extern "C" int use_mixed_chain_loop() { return mixed_chain_loop(1); }

// ---- a constexpr condition of a subject that is not known -------------------

template <class T>
int constexpr_condition(T) {
  int r = 5;
  constexpr Pair v{42, 0};
  auto l = [&](auto) {
    if constexpr (case [int first, 0] = v) { r = first; }
  };
  l(1);
  return r;
}

// O0-LABEL: define {{.*}} @use_constexpr_condition(
// O2-LABEL: define {{.*}} @use_constexpr_condition(
// O2: ret i32 42
extern "C" int use_constexpr_condition() { return constexpr_condition(1); }

template <class T>
int constexpr_condition_value(T) {
  auto l = []<auto V>() {
    if constexpr (case [int first, 0] = V) { return first; }
    else { return 7; }
  };
  return l.template operator()<Pair{42, 0}>() + l.template operator()<Pair{1, 1}>();
}

// O0-LABEL: define {{.*}} @use_constexpr_condition_value(
// O2-LABEL: define {{.*}} @use_constexpr_condition_value(
// O2: ret i32 49
extern "C" int use_constexpr_condition_value() { return constexpr_condition_value(1); }
