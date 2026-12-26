// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A match whose or-pattern declares variables, in a generic lambda of a
// template, runs the arm with the variables of the alternative that matched.

struct Pair { int a; int b; };

// ---- a subject that is a parameter of the lambda -----------------------------

template <class T>
int lambda_match(T v) {
  auto l = [](auto w) {
    return match (w) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(v);
}

// O0-LABEL: define {{.*}} @use_lambda_match(
// O2-LABEL: define {{.*}} @use_lambda_match(
// O2: ret i32 -90993
extern "C" int use_lambda_match() {
  return lambda_match(Pair{0, 7}) + 1000 * lambda_match(Pair{9, 0}) +
         100000 * lambda_match(Pair{1, 1});
}

template <class T>
int lambda_match_statement(T v) {
  auto l = [](auto w) {
    match (w) {
      case [int a, 0] or [0, int a] => { return a; }
      case _ => { return -1; }
    }
  };
  return l(v);
}

// O0-LABEL: define {{.*}} @use_lambda_match_statement(
// O2-LABEL: define {{.*}} @use_lambda_match_statement(
// O2: ret i32 -90993
extern "C" int use_lambda_match_statement() {
  return lambda_match_statement(Pair{0, 7}) +
         1000 * lambda_match_statement(Pair{9, 0}) +
         100000 * lambda_match_statement(Pair{1, 1});
}

template <class T>
int lambda_match_guard(T v) {
  auto l = [](auto w) {
    return match (w) {
      case [int a, 0] or [0, int a] if (a > 5) => a;
      case [int a, 0] or [0, int a] => a + 100;
      case _ => -1;
    };
  };
  return l(v);
}

// O0-LABEL: define {{.*}} @use_lambda_match_guard(
// O2-LABEL: define {{.*}} @use_lambda_match_guard(
// O2: ret i32 3007
extern "C" int use_lambda_match_guard() {
  return lambda_match_guard(Pair{0, 7}) + 1000 * lambda_match_guard(Pair{3, 0}) +
         100000 * lambda_match_guard(Pair{1, 1});
}

// ---- a subject that does not depend on a parameter --------------------------

template <class T, Pair V>
int independent_match(T) {
  auto l = [](auto) {
    return match (V) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use_independent_match(
// O2-LABEL: define {{.*}} @use_independent_match(
// O2: ret i32 -90993
extern "C" int use_independent_match() {
  return independent_match<int, Pair{0, 7}>(1) +
         1000 * independent_match<int, Pair{9, 0}>(1) +
         100000 * independent_match<int, Pair{1, 1}>(1);
}

// ---- a class template --------------------------------------------------------

template <class T>
struct Holder {
  T value;
  int get() const {
    auto l = [this](auto) {
      return match (value) { case [int a, 0] or [0, int a] => a; case _ => -1; };
    };
    return l(0);
  }
};

// O0-LABEL: define {{.*}} @use_holder(
// O2-LABEL: define {{.*}} @use_holder(
// O2: ret i32 -90993
extern "C" int use_holder() {
  return Holder<Pair>{{0, 7}}.get() + 1000 * Holder<Pair>{{9, 0}}.get() +
         100000 * Holder<Pair>{{1, 1}}.get();
}

// ---- a pack ------------------------------------------------------------------

template <class T>
int lambda_match_pack(T v) {
  auto l = [](auto w) {
    return match (w) {
      case [auto &&first, auto &&...rest] => first * 100 + (0 + ... + rest);
    };
  };
  return l(v);
}

// O0-LABEL: define {{.*}} @use_lambda_match_pack(
// O2-LABEL: define {{.*}} @use_lambda_match_pack(
// O2: ret i32 405
extern "C" int use_lambda_match_pack() { return lambda_match_pack(Pair{4, 5}); }
