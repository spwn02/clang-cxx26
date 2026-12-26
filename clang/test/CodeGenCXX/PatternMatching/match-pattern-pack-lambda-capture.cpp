// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A lambda in the handler of an arm whose pattern declares a pack captures
// the pack, in a function that is not a template.

struct Agg3 { int a, b, c; };

int by_copy(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [=] { return first * (rest + ... + 0); }();
    case _ => -1;
  };
}

int init_capture(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [first, ...r = rest] { return (r + ... + first); }();
    case _ => -1;
  };
}

int binding_pack(Agg3 w) {
  return match (w) {
    case auto [first, ...rest] => [=] { return first + (rest + ... + 0); }();
  };
}

int in_condition(Agg3 w) {
  if (case [auto &&first, auto &&...rest] = w)
    return [=] { return (rest + ... + first); }();
  return -1;
}

// O0-LABEL: define {{.*}} @use(
// O2-LABEL: define {{.*}} @use(
// O2: ret i32 10004
extern "C" int use() {
  Agg3 w{2, 3, 4};
  return by_copy(w) + 10 * init_capture(w) + 100 * in_condition(w) + 1000 * binding_pack(w);
}
