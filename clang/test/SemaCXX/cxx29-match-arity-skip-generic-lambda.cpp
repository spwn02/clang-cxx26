// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A match in a generic lambda of a template is transformed twice, with the
// function and with the lambda. While its subject has no type yet, no arm is
// redundant because of the arms before it: a pattern of another arity does not
// apply to the subject of the call, and the arms after it are the ones that do.

struct Agg1 { int x1; };
struct Agg2 { int x1; int x2; };
struct Agg3 { int x1; int x2; int x3; };

template <class T>
constexpr int skipped_arm(T) {
  auto l = [](auto w) constexpr {
    return match (w) { case [auto &&a, auto &&b] => a + b; case _ => -1; };
  };
  return l(Agg1{1}) * 100 + l(Agg2{1, 2}) * 10 + l(Agg3{1, 2, 3});
}
static_assert(skipped_arm(0) == -100 + 30 - 1);

template <class T>
constexpr int one_arm_per_arity(T) {
  auto l = [](auto w) constexpr {
    return match (w) {
      case [auto &&a, auto &&b, auto &&c] => a + b + c;
      case [auto &&a, auto &&b] => a * b;
      case [auto &&a] => a;
      case _ => -1;
    };
  };
  return l(Agg1{5}) + 10 * l(Agg2{3, 4}) + 1000 * l(Agg3{1, 2, 3});
}
static_assert(one_arm_per_arity(0) == 5 + 120 + 6000);

template <class T>
constexpr int statement_arms(T) {
  auto l = [](auto w) constexpr {
    match (w) {
      case [auto &&a, auto &&b] => { return a + b; }
      case _ => { return -1; }
    }
  };
  return l(Agg1{1}) * 10 + l(Agg2{1, 2});
}
static_assert(statement_arms(0) == -10 + 3);

template <class T>
constexpr int constexpr_arms(T) {
  auto l = [](auto w) constexpr {
    return match constexpr (w) { case [auto &&a, auto &&b] => a + b; case _ => -1; };
  };
  return l(Agg1{1}) * 10 + l(Agg2{1, 2});
}
static_assert(constexpr_arms(0) == -10 + 3);

// A guard, and an arm that comes after a wildcard of the arm's own kind.
template <class T>
constexpr int guarded(T) {
  auto l = [](auto w) constexpr {
    return match (w) {
      case [auto &&a, auto &&b] if (a > 5) => a + b;
      case [auto &&a, auto &&b] => a - b;
      case _ => -1;
    };
  };
  return l(Agg1{9}) * 100 + l(Agg2{9, 1}) * 10 + l(Agg2{1, 4});
}
static_assert(guarded(0) == -100 + 100 - 3);

// A function template, with no lambda, takes the same arms.
template <class T>
constexpr int function_template(T w) {
  return match (w) { case [auto &&a, auto &&b] => a + b; case _ => -1; };
}
static_assert(function_template(Agg1{1}) == -1);
static_assert(function_template(Agg2{1, 2}) == 3);
