// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The operators of a local class of a handler, in a lambda in the handler, and
// what a defaulted one declares implicitly.

namespace std {
struct strong_ordering {
  int n;
  static const strong_ordering less, equal, greater;
  friend constexpr bool operator==(strong_ordering o, int) { return o.n == 0; }
  friend constexpr bool operator<(strong_ordering o, int) { return o.n < 0; }
  friend constexpr bool operator>(strong_ordering o, int) { return o.n > 0; }
  friend constexpr bool operator<=(strong_ordering o, int) { return o.n <= 0; }
};
inline constexpr strong_ordering strong_ordering::less{-1};
inline constexpr strong_ordering strong_ordering::equal{0};
inline constexpr strong_ordering strong_ordering::greater{1};
}

struct Q { long a; int b; };
struct P { int a, b; };

constexpr int equal(Q p) {
  if (case [0, auto v] or [auto v, 0] = p)
    return [&] {
      struct L { decltype(v) m; constexpr bool operator==(const L &o) const { return m == o.m; } };
      L a{v};
      return (a == a) + (a == a) * 2 + (a != a) * 4;
    }();
  return 0;
}
static_assert(equal({0, 3}) == 3 && equal({3, 0}) == 3);

constexpr int plus(Q p) {
  if (case [0, auto v] or [auto v, 0] = p)
    return [&] {
      struct L { decltype(v) m; constexpr L operator+(const L &o) const { return {m + o.m}; } constexpr bool operator==(const L &o) const { return m == o.m; } };
      L a{v};
      L b = a + a;
      return (b == a + a) + (a == a) * 2;
    }();
  return 0;
}
static_assert(plus({0, 3}) == 3 && plus({3, 0}) == 3);

constexpr int spaceship(Q p) {
  if (case [0, auto v] or [auto v, 0] = p)
    return [&] {
      struct L { decltype(v) m; auto operator<=>(const L &) const = default; };
      L a{v}, b{v + 1};
      return (a < b) + (a == a) * 2 + (a <= a) * 4 + (a > b) * 8;
    }();
  return 0;
}
static_assert(spaceship({0, 3}) == 7 && spaceship({3, 0}) == 7);

// In the condition itself.
constexpr int condition(Q p) {
  if (case [0, auto v] or [auto v, 0] = p and [&] { struct A { decltype(v) x; auto operator<=>(const A &) const = default; }; A a{v}; return a == a; }())
    return 1;
  return -1;
}
static_assert(condition({0, 7}) == 1 && condition({9, 0}) == 1 && condition({3, 3}) == -1);

// The class that a generic lambda returns is one class for each type of its
// parameter.
constexpr int returned(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto make = [](auto z) { struct A { int q; }; return A{z}; };
    auto a = make(v);
    auto b = make(2);
    a = b;
    return a.q;
  }
  return -1;
}
static_assert(returned({0, 7}) == 2 && returned({9, 0}) == 2);

// A local class in an expansion statement of a handler, and one that is
// derived from the class of an outer handler.
template <class T> constexpr int size(T) { return sizeof(T); }
constexpr int expansion(P p) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p) {
    template for (auto x : {1, 2}) { struct A { decltype(x) q; }; r = r * 10 + size(A{1}); }
    return r;
  }
  return -1;
}
static_assert(expansion({0, 7}) == 44 && expansion({9, 0}) == 44);
constexpr long derived(Q p, P q) {
  if (case [0, auto v] or [auto v, 0] = p) {
    struct A { decltype(v) m; };
    if (case [1, int w] or [int w, 1] = q) { struct D : A { int z; }; D a{{v}, w}; return a.m * 10 + a.z; }
  }
  return -1;
}
static_assert(derived({0, 7}, {1, 4}) == 74 && derived({9, 0}, {5, 1}) == 95 && derived({0, 6}, {3, 3}) == -1);
