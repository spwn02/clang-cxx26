// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A case condition in the handler of an expanded one is evaluated for each
// candidate of the outer condition (#646).
struct P { int a, b; };

constexpr int plain_inner(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] = q)
      return v + w;
  }
  return -1;
}
static_assert(plain_inner({0, 3}, {1, 4}) == 7);
static_assert(plain_inner({3, 0}, {1, 4}) == 7);
static_assert(plain_inner({3, 3}, {1, 4}) == -1);
static_assert(plain_inner({0, 3}, {2, 4}) == -1);

constexpr int or_inner(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return v * 10 + w;
  }
  return -1;
}
static_assert(or_inner({0, 3}, {1, 4}) == 34);
static_assert(or_inner({3, 0}, {4, 1}) == 34);
static_assert(or_inner({3, 3}, {1, 4}) == -1);
static_assert(or_inner({0, 3}, {2, 4}) == -1);

constexpr int while_inner(P p, P q) {
  int n = 0;
  if (case [0, int v] or [int v, 0] = p) {
    while (case [1, int w] or [int w, 1] = q) {
      n = v + w;
      break;
    }
  }
  return n;
}
static_assert(while_inner({0, 3}, {1, 4}) == 7);
static_assert(while_inner({0, 3}, {2, 4}) == 0);

constexpr int for_inner(P p, P q) {
  int n = 0;
  if (case [0, int v] or [int v, 0] = p) {
    for (int i = 0; case [1, int w] or [int w, 1] = q; ++i) {
      n = v + w + i;
      break;
    }
  }
  return n;
}
static_assert(for_inner({0, 3}, {1, 4}) == 7);
static_assert(for_inner({3, 0}, {4, 1}) == 7);
static_assert(for_inner({3, 3}, {1, 4}) == 0);

constexpr int match_inner(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    return match (q) {
      case [1, int w] => v + w;
      case _ => -2;
    };
  }
  return -1;
}
static_assert(match_inner({0, 3}, {1, 4}) == 7);
static_assert(match_inner({0, 3}, {2, 4}) == -2);
static_assert(match_inner({3, 3}, {1, 4}) == -1);

template <class T>
constexpr int function_template(T p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] = q)
      return v + w;
  }
  return -1;
}
static_assert(function_template(P{0, 3}, {1, 4}) == 7);
static_assert(function_template(P{3, 3}, {1, 4}) == -1);
