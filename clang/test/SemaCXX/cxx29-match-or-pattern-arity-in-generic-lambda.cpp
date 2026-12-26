// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6: an or-pattern with an alternative that does not apply to the subject
// (another arity), in a match that sits in a generic lambda (or in a lambda in a
// lambda, or in a member of a class template) of a template. The arm is left to
// the alternative that applies; an arm that no alternative applies to is skipped
// and does not make the match fail to be exhaustive, and the arm after an arm
// with such an or-pattern is not redundant. The template is instantiated first,
// when the lambda is not: it keeps the alternatives of the or-pattern, and the
// instantiation of the lambda chooses.

struct Agg1 { int a; };
struct Agg2 { int a, b; };
struct Agg3 { int a, b, c; };

constexpr int sum(auto... v) { return (0 + ... + v); }

#define UNPAREN(...) __VA_ARGS__

// The same match in six kinds of function: a function template, a generic
// lambda in it (the subject captured, or its parameter), a lambda in that, and
// a member of a class template (a generic lambda in it).
#define WRAPPERS(ID, PAT, HANDLER)                                             \
  template <class... Ts, class A> constexpr int fn_##ID(A t) {                 \
    return match (t) { case UNPAREN PAT => HANDLER; case _ => -1; };           \
  }                                                                            \
  template <class... Ts, class A> constexpr int lam_##ID(A t) {                \
    auto l = [&](auto) {                                                       \
      return match (t) { case UNPAREN PAT => HANDLER; case _ => -1; };         \
    };                                                                         \
    return l(0);                                                               \
  }                                                                            \
  template <class... Ts, class A> constexpr int lamp_##ID(A t) {               \
    auto l = [](auto w) {                                                      \
      return match (w) { case UNPAREN PAT => HANDLER; case _ => -1; };         \
    };                                                                         \
    return l(t);                                                               \
  }                                                                            \
  template <class... Ts, class A> constexpr int lam2_##ID(A t) {               \
    auto l = [&](auto) {                                                       \
      auto m = [&](auto) {                                                     \
        return match (t) { case UNPAREN PAT => HANDLER; case _ => -1; };       \
      };                                                                       \
      return m(0);                                                             \
    };                                                                         \
    return l(0);                                                               \
  }                                                                            \
  template <class... Ts> struct cls_##ID {                                     \
    template <class A> static constexpr int f(A t) {                           \
      return match (t) { case UNPAREN PAT => HANDLER; case _ => -1; };         \
    }                                                                          \
  };                                                                           \
  template <class... Ts> struct clslam_##ID {                                  \
    template <class A> static constexpr int f(A t) {                           \
      auto l = [&](auto) {                                                     \
        return match (t) { case UNPAREN PAT => HANDLER; case _ => -1; };       \
      };                                                                       \
      return l(0);                                                             \
    }                                                                          \
  };

// One check for each of the six.
#define CHECK(ID, TARGS, SUBJECT, EXPECTED)                                    \
  static_assert(fn_##ID<UNPAREN TARGS>(SUBJECT) == EXPECTED);                  \
  static_assert(lam_##ID<UNPAREN TARGS>(SUBJECT) == EXPECTED);                 \
  static_assert(lamp_##ID<UNPAREN TARGS>(SUBJECT) == EXPECTED);                \
  static_assert(lam2_##ID<UNPAREN TARGS>(SUBJECT) == EXPECTED);                \
  static_assert(cls_##ID<UNPAREN TARGS>::f(SUBJECT) == EXPECTED);              \
  static_assert(clslam_##ID<UNPAREN TARGS>::f(SUBJECT) == EXPECTED);

WRAPPERS(or_plain, ([int a, int b] or [0, int a, int b]), a * 10 + b)
CHECK(or_plain, (), Agg2(1, 2), 12)
CHECK(or_plain, (), Agg3(0, 2, 3), 23)
CHECK(or_plain, (), Agg3(1, 2, 3), -1)
CHECK(or_plain, (), Agg1(1), -1)
WRAPPERS(or_three, ([int a] or [int a, _] or [int a, _, _]), a)
CHECK(or_three, (), Agg1(4), 4)
CHECK(or_three, (), Agg2(5, 6), 5)
CHECK(or_three, (), Agg3(7, 8, 9), 7)
WRAPPERS(or_three_guard, ([int a, int b] or [int a, int b, _] if (a > 0)), a + b)
CHECK(or_three_guard, (), Agg2(5, 6), 11)
CHECK(or_three_guard, (), Agg3(7, 8, 9), 15)
CHECK(or_three_guard, (), Agg3(0, 8, 9), -1)
CHECK(or_three_guard, (), Agg1(5), -1)
