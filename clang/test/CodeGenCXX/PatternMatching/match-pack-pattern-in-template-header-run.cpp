// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A match whose handler names the pack of its pattern (`sizeof...(xs)`), in
// the return type of a function template (before the name, after the
// parameters, in the bound of an array it names, in a member template of a
// class template), is expanded where the function is declared, and the
// function is called, converted to a pointer, and its type measured: the type
// of the call stayed dependent for the code generator, and the function was
// not a candidate for the pointer.

#include <stdio.h>

struct Agg3 { int a = 1, b = 2, c = 3; };
struct Agg2 { int a = 1, b = 2; };

template <class T>
auto trailing(T t) -> decltype(match (t) -> int {
  case [auto&&... xs] => sizeof...(xs);
  case _ => 0;
}) {
  return 4;
}

template <class T>
decltype(match (T{}) -> int {
  case [auto&&... xs] => sizeof...(xs);
  case _ => 0;
}) leading(T) {
  return 5;
}

template <class T>
char (*bound(T))[match (T{}) -> int {
  case [auto&&... xs] => sizeof...(xs) + 1;
  case _ => 1;
}] {
  return nullptr;
}

// The bound in a trailing return type, and the result that initializes a
// variable (the deduced type of the variable was the dependent one).
template <class T>
auto trailing_bound(T t) -> int (*)[match (t) -> int {
  case [auto&&... xs] => sizeof...(xs) + 1;
  case _ => 1;
}] {
  return nullptr;
}

template <class C> struct Holder {
  template <class U>
  auto member(U u) -> decltype(match (u) -> int {
    case [auto&&... xs] => sizeof...(xs);
    case _ => 0;
  }) {
    return 6;
  }
};

static volatile int zero = 0;

int main() {
  int bad = 0;
  // The values of the functions: 4, 5, 6.
  if (trailing(Agg3{}) + zero != 4) ++bad;
  if (leading(Agg3{}) + zero != 5) ++bad;
  if (Holder<int>().member(Agg2{}) + zero != 6) ++bad;
  // Their sizes: sizeof(int) for each, and the bounds 4 (three elements and
  // one), 3, 1.
  if (sizeof(trailing(Agg3{})) != sizeof(int)) ++bad;
  if (sizeof(*bound(Agg3{})) != 4) ++bad;
  if (sizeof(*bound(Agg2{})) != 3) ++bad;
  if (sizeof(*bound(7)) != 1) ++bad;
  // The bounds of the trailing return type: 4 and 3 ints, 1 for no pack.
  int (*variable)[4] = trailing_bound(Agg3{});
  auto deduced = trailing_bound(Agg2{});
  auto single = trailing_bound(7);
  if (variable != nullptr) ++bad;
  if (sizeof(*deduced) != 3 * sizeof(int)) ++bad;
  if (sizeof(*single) != sizeof(int)) ++bad;
  // The function as a pointer.
  int (*pointer)(Agg3) = trailing<Agg3>;
  if (pointer(Agg3{}) + zero != 4) ++bad;
  if (bad) printf("%d mismatches\n", bad);
  return bad;
}
