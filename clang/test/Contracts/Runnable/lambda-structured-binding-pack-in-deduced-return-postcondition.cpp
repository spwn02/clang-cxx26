// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// A lambda-expression in a postcondition of a function template whose return
// type is deduced, that declares a pack of structured bindings of the result
// ('auto [...xs] = r'), and names it in a fold expression: the lambda-expression
// is built again when the type of the result is known, and the fold expression
// that names the pack was left as it was written (the code generator reached
// an expression of a type that was not deduced). It is expanded with the
// elements of the pack of the declaration that is made again.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VIOLATIONS)                                              \
  do {                                                                        \
    int Before = violations;                                                  \
    (void)(CALL);                                                             \
    if (violations - Before != (VIOLATIONS)) {                                \
      ++failed;                                                               \
      printf("FAIL line %d: %s: %d violations, wanted %d\n", __LINE__,        \
             #CALL, violations - Before, (VIOLATIONS));                       \
    }                                                                         \
  } while (0)

struct P { int a, b; };
struct Q { int a, b, c; };

template <class T> auto sum(const T q)
    post(r : [&] { auto [...xs] = r; return (xs + ... + 0) > 0; }()) { return q; }

// The elements are used one by one.
template <class T> auto all(const T q)
    post(r : [&] { auto [...xs] = r; return ((xs > 0) && ...); }()) { return q; }

// A result whose type is known is what it was.
template <class T> T known(const T q)
    post(r : [&] { auto [...xs] = r; return (xs + ... + 0) > 0; }()) { return q; }

int main() {
  P p{1, 2}, n{-1, -2}, m{-1, 2};
  Q q{1, 2, 3}, nq{-1, -2, -3};
  EXPECT(sum(p), 0);
  EXPECT(sum(n), 1);
  EXPECT(sum(q), 0);
  EXPECT(sum(nq), 1);
  EXPECT(all(p), 0);
  EXPECT(all(m), 1);
  EXPECT(all(q), 0);
  EXPECT(known(p), 0);
  EXPECT(known(n), 1);
  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
