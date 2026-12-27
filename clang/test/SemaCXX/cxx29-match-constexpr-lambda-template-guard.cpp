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
//
// A guard that depends on a parameter of the template decides the arm when the
// template is instantiated, and the arm it skips stays skipped when the lambda
// is: the first instantiation keeps the skipped arm with the guard it
// substituted (a guard as written names the parameter of the template, which
// the instantiation of the lambda does not have). The values are computed by
// hand (CodeGenCXX/PatternMatching/match-constexpr-lambda-template-guard-run.cpp
// runs them).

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

// The guards depend on a parameter of the template.
template <class T> constexpr int size_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 4) => 1;
      case _ => 3;
    };
  };
  return l(0);
}
static_assert(size_guard<char>() == 3);
static_assert(size_guard<int>() == 1);
static_assert(size_guard<long>() == 3);

template <class T> constexpr int same_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (__is_same(T, int)) => 1;
      case _ => 3;
    };
  };
  return l(0);
}
static_assert(same_guard<char>() == 3);
static_assert(same_guard<int>() == 1);

template <class T> constexpr int three_guards() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 1) => 10;
      case [int a, int b] if (sizeof(T) == 2) => 20;
      case [int a, int b] if (sizeof(T) == 4) => 40;
      case _ => 80;
    };
  };
  return l(0);
}
static_assert(three_guards<char>() == 10);
static_assert(three_guards<short>() == 20);
static_assert(three_guards<int>() == 40);
static_assert(three_guards<long>() == 80);

template <bool B> constexpr int nttp_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (B) => 1;
      case _ => 3;
    };
  };
  return l(0);
}
static_assert(nttp_guard<true>() == 1);
static_assert(nttp_guard<false>() == 3);

template <class T> constexpr int local_guard() {
  constexpr bool is4 = sizeof(T) == 4;
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (is4) => 1;
      case _ => 3;
    };
  };
  return l(0);
}
static_assert(local_guard<char>() == 3);
static_assert(local_guard<int>() == 1);

template <class T> constexpr int declaring_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (constexpr int n = sizeof(T); n == 4) => 1;
      case _ => 3;
    };
  };
  return l(0);
}
static_assert(declaring_guard<char>() == 3);
static_assert(declaring_guard<int>() == 1);

// The template decides one half of the guard and the lambda the other.
template <class T> constexpr int mixed_guard(auto w) {
  auto l = [](auto x) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 4 && sizeof(x) == 4) => 1;
      case [int a, int b] if (sizeof(T) == 4) => 2;
      case _ => 3;
    };
  };
  return l(w);
}
static_assert(mixed_guard<int>(0) == 1);
static_assert(mixed_guard<int>(0L) == 2);
static_assert(mixed_guard<char>(0) == 3);

// The arm that the guard skips has a handler the argument does not allow.
template <class T> constexpr int skipped_handler() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 4) => T::missing;
      case _ => 3;
    };
  };
  return l(0);
}
static_assert(skipped_handler<NoMissing>() == 3);

template <class T> struct Member {
  static constexpr int fn() {
    auto l = [](auto) {
      return match constexpr (P{1, 2}) -> int {
        case [int a, int b] if (sizeof(T) == 4) => 1;
        case _ => 3;
      };
    };
    return l(0);
  }
};
static_assert(Member<char>::fn() == 3);
static_assert(Member<int>::fn() == 1);
