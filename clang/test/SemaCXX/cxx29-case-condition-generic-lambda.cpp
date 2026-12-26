// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A case condition whose subject is a parameter of a generic lambda in a
// template is transformed twice: when the template is instantiated the subject
// is still dependent, and when the lambda is called its type is known. The
// first transformation moved the body of the statement into the instantiations
// of the condition and left an empty statement behind, so the second one, which
// starts from the body of the statement, found none: the `if` never ran its
// body, and a `while` never left its loop.

struct Pair { int a; int b; };

template <class T>
constexpr int in_if(T seed) {
  auto l = [](auto x) constexpr {
    int r = 0;
    if (case int y = x) { r = y + 1; }
    return r;
  };
  return l(seed);
}
static_assert(in_if(5) == 6);

template <class T>
constexpr int in_if_else(T seed) {
  auto l = [](auto x) constexpr {
    int r = 0;
    if (case 3 = x) { r = 10; } else { r = 20; }
    return r;
  };
  return l(seed);
}
static_assert(in_if_else(3) == 10);
static_assert(in_if_else(4) == 20);

template <class T>
constexpr int in_chain(T seed) {
  auto l = [](auto x, auto z) constexpr {
    int r = 0;
    if (case int y = x && case [auto p, auto q] = z) { r = y + p + q; }
    return r;
  };
  return l(seed, Pair{1, 2});
}
static_assert(in_chain(3) == 6);

template <class T>
constexpr int in_chain_with_condition(T seed) {
  auto l = [](auto x, auto z) constexpr {
    int r = 0;
    if (case int y = x && y > 2 && case [auto p, auto q] = z) { r = y + p + q; }
    return r;
  };
  return l(seed, Pair{1, 2});
}
static_assert(in_chain_with_condition(3) == 6);
static_assert(in_chain_with_condition(2) == 0);

template <class T>
constexpr int in_while(T seed) {
  auto l = [](auto x) constexpr {
    int r = 0;
    while (case int y = x) { r = y * 2; break; }
    return r;
  };
  return l(seed);
}
static_assert(in_while(4) == 8);

template <class T>
constexpr int in_for(T seed) {
  auto l = [](auto x) constexpr {
    int r = 0;
    for (int i = 0; case int y = x; ++i) {
      r += y;
      if (i == 2)
        break;
    }
    return r;
  };
  return l(seed);
}
static_assert(in_for(3) == 9);

// The filter of a range-based for statement with a pattern is such a condition.
template <class T>
constexpr int in_range_for(T seed) {
  auto l = [](auto &r) constexpr {
    int sum = 0;
    for (case [auto x, 0] : r) { sum += x; }
    return sum;
  };
  Pair ps[] = {{1, 0}, {2, 5}, {3, 0}};
  return l(ps) + seed;
}
static_assert(in_range_for(10) == 14);
