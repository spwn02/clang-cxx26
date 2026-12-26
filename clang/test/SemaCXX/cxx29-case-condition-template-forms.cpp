// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A case condition that is transformed more than once is built, until its
// subject is known, in the form the parser builds in a template: its handler
// stays the body of the statement. Declarations of the pattern that the handler
// names are the ones of the pattern, so the transformation that has the subject
// finds them.

struct Pair { int a; int b; };

// ---- an or-pattern that declares a variable ---------------------------------

// The handler named the variable of the first alternative whatever the
// alternative that matches, and the variable of an alternative that did not
// match was never declared.
template <class T, int N>
constexpr int or_in_expansion(T (&ps)[N]) {
  int s = 0;
  template for (case [int v, 0] or [0, int v] : ps) { s += v; }
  return s;
}
constexpr int use_or_in_expansion() {
  Pair ps[] = {{5, 0}, {0, 6}, {1, 1}};
  return or_in_expansion(ps);
}
static_assert(use_or_in_expansion() == 11);

template <class T>
constexpr int or_in_generic_lambda(T seed) {
  auto l = [](auto v) constexpr {
    int r = -1;
    if (case [int a, 0] or [0, int a] = v) { r = a; }
    return r;
  };
  return l(seed);
}
static_assert(or_in_generic_lambda(Pair{0, 7}) == 7);
static_assert(or_in_generic_lambda(Pair{9, 0}) == 9);
static_assert(or_in_generic_lambda(Pair{1, 1}) == -1);

template <class T>
constexpr int or_in_generic_lambda_else(T seed) {
  auto l = [](auto v) constexpr {
    if (case [int a, 0] or [0, int a] = v) { return a; }
    else if (case [int b, 1] = v) { return b + 100; }
    else { return -1; }
  };
  return l(seed);
}
static_assert(or_in_generic_lambda_else(Pair{0, 7}) == 7);
static_assert(or_in_generic_lambda_else(Pair{3, 1}) == 103);
static_assert(or_in_generic_lambda_else(Pair{2, 2}) == -1);

// ---- a subject that does not depend on a parameter --------------------------

// The condition has all it needs where it is written, but the function around
// it is transformed again: the declarations of its pattern were not in the
// body of the instantiation.
template <class T>
constexpr int independent_subject(T) {
  int r = 5;
  if (case [int first, 0] = Pair{42, 0}) { r = first; }
  return r;
}
static_assert(independent_subject(1) == 42);

template <class T>
constexpr int independent_subject_else(T) {
  if (case [int first, 1] = Pair{42, 0}) { return first; }
  else { return 7; }
}
static_assert(independent_subject_else(1) == 7);

template <class T>
constexpr int independent_subject_loop(T) {
  int r = 0, n = 0;
  while (case int v = n) { r += v; if (++n == 4) break; }
  for (int i = 0; case int w = i + 10; ++i) { r += w; if (i == 2) break; }
  return r;
}
static_assert(independent_subject_loop(1) == 6 + 33);

// A template that is not a function is the same: the body of an expansion
// statement is instantiated for each element.
constexpr int independent_subject_in_expansion() {
  int r = 5;
  template for (auto x : {1, 2}) {
    if (case [int first, 0] = Pair{42, 0}) { r += first + x; }
  }
  return r;
}
static_assert(independent_subject_in_expansion() == 5 + 43 + 44);

// ---- a chain of a known and an unknown subject ------------------------------

// The condition of a known subject was expanded, with the rest of the chain
// and the handler in its instantiations, and the transformation of the lambda
// that has the second subject did not find them: the body never ran.
template <class T>
constexpr int mixed_chain(T) {
  int r = 0;
  int k = 2;
  auto l = [&](auto y) constexpr {
    if (case int a = k && case int b = y) { r = a + b; }
  };
  l(3);
  return r;
}
static_assert(mixed_chain(1) == 5);

template <class T>
constexpr int mixed_chain_loop(T) {
  int r = 0, n = 0;
  auto l = [&](auto y) constexpr {
    while (case int a = n && case int b = y) {
      r += a + b;
      if (++n == 3) break;
    }
    for (int i = 0; case int a = i && case int b = y; ++i) {
      r += 100 * (a + b);
      if (i == 1) break;
    }
  };
  l(10);
  return r;
}
static_assert(mixed_chain_loop(1) == (10 + 11 + 12) + 100 * (10 + 11));

template <class T>
constexpr int mixed_chain_order(T) {
  int r = 0;
  int k = 2;
  auto l = [&](auto y, auto z) constexpr {
    if (case int a = y && case int b = k && case int c = z) { r = 100 * a + 10 * b + c; }
  };
  l(1, 3);
  return r;
}
static_assert(mixed_chain_order(1) == 123);

// ---- a constexpr condition of a subject that is not known -------------------

// `if constexpr` does not choose a branch of a condition that depends on a
// value; the body was discarded and the variable of the pattern was void.
template <class T>
constexpr int constexpr_condition(T) {
  int r = 5;
  constexpr Pair v{42, 0};
  auto l = [&](auto) constexpr {
    if constexpr (case [int first, 0] = v) { r = first; }
  };
  l(1);
  return r;
}
static_assert(constexpr_condition(1) == 42);

template <class T>
constexpr int constexpr_condition_value(T) {
  auto l = []<auto V>() constexpr {
    if constexpr (case [int first, 0] = V) { return first; }
    else { return 7; }
  };
  return l.template operator()<Pair{42, 0}>() + l.template operator()<Pair{1, 1}>();
}
static_assert(constexpr_condition_value(1) == 42 + 7);

// ---- a type that is chosen when the lambda is called ------------------------

template <class T>
constexpr int pointer_in_lambda(T) {
  int x = 5;
  int *p = &x;
  int *np = nullptr;
  int r = 0;
  auto l = [&](auto) constexpr {
    if (case {int &v} = p) { r += v; }
    if (case {int &w} = np) { r += 100; }
  };
  l(1);
  return r;
}
static_assert(pointer_in_lambda(1) == 5);

// ---- class templates --------------------------------------------------------

template <class T>
struct Holder {
  T value;
  constexpr int get() const {
    int r = 0;
    if (case [int a, 0] or [0, int a] = value) { r = a; }
    return r;
  }
  constexpr int get_lambda() const {
    auto l = [this](auto) constexpr {
      int r = -1;
      if (case [int a, 0] or [0, int a] = value) { r = a; }
      return r;
    };
    return l(0);
  }
};
static_assert(Holder<Pair>{{0, 8}}.get() == 8);
static_assert(Holder<Pair>{{4, 0}}.get_lambda() == 4);
static_assert(Holder<Pair>{{4, 4}}.get_lambda() == -1);
