// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6: a match in a case condition whose chain has an or-pattern, with a
// pack in the pattern of the match and in its guard. The match is expanded when
// the function is parsed, and transformed again for each alternative of the
// or-pattern before it: the elements of the pack are made again for each one,
// and the guard refers to those.

struct P { int a, b; };
struct T3 { int a, b, c; };
struct T1 { int a; };

constexpr int sum_of(P p, T3 t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [3, auto&&... r] if ((0 + ... + r) > v)))
    return 1;
  return 0;
}
static_assert(sum_of(P{0, 1}, T3{3, 4, 5}) == 1);
static_assert(sum_of(P{2, 0}, T3{3, 4, 5}) == 1);
static_assert(sum_of(P{9, 0}, T3{3, 4, 5}) == 0);
static_assert(sum_of(P{0, 10}, T3{3, 4, 5}) == 0);
static_assert(sum_of(P{0, 1}, T3{4, 4, 5}) == 0);
static_assert(sum_of(P{1, 2}, T3{3, 4, 5}) == 0);

// The pack is the whole pattern, in a while condition, with a handler that
// reads it too.
constexpr int while_of(P p, T3 t) {
  int n = 0;
  while (case [0, int v] or [int v, 0] = p &&
         match (t, case [auto&&... r] if ((0 + ... + r) > v + n))) {
    ++n;
    if (n == 20) break;
  }
  return n;
}
static_assert(while_of(P{0, 1}, T3{3, 4, 5}) == 11);
static_assert(while_of(P{4, 0}, T3{3, 4, 5}) == 8);
static_assert(while_of(P{40, 0}, T3{3, 4, 5}) == 0);

constexpr int for_of(P p, T3 t) {
  int n = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p &&
                  match (t, case [auto&&... r] if ((0 + ... + r) > v + i));
       ++i)
    n += i;
  return n;
}
static_assert(for_of(P{0, 1}, T3{3, 4, 5}) == 55);
static_assert(for_of(P{40, 0}, T3{3, 4, 5}) == 0);

// Elements next to the pack, more than one pack-guard, one element.
constexpr int mixed(P p, T3 t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [int first, auto&&... r] if (first + (0 + ... + r) > v)))
    return 1;
  return 0;
}
static_assert(mixed(P{0, 1}, T3{3, 4, 5}) == 1);
static_assert(mixed(P{12, 0}, T3{3, 4, 5}) == 0);

constexpr int one_element(P p, T1 t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [auto&&... r] if ((0 + ... + r) > v)))
    return 1;
  return 0;
}
static_assert(one_element(P{0, 1}, T1{5}) == 1);
static_assert(one_element(P{5, 0}, T1{5}) == 0);

// Inside a template: the chain is transformed again by the instantiation.
template <class U> constexpr int templated(P p, U t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [auto&&... r] if ((0 + ... + r) > v)))
    return 1;
  return 0;
}
static_assert(templated(P{0, 1}, T3{3, 4, 5}) == 1);
static_assert(templated(P{20, 0}, T3{3, 4, 5}) == 0);
static_assert(templated(P{2, 0}, T1{5}) == 1);
