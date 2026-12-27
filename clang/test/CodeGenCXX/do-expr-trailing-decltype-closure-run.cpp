// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A variable of closure type that the body of a do-expression declares in the
// trailing return type of a function template (an unevaluated operand): the
// initializer of the variable was instantiated as if it were evaluated, which
// made the closure type dependent on the template parameters, and the type of
// the do-expression (and the return type of the function) a dependent
// decltype that code generation cannot emit ("non-canonical or dependent type
// in IR-generation"). The values are computed by hand, each shape runs at -O0
// and -O2.

#include <stdio.h>

static volatile int seven = 7;
static int bad = 0;
#define CHECK(EXPR, EXPECTED)                                                  \
  do {                                                                         \
    int got = (EXPR);                                                          \
    if (got != (EXPECTED)) {                                                   \
      printf(#EXPR " = %d, expected %d\n", got, (EXPECTED));                   \
      ++bad;                                                                   \
    }                                                                          \
  } while (0)

// The type is the type of what the closure returns.
template <class T>
auto returns_int(T t) -> decltype(do { auto l = [] { return 1; }; do_return l(); }) {
  return t + seven; // int
}
template <class T>
auto returns_double(T t) -> decltype(do { auto l = [] { return 1.5; }; do_return l(); }) {
  return t + 0.25; // double: the value is not truncated
}
static_assert(__is_same(decltype(returns_int(1)), int));
static_assert(__is_same(decltype(returns_double(1)), double));

// A closure that is called with a value, and a closure that is returned.
template <class T>
auto with_argument(T t) -> decltype(do { auto l = [](int x) { return x * 2L; }; do_return l(2); }) {
  return t * 3L; // long
}
static_assert(__is_same(decltype(with_argument(1)), long));

// In an alias template and in a requires-clause.
template <class T> using Alias = decltype(do { auto l = [] { return 'c'; }; do_return l(); });
static_assert(__is_same(Alias<int>, char));

template <class T>
  requires (do { auto l = [](int x) { return x + 1; }; do_return l(1) == 2; })
int selected(T) { return 1; }
template <class T>
  requires (do { auto l = [](int x) { return x + 1; }; do_return l(1) == 3; })
int selected(T) { return 2; }

int main() {
  CHECK(returns_int(3), 10);
  CHECK(static_cast<int>(returns_double(3) * 4), 13); // (3 + 0.25) * 4
  CHECK(static_cast<int>(with_argument(5)), 15);
  CHECK(selected(0), 1);
  return bad != 0;
}
