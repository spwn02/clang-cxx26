// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A match, or a case condition, in the body of a generic lambda is in a
// function body when the lambda is instantiated, as it is when the lambda is
// parsed: the variables belong to the call operator that the lambda body is the
// body of, and the lambda scope that is made for the instantiation (it is after
// no parameter list) is not that of a default argument.

struct P { int a, b; };

constexpr auto condition = [](auto p) {
  if (case [int v, 0] = p)
    return v;
  return -1;
};
static_assert(condition(P{3, 0}) == 3);
static_assert(condition(P{3, 1}) == -1);

constexpr auto selection = [](auto p) {
  return match (p) -> int {
    case [int v, 0] => v;
    case _ => -1;
  };
};
static_assert(selection(P{4, 0}) == 4);
static_assert(selection(P{4, 2}) == -1);

constexpr auto test = [](auto p) { return match (p, case [int v, 0]) ? 1 : 2; };
static_assert(test(P{1, 0}) == 1);
static_assert(test(P{1, 5}) == 2);

constexpr auto capture = [](auto p) {
  return match (p) -> int {
    case [int v, 0] => [v] { return v + 1; }();
    case _ => 0;
  };
};
static_assert(capture(P{5, 0}) == 6);

constexpr auto capture_reference = [](auto p) {
  return match (p) -> int {
    case [int v, 0] => [&] { return v + 2; }();
    case _ => 0;
  };
};
static_assert(capture_reference(P{5, 0}) == 7);

constexpr auto captures_outer = [](auto p) {
  int k = 10;
  return match (p) -> int {
    case [int v, 0] => [&] { return v + k; }();
    case _ => 0;
  };
};
static_assert(captures_outer(P{5, 0}) == 15);

// A lambda that is nested, a generic lambda that is called with two types.
constexpr auto nested = [](auto p) {
  return [](auto q) {
    if (case [int w, 0] = q)
      return w;
    return -1;
  }(p);
};
static_assert(nested(P{6, 0}) == 6);

constexpr auto two_types = [](auto x) {
  return match (x) -> int {
    case int i => i;
    case [int a, int b] => a + b;
    case _ => 0;
  };
};
static_assert(two_types(3) == 3);
static_assert(two_types(P{3, 4}) == 7);

// A generic lambda in a function, in a function template, in a default member
// initializer, in a default argument.
int in_function() {
  auto l = [](auto p) {
    if (case [int v, 0] = p)
      return v;
    return -1;
  };
  return l(P{3, 0});
}
template <class T> int in_template(T t) {
  return [](auto p) {
    if (case [int v, 0] = p)
      return v;
    return -1;
  }(t);
}
int use_template() { return in_template(P{3, 0}); }
struct Member {
  int m = [](auto p) {
    if (case [int v, 0] = p)
      return v;
    return -1;
  }(P{7, 0});
};
int use_member() { return Member().m; }
int default_argument(int a = [](auto p) {
  if (case [int v, 0] = p)
    return v;
  return -1;
}(P{8, 0})) { return a; }
int use_default_argument() { return default_argument(); }

// The default argument of a parameter of a generic lambda holds a match.
constexpr auto defaulted = [](auto p, int d = match (3) -> int { case int q => q + 1; }) {
  return d;
};
static_assert(defaulted(0) == 4);
static_assert(defaulted(0, 9) == 9);
