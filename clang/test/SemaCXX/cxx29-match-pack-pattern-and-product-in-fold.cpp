// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match that is the operand of a fold or of a pack expansion is expanded for
// each element of the pack, whatever of the match names the pack. The subject
// that names it is cxx29-match-pack-subject-in-fold.cpp. Here: a pack in an
// expression pattern (`case Ns`), which was probed with an opaque value of its
// type (an opaque value does not hold a pack: ComputeDependence asserted); the
// binding of a test that is the operand of the fold, which each element makes
// of its own (the binding of the first was found instantiated, and clang
// asserted); and a match with more than one subject, whose product of the
// subjects was initialized into a variable with the pack in its initializer
// (rejected as a pack that was not expanded). The values are computed by hand.

// An expression pattern that is an element of the pack: the subject 2 matches
// the elements that are 2.
template <int... Ns> constexpr int count_of_arms() {
  return ((match (2) -> int { case Ns => 1; case _ => 0; }) + ...);
}
static_assert(count_of_arms<1, 2, 3>() == 1);
static_assert(count_of_arms<2, 2, 2>() == 3);
static_assert(count_of_arms<5>() == 0);

template <int... Ns> constexpr int count_of_constexpr_arms() {
  return ((match constexpr (2) -> int { case Ns => 1; case _ => 0; }) + ...);
}
static_assert(count_of_constexpr_arms<1, 2, 3>() == 1);
static_assert(count_of_constexpr_arms<2, 2, 2>() == 3);

template <int... Ns> constexpr bool any_is_two() {
  return (... || (match (2, case Ns)));
}
static_assert(any_is_two<1, 2>());
static_assert(!any_is_two<1, 3>());

template <int... Ns> constexpr int count_of_tests() {
  return (0 + ... + (match (2, case Ns) ? 1 : 0));
}
static_assert(count_of_tests<2, 1, 2>() == 2);

// The binding of a test: each element of the fold has its own `q`.
template <class... Ts> constexpr int bindings(Ts... ts) {
  return (0 + ... + (match (ts, case int q) ? 1 : 0));
}
static_assert(bindings(1, 2) == 2);
static_assert(bindings(1, 2, 3) == 3);

template <int... Ns> constexpr int guarded_bindings() {
  return (0 + ... + (match (Ns, case int q if (q > 1)) ? 1 : 0));
}
static_assert(guarded_bindings<1, 2, 3>() == 2);
static_assert(guarded_bindings<1>() == 0);

template <int... Ns> constexpr int sum_of_bound_tests() {
  return (0 + ... + (match (Ns, case int q if (q > 1)) ? Ns : 0));
}
static_assert(sum_of_bound_tests<1, 2, 3>() == 5);

// More than one subject, one of them is the pack.
template <int... Ns> constexpr int sum_of_products() {
  return ((match (Ns, 5) -> int {
            case [1, 5] => 10;
            case [int x, int y] => x + y;
          }) + ...);
}
static_assert(sum_of_products<1, 2>() == 10 + 7);
static_assert(sum_of_products<3>() == 8);

template <int... Ns> constexpr int sum_of_constexpr_products() {
  return ((match constexpr (Ns, 5) -> int {
            case [1, 5] => 10;
            case [int x, int y] => x + y;
          }) + ...);
}
static_assert(sum_of_constexpr_products<1, 2>() == 17);

template <class... Ts> constexpr int sum_of_argument_products(Ts... ts) {
  return ((match (ts, 5) -> int {
            case [1, 5] => 10;
            case [int x, int y] => x + y;
          }) + ...);
}
static_assert(sum_of_argument_products(1, 2) == 17);

template <int... Ns> constexpr int count_of_product_tests() {
  return (0 + ... + (match (Ns, 5, case [2, 5]) ? 1 : 0));
}
static_assert(count_of_product_tests<2, 1, 2>() == 2);

// The pack is not the first subject.
template <int... Ns> constexpr int second_is_pack() {
  return ((match (5, Ns) -> int {
            case [5, 2] => 100;
            case [int x, int y] => x * 10 + y;
          }) + ...);
}
static_assert(second_is_pack<2, 1>() == 100 + 51);
