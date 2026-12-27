// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [P2688R6] 6.5: every alternative of an or-pattern must introduce the same
// names in the same order and with the same pack structure; the corresponding
// declarations need not have the same type, and the alternative that is
// selected gives them their type. A declaration pattern applies to the element
// only when the type is the one of the element (6.3: no conversion), so an
// alternative whose declaration has another type is not selected. The values
// are computed by hand.

struct Pair { int a, b; };

// 'long a' does not apply to an 'int' element: the second alternative is never
// selected.
constexpr int with_long(Pair p) {
  return match (p) { case [int a, 0] or [0, long a] => (int)a; case _ => -1; };
}
static_assert(with_long(Pair{4, 0}) == 4);
static_assert(with_long(Pair{0, 4}) == -1);

// 'const int& a' and 'auto a' apply: the selected alternative gives the type.
constexpr int with_reference(Pair p) {
  return match (p) { case [int a, 0] or [0, const int& a] => a; case _ => -1; };
}
static_assert(with_reference(Pair{0, 4}) == 4);
static_assert(with_reference(Pair{4, 0}) == 4);
constexpr int with_auto(Pair p) {
  return match (p) { case [int a, 0] or [0, auto a] => a; case _ => -1; };
}
static_assert(with_auto(Pair{0, 4}) == 4);
static_assert(with_auto(Pair{4, 0}) == 4);

// The order of the names, their number and their pack structure are the same
// in every alternative.
int order(Pair p) {
  return match (p) { case [int a, int b] or [int b, int a] => a * 10 + b; }; // expected-error {{all alternatives in an or-pattern must introduce the same bindings}} expected-note {{binding interface established by this alternative}}
}
int number(Pair p) {
  return match (p) { case [int a, 0] or [0, int b] => 1; case _ => -1; }; // expected-error {{all alternatives in an or-pattern must introduce the same bindings}} expected-note {{binding interface established by this alternative}}
}
int pack(Pair p) {
  return match (p) { case [int a, int b] or [int b, ...] => a * 10 + b; case _ => -1; }; // expected-error {{all alternatives in an or-pattern must introduce the same bindings}} expected-note {{binding interface established by this alternative}}
}
