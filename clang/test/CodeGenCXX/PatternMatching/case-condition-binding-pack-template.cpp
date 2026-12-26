// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A structured binding pattern with a pack ([auto... xs]) in a case condition
// whose subject depends on a template argument: the pack has the length of the
// subject, and the handler runs with all of its elements (an assertion in
// findInstantiationOf when the condition was instantiated).

struct T3 { int a, b, c; };
struct T2 { int a, b; };

template <class T> int in_generic_lambda(T x) {
  int s = 0;
  auto l = [&](auto v) {
    if (case [auto... xs] = v) {
      s += (xs + ...);
    }
  };
  l(x);
  return s;
}

// 6 + 9 * 100
// O0-LABEL: define {{.*}} @use_generic_lambda(
// O2-LABEL: define {{.*}} @use_generic_lambda(
// O2: ret i32 906
extern "C" int use_generic_lambda() {
  return in_generic_lambda(T3{1, 2, 3}) + 100 * in_generic_lambda(T2{4, 5});
}

template <class T> int in_expansion_statement(T x) {
  int s = 0;
  T arr[2] = {x, x};
  template for (case [auto... xs] : arr) {
    s += (xs + ...);
  }
  return s;
}

// 12 + 18 * 100
// O0-LABEL: define {{.*}} @use_expansion_statement(
// O2-LABEL: define {{.*}} @use_expansion_statement(
// O2: ret i32 1812
extern "C" int use_expansion_statement() {
  return in_expansion_statement(T3{1, 2, 3}) + 100 * in_expansion_statement(T2{4, 5});
}

struct Holder {
  template <class T> int member(T x) {
    int s = 0;
    auto l = [&](auto v) {
      if (case [auto... xs] = v) {
        s += (xs + ...);
      }
    };
    l(x);
    return s;
  }
};

// O0-LABEL: define {{.*}} @use_member(
// O2-LABEL: define {{.*}} @use_member(
// O2: ret i32 6
extern "C" int use_member() { return Holder{}.member(T3{1, 2, 3}); }

template <class T> int first_and_rest(T x) {
  int s = 0;
  auto l = [&](auto v) {
    if (case [auto first, auto... rest] = v) {
      s += first * 100 + (rest + ... + 0);
    }
  };
  l(x);
  return s;
}

// 105 + 405 * 1000
// O0-LABEL: define {{.*}} @use_first_and_rest(
// O2-LABEL: define {{.*}} @use_first_and_rest(
// O2: ret i32 405105
extern "C" int use_first_and_rest() {
  return first_and_rest(T3{1, 2, 3}) + 1000 * first_and_rest(T2{4, 5});
}
