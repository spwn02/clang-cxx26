// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// Which alternative of an arm that is an or-pattern with packs
// (`[0, auto&&... r] or [auto&&... r, 2]`) the subject takes, and how many
// elements the pack is: the values are computed by hand, the subjects are read
// at run time, each shape runs at -O0 and -O2. (A match like these that is not
// exhaustive is an error, see SemaCXX/cxx29-match-pack-or-pattern-usefulness.cpp.)

#include <stdio.h>

struct Agg3 { int a, b, c; };
struct Agg1 { int a; };

static volatile int v0 = 0, v1 = 1, v2 = 2, v3 = 3, v5 = 5;
static int bad = 0;
#define CHECK(EXPR, EXPECTED)                                                  \
  do {                                                                         \
    int got = (EXPR);                                                          \
    if (got != (EXPECTED)) {                                                   \
      printf(#EXPR " = %d, expected %d\n", got, (EXPECTED));                   \
      ++bad;                                                                   \
    }                                                                          \
  } while (0)

// The first alternative wins when both match; the size of the pack is the
// number of the elements that are not named.
int first_or_last(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 2] => 10 + static_cast<int>(sizeof...(r));
    case _ => 3;
  };
}

int first_or_last1(Agg1 w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 2] => 10 + static_cast<int>(sizeof...(r));
    case [auto&&... r] => 20 + static_cast<int>(sizeof...(r));
  };
}

// The arm after an or-arm is taken for what the or-arm does not cover.
int after_or(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 2] => 1;
    case [1, 1, 1] => 2;
    case _ => 3;
  };
}

// An or-arm that covers all that is left.
int covers_rest(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] => 1;
    case [1, auto&&... r] or [_, auto&&... r] => 2 + static_cast<int>(sizeof...(r));
  };
}

template <class T> int in_template(T w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 2] => 10 + static_cast<int>(sizeof...(r));
    case _ => 3;
  };
}

int main() {
  CHECK(first_or_last(Agg3{v0, v1, v2}), 12);  // [0, 1, 2]: the first one, r is {1, 2}
  CHECK(first_or_last(Agg3{v1, v1, v2}), 12);  // the second one, r is {1, 1}
  CHECK(first_or_last(Agg3{v0, v0, v0}), 12);
  CHECK(first_or_last(Agg3{v1, v1, v1}), 3);
  CHECK(first_or_last(Agg3{v3, v5, v2}), 12);
  CHECK(first_or_last1(Agg1{v0}), 10);         // r is empty
  CHECK(first_or_last1(Agg1{v2}), 10);
  CHECK(first_or_last1(Agg1{v5}), 21);         // the pack arm: r is {a}
  CHECK(after_or(Agg3{v1, v1, v1}), 2);
  CHECK(after_or(Agg3{v1, v1, v2}), 1);
  CHECK(after_or(Agg3{v1, v2, v1}), 3);
  CHECK(covers_rest(Agg3{v0, v1, v1}), 1);
  CHECK(covers_rest(Agg3{v1, v1, v1}), 4);
  CHECK(in_template(Agg3{v0, v1, v1}), 12);
  CHECK(in_template(Agg3{v1, v1, v1}), 3);
  CHECK(in_template(Agg1{v2}), 10);
  return bad;
}
