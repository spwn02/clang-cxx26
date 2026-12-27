// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match whose subject is a pack (a non-type template parameter pack, or an
// expression with a type pack) that is the operand of a fold or of a pack
// expansion is expanded for each element of the pack. The subject is not type
// dependent (its type is known: 'int', 'unsigned long'), but it contains an
// unexpanded pack, and the check of the patterns against the subject asserted
// that no opaque value that stands for it has one (ComputeDependence). The
// values are computed by hand.

template <int N> struct W { static constexpr int v = N; };

template <int... Ns> constexpr int sum_of_arms() {
  return ((match (Ns) -> int { case 1 => 10; case _ => 1; }) + ...);
}
static_assert(sum_of_arms<1, 2, 1>() == 10 + 1 + 10);
static_assert(sum_of_arms<2>() == 1);

template <int... Ns> constexpr int sum_of_constexpr_arms() {
  return ((match constexpr (Ns) -> int { case 1 => 10; case _ => 1; }) + ...);
}
static_assert(sum_of_constexpr_arms<1, 2, 1>() == 21);

template <class... Ts> constexpr int sum_of_sizes() {
  return ((match (sizeof(Ts)) -> int { case 1 => 100; case _ => 1; }) + ...);
}
static_assert(sum_of_sizes<char, int, char>() == 100 + 1 + 100);

template <class... Ts> constexpr int count_of_tests() {
  return (... + (match (sizeof(Ts), case 1) ? 1 : 0));
}
static_assert(count_of_tests<char, int, char, char>() == 3);

template <int... Ns> constexpr int sum_of_template_arguments() {
  return (W<match (Ns) -> int { case 1 => 10; case _ => 1; }>::v + ...);
}
static_assert(sum_of_template_arguments<1, 2, 1>() == 21);

// A guard and a binding in the arms.
template <int... Ns> constexpr int sum_of_guarded_arms() {
  return ((match (Ns) -> int { case int q if (q > 1) => q * 2; case int q => q; }) + ...);
}
static_assert(sum_of_guarded_arms<1, 2, 3>() == 1 + 4 + 6);

// A pack of function parameters worked before.
template <class... Ts> constexpr int sum_of_arguments(Ts... ts) {
  return ((match (ts) -> int { case 1 => 10; case _ => 1; }) + ...);
}
static_assert(sum_of_arguments(1, 2, 1) == 21);
