// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -Wno-match-case-never-selected %s
// expected-no-diagnostics

// A generic lambda in a function template is transformed twice: when the
// function template is instantiated, and when the call operator is. The first
// transformation does not know the type that a parameter of the lambda gives to
// a pattern, so the pattern covers nothing yet, and the arms after it are
// neither redundant nor lost: the second transformation selects among all of
// them.

struct Box { int v; };
struct Two { int a, b; };

template <class T> constexpr int type_from_parameter() {
  constexpr Box b{1};
  constexpr auto l = [&]<class U>(U) {
    return match (b) { case U y => 1; case _ => 2; };
  };
  return l(0) + l(Box{3});
}
static_assert(type_from_parameter<Box>() == 3);

template <class T> constexpr int two_arms_from_parameter() {
  constexpr Box b{1};
  constexpr auto l = [&]<class U>(U) {
    return match (b) { case U y => 1; case U z => 4; case _ => 2; };
  };
  return l(0) + l(Box{3});
}
static_assert(two_arms_from_parameter<Box>() == 3);

template <class T> constexpr int declaration_from_decltype(T t) {
  constexpr auto l = [&](auto u) {
    return match (t) { case decltype(u) y => 1; case _ => 2; };
  };
  return l(0) + l(t);
}
static_assert(declaration_from_decltype(Box{1}) == 3);
static_assert(declaration_from_decltype(2) == 2);

template <class T> constexpr int structured_after_parameter() {
  constexpr Two t{1, 2};
  constexpr auto l = [&]<class U>(U) {
    return match (t) { case U y => 1; case [auto p, auto q] => p + q; case _ => 2; };
  };
  return l(0) + l(Two{});
}
static_assert(structured_after_parameter<Two>() == 4);

// The subject is of a known type: a pattern that does not apply to it is skipped.
template <class T> constexpr int skipped_for_every_instantiation() {
  constexpr Box b{1};
  constexpr auto l = [&]<class U>(U) {
    return match (b) { case U y => 1; case _ => 2; };
  };
  return l(0);
}
static_assert(skipped_for_every_instantiation<int>() == 2);
