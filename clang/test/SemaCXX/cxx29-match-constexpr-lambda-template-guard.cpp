// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A `match constexpr` of a generic lambda in a template, whose subject has a
// known type, selects its arm when the lambda is transformed with the
// arguments of the template, also when an arm has a guard (the guard is a
// constant expression of a constexpr match): the handlers of the arms that are
// not selected are not instantiated, as the substatement that is discarded by
// an `if constexpr` is not (here `T::missing`, which `NoMissing` does not
// have). A guard that depends on a parameter of the lambda leaves the choice
// to the instantiation of the lambda. The arms with an or-pattern that has an
// alternative to choose and the arms with a pack still defer the checking of
// their handlers to the instantiation of the lambda.

struct P { int a, b; };
struct NoMissing {};

template <class T> constexpr int selected_by_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(int) == 4) => 1;
      case _ => T::missing;
    };
  };
  return l(0);
}
static_assert(selected_by_guard<NoMissing>() == 1);

template <class T> constexpr int skipped_by_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(int) == 5) => T::missing;
      case _ => 7;
    };
  };
  return l(0);
}
static_assert(skipped_by_guard<NoMissing>() == 7);

// The guard depends on the parameter of the lambda.
template <class T> constexpr int guard_of_parameter(T t) {
  auto l = [](auto w) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(w) == 4) => 1;
      case _ => 2;
    };
  };
  return l(t);
}
static_assert(guard_of_parameter(0) == 1);
static_assert(guard_of_parameter(0L) == 2);
