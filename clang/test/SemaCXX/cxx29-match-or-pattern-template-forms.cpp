// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A match whose or-pattern declares variables, in a generic lambda of a
// template, is transformed again once the lambda is instantiated: until then it
// keeps the form the parser gives it in a dependent context, an arm whose code
// refers to the variables the or-pattern declares, and the transformation that
// has the subject makes that code refer to the variables of the alternative
// that it chooses.

struct Pair { int a; int b; };

// ---- a subject that is a parameter of the lambda -----------------------------

template <class T>
constexpr int lambda_match(T v) {
  auto l = [](auto w) constexpr {
    return match (w) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(v);
}
static_assert(lambda_match(Pair{0, 7}) == 7);
static_assert(lambda_match(Pair{9, 0}) == 9);
static_assert(lambda_match(Pair{1, 1}) == -1);

template <class T>
constexpr int lambda_match_statement(T v) {
  auto l = [](auto w) constexpr {
    match (w) {
      case [int a, 0] or [0, int a] => { return a; }
      case _ => { return -1; }
    }
  };
  return l(v);
}
static_assert(lambda_match_statement(Pair{0, 7}) == 7);
static_assert(lambda_match_statement(Pair{9, 0}) == 9);
static_assert(lambda_match_statement(Pair{1, 1}) == -1);

// A guard that uses the variable of the alternative that matched.
template <class T>
constexpr int lambda_match_guard(T v) {
  auto l = [](auto w) constexpr {
    return match (w) {
      case [int a, 0] or [0, int a] if (a > 5) => a;
      case [int a, 0] or [0, int a] => a + 100;
      case _ => -1;
    };
  };
  return l(v);
}
static_assert(lambda_match_guard(Pair{0, 7}) == 7);
static_assert(lambda_match_guard(Pair{3, 0}) == 103);
static_assert(lambda_match_guard(Pair{1, 1}) == -1);

// Two or-patterns in the arms, and an or-pattern in a sub-pattern.
template <class T>
constexpr int lambda_match_two(T v) {
  auto l = [](auto w) constexpr {
    return match (w) {
      case [int a, 0] or [0, int a] => a;
      case [int b, 1] or [1, int b] => b + 10;
      case _ => -1;
    };
  };
  return l(v);
}
static_assert(lambda_match_two(Pair{5, 0}) == 5);
static_assert(lambda_match_two(Pair{2, 1}) == 12);
static_assert(lambda_match_two(Pair{1, 3}) == 13);
static_assert(lambda_match_two(Pair{2, 2}) == -1);

// The lambda is called with different types: each call chooses again.
template <class T>
constexpr int lambda_match_types(T) {
  auto l = [](auto w) constexpr {
    return match (w) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(Pair{0, 4}) * 100 + l(Pair{6, 0});
}
static_assert(lambda_match_types(1) == 406);

// ---- a lambda in a lambda ----------------------------------------------------

template <class T>
constexpr int nested_lambda_match(T v) {
  auto outer = [](auto x) constexpr {
    auto inner = [](auto w) constexpr {
      return match (w) { case [int a, 0] or [0, int a] => a; case _ => -1; };
    };
    return inner(x) + 1000;
  };
  return outer(v);
}
static_assert(nested_lambda_match(Pair{0, 7}) == 1007);
static_assert(nested_lambda_match(Pair{1, 1}) == 999);

// ---- a subject that does not depend on a parameter --------------------------

template <class T>
constexpr int independent_match(T) {
  constexpr Pair v{0, 4};
  auto l = [&](auto) constexpr {
    return match (v) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(0);
}
static_assert(independent_match(1) == 4);

template <class T>
constexpr int independent_match_first(T) {
  constexpr Pair v{5, 0};
  auto l = [&](auto) constexpr {
    return match (v) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(0);
}
static_assert(independent_match_first(1) == 5);

template <class T>
constexpr int independent_match_none(T) {
  constexpr Pair v{1, 1};
  auto l = [&](auto) constexpr {
    return match (v) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(0);
}
static_assert(independent_match_none(1) == -1);

// ---- class templates ---------------------------------------------------------

template <class T>
struct Holder {
  T value;
  constexpr int get() const {
    auto l = [this](auto) constexpr {
      return match (value) { case [int a, 0] or [0, int a] => a; case _ => -1; };
    };
    return l(0);
  }
  constexpr int get_argument(T v) const {
    auto l = [this](auto w) constexpr {
      return match (w) { case [int a, 0] or [0, int a] => a + value.a; case _ => -1; };
    };
    return l(v);
  }
};
static_assert(Holder<Pair>{{0, 8}}.get() == 8);
static_assert(Holder<Pair>{{4, 0}}.get() == 4);
static_assert(Holder<Pair>{{4, 4}}.get() == -1);
static_assert(Holder<Pair>{{10, 0}}.get_argument(Pair{0, 5}) == 15);

// ---- the forms that did not need the fix --------------------------------------

template <class T>
constexpr int function_template(T v) {
  return match (v) { case [int a, 0] or [0, int a] => a; case _ => -1; };
}
static_assert(function_template(Pair{0, 7}) == 7);

constexpr int plain_lambda(Pair v) {
  auto l = [](auto w) constexpr {
    return match (w) { case [int a, 0] or [0, int a] => a; case _ => -1; };
  };
  return l(v);
}
static_assert(plain_lambda(Pair{0, 7}) == 7);
static_assert(plain_lambda(Pair{9, 0}) == 9);

// A pack of variables.
template <class T>
constexpr int lambda_match_pack(T v) {
  auto l = [](auto w) constexpr {
    return match (w) {
      case [auto &&first, auto &&...rest] => first * 100 + (0 + ... + rest);
    };
  };
  return l(v);
}
static_assert(lambda_match_pack(Pair{4, 5}) == 405);

template <class T>
constexpr int lambda_match_pack_independent(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    return match (v) {
      case [auto &&first, auto &&...rest] => first * 100 + (0 + ... + rest);
    };
  };
  return l(0);
}
static_assert(lambda_match_pack_independent(1) == 405);
