// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A match (or a do-expression) in the signature of a function template, whose
// patterns declare variables, is the same signature in a redeclaration, in the
// out-of-line definition of a member and in an explicit instantiation: the
// variables of the match are the declarations of a function of its own, and
// two of them were never the same entity (the redeclaration was another
// template, the call ambiguous, the out-of-line definition "does not match any
// declaration", the explicit instantiation asserted). Two signatures whose
// matches differ in the code stay different templates. The values are computed
// by hand, each shape runs at -O0 and -O2.

#include <stdio.h>

struct Agg3 {
  int a = 1, b = 2, c = 3;
};

static volatile int six = 6;
static int bad = 0;
#define CHECK(EXPR, EXPECTED)                                                  \
  do {                                                                         \
    int got = (EXPR);                                                          \
    if (got != (EXPECTED)) {                                                   \
      printf(#EXPR " = %d, expected %d\n", got, (EXPECTED));                   \
      ++bad;                                                                   \
    }                                                                          \
  } while (0)

// A declaration, and its definition.
template <class T>
auto structured(T t) -> decltype(match (t) -> int { case [int a, int b, int c] => a; case _ => 0; });
template <class T>
auto structured(T t) -> decltype(match (t) -> int { case [int a, int b, int c] => a; case _ => 0; }) { return 4 + six; }

// With a pack in the pattern.
template <class T>
auto packed(T t) -> decltype(match (t) -> int { case [auto&&... xs] => sizeof...(xs); case _ => 0; });
template <class T>
auto packed(T t) -> decltype(match (t) -> int { case [auto&&... xs] => sizeof...(xs); case _ => 0; }) { return 5 + six; }

// The same for a do-expression that declares a variable.
template <class T>
auto declared(T t) -> decltype(do { auto q = t; do_return q; });
template <class T>
auto declared(T t) -> decltype(do { auto q = t; do_return q; }) { return t + six; }

// An out-of-line definition of a member template.
struct K {
  template <class T>
  auto member(T t) const -> decltype(match (t) -> long { case int q => q; case _ => 0; });
};
template <class T>
auto K::member(T t) const -> decltype(match (t) -> long { case int q => q; case _ => 0; }) { return 7 + six; }

// Explicit instantiations (a declaration, and a definition, of each).
template int structured<Agg3>(Agg3);
template int packed<Agg3>(Agg3);

// Two signatures that differ in what the match does are two templates: each
// is defined once (the same template defined twice is an error).
template <class T>
auto distinct(T t) -> decltype(match (t) -> int { case int q => q; case _ => 0; }) { return 1; }
template <class T>
auto distinct(T t, int = 0) -> decltype(match (t) -> int { case int q => q + 1; case _ => 0; }) { return 2; }

int main() {
  CHECK(structured(Agg3{}), 10);
  CHECK(packed(Agg3{}), 11);
  CHECK(declared(3), 9);
  CHECK(static_cast<int>(K{}.member(1)), 13);
  return bad != 0;
}
