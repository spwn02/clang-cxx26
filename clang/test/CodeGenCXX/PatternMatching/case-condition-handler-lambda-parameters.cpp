// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A lambda in the handler of a case condition that is expanded for each
// candidate is transformed with the handler: the body of each copy refers to
// the parameters of that copy, and the program runs.

struct P { int a, b; };
struct T3 { int a, b, c; };

// f({0, 5}) == 8, f({5, 0}) == 8, f({1, 1}) == -1
int plain(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](int k) { return k + 1; };
    return g(2) + v;
  }
  return -1;
}

// O0-LABEL: define {{.*}} @use_plain(
// O2-LABEL: define {{.*}} @use_plain(
// 8 + 8 * 10 - 1000
// O2: ret i32 -912
extern "C" int use_plain() {
  return plain({0, 5}) + plain({5, 0}) * 10 + plain({1, 1}) * 1000;
}

// (1 + v) * 10 + 2 + 300 + v: 367 for v = 5, 389 for v = 7.
int captures_and_parameters(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [v](int k, int m) { return (k + v) * 10 + m; };
    auto h = [&](auto k) { return k + v; };
    return g(1, 2) + h(300);
  }
  return -1;
}

// O0-LABEL: define {{.*}} @use_captures_and_parameters(
// O2-LABEL: define {{.*}} @use_captures_and_parameters(
// O2: ret i32 367389
extern "C" int use_captures_and_parameters() {
  return captures_and_parameters({0, 5}) * 1000 + captures_and_parameters({7, 0});
}

int in_loop(P p) {
  int n = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    auto g = [](int k) { return k * 3; };
    n += g(v) + i;
    if (i == 2)
      break;
  }
  return n;
}

// 3 * v * 3 + (0 + 1 + 2) for v = 4.
// O0-LABEL: define {{.*}} @use_in_loop(
// O2-LABEL: define {{.*}} @use_in_loop(
// O2: ret i32 39
extern "C" int use_in_loop() { return in_loop({4, 0}); }

int in_match(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] => [](int k, int m) { return k * 100 + m; }(2, 3) + v;
    case _ => -1;
  };
}

// O0-LABEL: define {{.*}} @use_in_match(
// O2-LABEL: define {{.*}} @use_in_match(
// 212 + 212 * 10 - 1000
// O2: ret i32 1332
extern "C" int use_in_match() {
  return in_match({9, 0}) + in_match({0, 9}) * 10 + in_match({1, 1}) * 1000;
}
