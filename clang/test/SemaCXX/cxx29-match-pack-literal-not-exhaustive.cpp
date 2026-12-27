// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A decomposition pattern with an arity-inferred pack (`auto&&... rest`)
// stands for the elements that the pack is expanded to once the type of the
// subject gives its arity, and a pattern that has the pack and a literal
// covers only the elements that have that literal. The pack kept the whole
// pattern dependent on an instantiation, and a match with such a pattern was
// not checked for exhaustiveness at all (any arm with a pack and a literal
// was accepted as covering everything).

struct Pair { int a, b; };
struct Triple { int a, b, c; };

// Not exhaustive: the missing case is the one that the literal does not cover.
int literal_in_the_middle(Triple p) {
  return match (p) { case [auto&& f, 0, auto&&... r] => 1; }; // expected-error {{match expression is not exhaustive; example of a missing case: [0, 1, 0]}}
}
int literal_first(Pair p) {
  return match (p) { case [0, auto&&... r] => 1; }; // expected-error {{match expression is not exhaustive; example of a missing case: [1, 0]}}
}
int literal_last(Pair p) {
  return match (p) { case [auto&&... r, 0] => 1; }; // expected-error {{match expression is not exhaustive; example of a missing case: [0, 1]}}
}
int literal_after_the_first(Pair p) {
  return match (p) { case [auto&& f, auto&&... r, 0] => 1; }; // expected-error {{match expression is not exhaustive; example of a missing case: [0, 1]}}
}
int two_elements_of_three(Triple p) {
  return match (p) { case [0, auto&&... r] => 1; case [auto&&, 0, auto&&...] => 2; }; // expected-error {{match expression is not exhaustive; example of a missing case: [1, 1, 0]}}
}

// Exhaustive: nothing is reported, and the values are those of the first arm
// that matches (computed by hand).
constexpr int complementary(Pair p) {
  return match (p) { case [0, auto&&... r] => 1; case [auto&&, auto&&...] => 2; };
}
static_assert(complementary(Pair{0, 5}) == 1);
static_assert(complementary(Pair{3, 0}) == 2);
constexpr int wildcard_after(Triple p) {
  return match (p) { case [auto&& f, 0, auto&&... r] => 1; case _ => 2; };
}
static_assert(wildcard_after(Triple{4, 0, 6}) == 1);
static_assert(wildcard_after(Triple{4, 5, 0}) == 2);
constexpr int only_the_pack(Pair p) {
  return match (p) { case [auto&& f, auto&&... r] => 1; };
}
static_assert(only_the_pack(Pair{7, 8}) == 1);
constexpr int whole_pack(Triple p) {
  return match (p) { case [auto&&... r] => sizeof...(r); };
}
static_assert(whole_pack(Triple{1, 2, 3}) == 3);
