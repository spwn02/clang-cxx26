// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// The alternatives of an or-pattern are tried in order, and a constexpr
// condition selects the handler of the first one that matches: a later
// alternative that matches too selects nothing.

struct Pair { int a; int b; };

constexpr int overlap() {
  constexpr Pair v{0, 0};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a; } else { return -1; }
}
static_assert(overlap() == 0);

// Both alternatives match and bind different values: the first one binds.
constexpr int first_binds() {
  constexpr Pair v{3, 4};
  if constexpr (case [int a, _] or [_, int a] = v) { return a; } else { return -1; }
}
static_assert(first_binds() == 3);

constexpr int only_first() {
  constexpr Pair v{4, 0};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a; } else { return -1; }
}
static_assert(only_first() == 4);

constexpr int only_second() {
  constexpr Pair v{0, 5};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a; } else { return -1; }
}
static_assert(only_second() == 5);

constexpr int neither() {
  constexpr Pair v{1, 1};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a; } else { return -1; }
}
static_assert(neither() == -1);

// Three alternatives, the last two of which match as well.
constexpr int three() {
  constexpr Pair v{7, 7};
  if constexpr (case [int a, 7] or [7, int a] or [int a, _] = v) { return a + 100; } else { return -1; }
}
static_assert(three() == 107);

// In a function template, a generic lambda and with a non-type template
// parameter as the subject.
template <class T>
constexpr int in_template(T) {
  constexpr Pair v{3, 4};
  if constexpr (case [int a, _] or [_, int a] = v) { return a; } else { return -1; }
}
static_assert(in_template(1) == 3);

template <class T>
constexpr int in_lambda(T) {
  constexpr Pair v{3, 4};
  auto l = [&](auto) {
    if constexpr (case [int a, _] or [_, int a] = v) { return a; } else { return -1; }
  };
  return l(0);
}
static_assert(in_lambda(1) == 3);

template <Pair P>
constexpr int nttp() {
  if constexpr (case [int a, _] or [_, int a] = P) { return a; } else { return -1; }
}
static_assert(nttp<Pair{3, 4}>() == 3);
static_assert(nttp<Pair{0, 0}>() == 0);

// A match constexpr takes the first arm that matches, and the first alternative
// of that arm.
constexpr int match_overlap() {
  constexpr Pair v{3, 4};
  return match constexpr (v) {
    case [int a, 0] or [0, int a] => a;
    case [int a, 4] or [3, int a] => a + 10;
    case _ => -1;
  };
}
static_assert(match_overlap() == 13);

template <class T>
constexpr int match_lambda(T) {
  constexpr Pair v{3, 4};
  auto l = [&](auto) {
    return match constexpr (v) { case [int a, 4] or [3, int a] => a; case _ => -1; };
  };
  return l(0);
}
static_assert(match_lambda(1) == 3);
