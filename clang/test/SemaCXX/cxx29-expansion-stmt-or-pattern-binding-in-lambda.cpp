// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A lambda in the body of an expansion statement that names what an or-pattern
// binds: the lookup found the variable of each of the alternatives in the
// context of the statement, and said that the name is ambiguous.
struct P { int a, b; };

constexpr int by_copy(P p) {
  int s = 0;
  template for (auto x : {1, 2}) {
    if (case [0, int v] or [int v, 0] = p) {
      auto l = [v] { return v; };
      s += l() * x;
    }
  }
  return s;
}
static_assert(by_copy({0, 5}) == 15);
static_assert(by_copy({6, 0}) == 18);
static_assert(by_copy({1, 1}) == 0);

constexpr int by_default(P p) {
  int s = 0;
  template for (auto x : {1, 2}) {
    if (case [0, int v] or [int v, 0] = p) {
      s += [&] { return v; }();
      s += [=] { return v; }() * 10;
      s += [&v] { return ++v; }() * 100;
      s += [w = v] { return w; }() * 1000;
    }
  }
  return s;
}
static_assert(by_default({0, 5}) == 2 * (5 + 50 + 600 + 6000));
static_assert(by_default({6, 0}) == 2 * (6 + 60 + 700 + 7000));

constexpr int in_match(P p) {
  int s = 0;
  template for (auto x : {1, 2}) {
    s += match (p) {
      case [0, int v] or [int v, 0] => [&] { return v * x; }();
      case _ => -1;
    };
  }
  return s;
}
static_assert(in_match({0, 5}) == 15);
static_assert(in_match({6, 0}) == 18);
static_assert(in_match({1, 1}) == -2);

constexpr int in_loop_and_continuation(P p) {
  int s = 0;
  template for (auto x : {1, 2}) {
    P r = p;
    while (case [0, int v] or [int v, 0] = r and [&] { return v; }() > 3) {
      s += [&] { return v; }();
      r = P{1, 1};
    }
  }
  return s;
}
static_assert(in_loop_and_continuation({0, 5}) == 10);
static_assert(in_loop_and_continuation({6, 0}) == 12);
static_assert(in_loop_and_continuation({2, 0}) == 0);
