// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// An `if constexpr` with a case condition in a generic lambda of a template, or
// in the body of an expansion statement of a template, selects its branch where
// the values are known: the handler runs with the variables of the pattern
// declared when the subject matches, and the other branch runs when it does
// not.

struct Pair { int a; int b; };

// ---- an or-pattern that declares a variable ---------------------------------

template <class T>
int lambda_or(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return -1; }
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use_lambda_or_not_matching(
// O2-LABEL: define {{.*}} @use_lambda_or_not_matching(
// O2: ret i32 -1
extern "C" int use_lambda_or_not_matching() { return lambda_or(1); }

template <class T, Pair V>
int lambda_or_value(T) {
  auto l = [](auto) {
    if constexpr (case [int a, 0] or [0, int a] = V) { return a; }
    else { return -1; }
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use_lambda_or_first_alternative(
// O2-LABEL: define {{.*}} @use_lambda_or_first_alternative(
// O2: ret i32 4
extern "C" int use_lambda_or_first_alternative() {
  return lambda_or_value<int, Pair{4, 0}>(1);
}

// O0-LABEL: define {{.*}} @use_lambda_or_second_alternative(
// O2-LABEL: define {{.*}} @use_lambda_or_second_alternative(
// O2: ret i32 6
extern "C" int use_lambda_or_second_alternative() {
  return lambda_or_value<int, Pair{0, 6}>(1);
}

// O0-LABEL: define {{.*}} @use_lambda_or_value_not_matching(
// O2-LABEL: define {{.*}} @use_lambda_or_value_not_matching(
// O2: ret i32 -1
extern "C" int use_lambda_or_value_not_matching() {
  return lambda_or_value<int, Pair{4, 5}>(1);
}

// Without an else branch.
template <class T, Pair V>
int lambda_or_no_else(T) {
  int r = 3;
  auto l = [&](auto) {
    if constexpr (case [int a, 0] or [0, int a] = V) { r = a; }
  };
  l(0);
  return r;
}

// O0-LABEL: define {{.*}} @use_lambda_or_no_else(
// O2-LABEL: define {{.*}} @use_lambda_or_no_else(
// O2: ret i32 30406
extern "C" int use_lambda_or_no_else() {
  return lambda_or_no_else<int, Pair{4, 5}>(1) * 10000 +
         lambda_or_no_else<int, Pair{4, 0}>(1) * 100 +
         lambda_or_no_else<int, Pair{0, 6}>(1);
}

// The branch that is not selected is not instantiated.
template <class T, Pair V>
int lambda_or_discarded(T) {
  auto l = [](auto w) {
    if constexpr (case [int a, 0] or [0, int a] = V) { return a; }
    else { return w.missing; }
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use_lambda_or_discarded(
// O2-LABEL: define {{.*}} @use_lambda_or_discarded(
// O2: ret i32 7
extern "C" int use_lambda_or_discarded() {
  return lambda_or_discarded<int, Pair{0, 7}>(1);
}

// ---- a lambda that captures this in a class template ------------------------

template <class T, Pair V>
struct Holder {
  int base;
  int get(T) const {
    auto l = [this](auto) {
      if constexpr (case [int a, 0] or [0, int a] = V) { return a + base; }
      else { return base - 1; }
    };
    return l(0);
  }
};

// O0-LABEL: define {{.*}} @use_holder(
// O2-LABEL: define {{.*}} @use_holder(
// O2: ret i32 99106
extern "C" int use_holder() {
  Holder<int, Pair{4, 5}> not_matching{100};
  Holder<int, Pair{0, 6}> matching{100};
  return not_matching.get(0) * 1000 + matching.get(0);
}

// ---- an expansion statement over constant values ----------------------------

template <class T>
int expansion(T) {
  constexpr Pair vs[3] = {{4, 5}, {0, 7}, {9, 0}};
  int s = 0;
  template for (constexpr auto x : vs) {
    if constexpr (case [int a, 0] or [0, int a] = x) { s += a; }
    else { s += 100; }
  }
  return s;
}

// O0-LABEL: define {{.*}} @use_expansion(
// O2-LABEL: define {{.*}} @use_expansion(
// O2: ret i32 116
extern "C" int use_expansion() { return expansion(1); }

// ---- a pack ------------------------------------------------------------------

template <class T, Pair V>
int lambda_pack(T) {
  auto l = [](auto) {
    if constexpr (case [auto &&first, auto &&...rest] = V) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use_lambda_pack(
// O2-LABEL: define {{.*}} @use_lambda_pack(
// O2: ret i32 405
extern "C" int use_lambda_pack() { return lambda_pack<int, Pair{4, 5}>(1); }

template <class T, Pair V>
int lambda_pack_not_matching(T) {
  auto l = [](auto) {
    if constexpr (case [auto &&first, 0, auto &&...rest] = V) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l(0);
}

// O0-LABEL: define {{.*}} @use_lambda_pack_not_matching(
// O2-LABEL: define {{.*}} @use_lambda_pack_not_matching(
// O2: ret i32 -1
extern "C" int use_lambda_pack_not_matching() {
  return lambda_pack_not_matching<int, Pair{4, 5}>(1);
}

// ---- a context that is not a template ---------------------------------------

// O0-LABEL: define {{.*}} @use_plain(
// O2-LABEL: define {{.*}} @use_plain(
// O2: ret i32 -1
extern "C" int use_plain() {
  constexpr Pair v{4, 5};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
  else { return -1; }
}
