// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6 with pattern packs: a pack of a pattern in a match that sits in a
// generic lambda (or in a lambda in a lambda, or in a member of a class
// template, or that takes its subject as the parameter of the lambda) of a
// variadic template. The instantiation of the template expands `Ts... xs` when
// it has the types, while the lambda is instantiated later, when it has its
// argument: the code of the lambda refers to the elements of the pack that the
// first instantiation made, for any number of elements (one included), and the
// pack that the pattern infers (`auto&&... xs`) stays a pack until then. A pack
// of exactly one element is the case that is told apart from a pack that was
// not expanded, an or-pattern whose alternatives both declare the pack is one
// interface of N elements that the code of the arm refers to as one pack, and
// an or-pattern with an alternative that does not apply to the subject (another
// arity) leaves the arm to the alternative that does.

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

// A pack of explicit types: every length of Ts, one element in particular.
WRAPPERS(ts, ([Ts... xs]), (0 + ... + xs))
CHECK(ts, (), Agg1(5), -1)
CHECK(ts, (int), Agg1(5), 5)
CHECK(ts, (int), Agg2(1, 2), -1)
CHECK(ts, (int, int), Agg2(1, 2), 3)
CHECK(ts, (int, int, int), Agg3(1, 2, 3), 6)
CHECK(ts, (int, int), Agg3(1, 2, 3), -1)

WRAPPERS(ts_const, ([Ts... xs]), 7)
CHECK(ts_const, (int), Agg1(5), 7)
CHECK(ts_const, (int, int), Agg2(5, 6), 7)

WRAPPERS(count, ([Ts... xs]), (int)sizeof...(xs))
CHECK(count, (int), Agg1(5), 1)
CHECK(count, (int, int), Agg2(5, 6), 2)
CHECK(count, (int, int, int), Agg3(5, 6, 7), 3)

WRAPPERS(call, ([Ts... xs]), sum(xs...))
CHECK(call, (int), Agg1(5), 5)
CHECK(call, (int, int, int), Agg3(1, 2, 3), 6)

// Elements next to the pack.
WRAPPERS(a_ts, ([auto a, Ts... xs]), a * 100 + (0 + ... + xs))
CHECK(a_ts, (), Agg1(5), 500)
CHECK(a_ts, (int), Agg2(1, 2), 102)
CHECK(a_ts, (int, int), Agg3(1, 2, 3), 105)

WRAPPERS(ts_b, ([Ts... xs, auto b]), b * 100 + (0 + ... + xs))
CHECK(ts_b, (int), Agg2(1, 2), 201)
CHECK(ts_b, (int, int), Agg3(1, 2, 3), 303)

WRAPPERS(a_ts_b, ([auto a, Ts... xs, auto b]), a * 1000 + b * 100 + (0 + ... + xs))
CHECK(a_ts_b, (), Agg2(1, 2), 1200)
CHECK(a_ts_b, (int), Agg3(1, 2, 3), 1302)

// A pack of explicit types and the pack that the pattern infers.
WRAPPERS(ts_auto, ([Ts... xs, auto&&... ys]), 10 * (0 + ... + ys) + (0 + ... + xs))
CHECK(ts_auto, (), Agg3(1, 2, 3), 60)
CHECK(ts_auto, (int), Agg3(1, 2, 3), 51)
CHECK(ts_auto, (int, int), Agg3(1, 2, 3), 33)
CHECK(ts_auto, (int, int, int), Agg3(1, 2, 3), 6)

// The pack that the pattern infers.
WRAPPERS(auto_pack, ([auto&&... xs]), (0 + ... + xs))
CHECK(auto_pack, (), Agg1(5), 5)
CHECK(auto_pack, (), Agg3(1, 2, 3), 6)
WRAPPERS(auto_b, ([auto&&... xs, auto b]), b * 100 + (0 + ... + xs))
CHECK(auto_b, (), Agg1(5), 500)
CHECK(auto_b, (), Agg3(1, 2, 3), 303)

// An or-pattern whose alternatives declare packs: the handler is the code of
// the or-pattern, and refers to the pack the alternative that was selected
// declares.
WRAPPERS(or_ts, ([Ts... xs] or [0, Ts... xs]), (0 + ... + xs))
CHECK(or_ts, (int, int, int), Agg3(1, 2, 3), 6)
CHECK(or_ts, (int, int, int), Agg3(0, 2, 3), 5)
WRAPPERS(or_ts_tail, ([Ts... xs] or [Ts... xs, 0]), (0 + ... + xs))
CHECK(or_ts_tail, (int, int, int), Agg3(1, 2, 3), 6)
WRAPPERS(or_ts_count, ([Ts... xs] or [0, Ts... xs]), (int)sizeof...(xs))
CHECK(or_ts_count, (int, int, int), Agg3(1, 2, 3), 3)
WRAPPERS(or_ts_call, ([Ts... xs] or [0, Ts... xs]), sum(xs...))
CHECK(or_ts_call, (int, int, int), Agg3(1, 2, 3), 6)
WRAPPERS(or_ts_one, ([Ts... xs] or [0, Ts... xs]), (0 + ... + xs))
CHECK(or_ts_one, (int), Agg1(5), 5)
WRAPPERS(or_ts_none, ([Ts... xs] or [0, Ts... xs]), 40 + (0 + ... + xs))
CHECK(or_ts_none, (), Agg1(0), 40)
WRAPPERS(or_auto, ([auto&&... xs, 0] or [0, auto&&... xs]), (0 + ... + xs))
CHECK(or_auto, (), Agg3(1, 2, 0), 3)
CHECK(or_auto, (), Agg3(0, 2, 3), 5)

// The pack in a guard, and in a lambda of the handler.
WRAPPERS(guard, ([Ts... xs] if ((0 + ... + xs) > 2)), (0 + ... + xs))
CHECK(guard, (int, int), Agg2(1, 2), 3)
CHECK(guard, (int, int), Agg2(1, 1), -1)
CHECK(guard, (int), Agg1(5), 5)
CHECK(guard, (int), Agg1(1), -1)
WRAPPERS(lam_handler, ([Ts... xs]), [&] { return (0 + ... + xs); }())
CHECK(lam_handler, (int), Agg1(5), 5)
CHECK(lam_handler, (int, int, int), Agg3(1, 2, 3), 6)
WRAPPERS(glam_handler, ([Ts... xs]), [&](auto z) { return z + (0 + ... + xs); }(100))
CHECK(glam_handler, (int), Agg1(5), 105)
CHECK(glam_handler, (int, int, int), Agg3(1, 2, 3), 106)

// An or-pattern whose alternatives do not all apply to the subject (another
// arity): the arm uses the alternative that applies, an arm that none applies
// to is skipped, and the arm after it is not redundant.
WRAPPERS(or_arity, ([Ts... xs] or [Ts... xs, 0]), (0 + ... + xs))
CHECK(or_arity, (int, int), Agg2(1, 2), 3)
CHECK(or_arity, (int, int), Agg3(1, 2, 0), 3)
CHECK(or_arity, (int, int), Agg3(1, 2, 5), -1)
CHECK(or_arity, (int, int), Agg1(1), -1)
WRAPPERS(or_arity_head, ([Ts... xs] or [0, Ts... xs]), (0 + ... + xs))
CHECK(or_arity_head, (int, int), Agg3(0, 2, 3), 5)
CHECK(or_arity_head, (int, int), Agg3(1, 2, 3), -1)
CHECK(or_arity_head, (int, int), Agg2(1, 2), 3)
