// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o26
// RUN: %t/o26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// A lambda-expression in the postcondition of a lambda-expression (which
// declares the result name, of a type that is not known until the lambda has
// its body) whose trailing return type names its own parameter
// ('[&](int y) -> decltype(y) { ... }'). The contract of the outer lambda is
// built again when the type of its result is known, and the parameter of the
// inner lambda was the one of the lambda that was parsed, declared in its call
// operator: a context that none of the ones that enclose the use is, so that
// the walk of the scopes of the lambdas for the capture of it did not end (an
// assertion, or a read past the first scope).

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

// The postcondition of the lambda holds when 'x - 5 > 0': the result is x.
int generic(const int q)
    pre([&](const auto x)
            post(s : [&](int y) -> decltype(y + s) { return y + s; }(-5) > 0) {
              return x;
            }(q) > 0) {
  return q;
}

int plain(const int q)
    pre([&](const int x)
            post(s : [&](int y) -> decltype(y + s) { return y + s; }(-5) > 0) {
              return x;
            }(q) > 0) {
  return q;
}

// The parameter alone in the trailing return type.
int alone(const int q)
    pre([&](const int x)
            post(s : [&](int y) -> decltype(y) { return y + s; }(-5) > 0) {
              return x;
            }(q) > 0) {
  return q;
}

namespace N {
int in_namespace(const int q)
    pre([&](const auto x)
            post(s : [&](int y) -> decltype(y + s) { return y + s; }(-5) > 0) {
              return x;
            }(q) > 0) {
  return q;
}
} // namespace N

template <class T>
T in_template(const T q)
    pre([&](const auto x)
            post(s : [&](int y) -> decltype(y + s) { return y + s; }(-5) > 0) {
              return x;
            }(q) > 0) {
  return q;
}

int main() {
  // q = 10: the postcondition and the precondition hold.
  EXPECT(generic(10), 0);
  EXPECT(plain(10), 0);
  EXPECT(alone(10), 0);
  EXPECT(N::in_namespace(10), 0);
  EXPECT(in_template(10), 0);
  // q = 3: 3 - 5 > 0 is false, 3 > 0 holds: the postcondition is violated.
  EXPECT(generic(3), 1);
  EXPECT(plain(3), 1);
  EXPECT(alone(3), 1);
  EXPECT(N::in_namespace(3), 1);
  EXPECT(in_template(3), 1);
  // q = -1: both are violated.
  EXPECT(generic(-1), 2);
  EXPECT(plain(-1), 2);
  EXPECT(alone(-1), 2);
  EXPECT(N::in_namespace(-1), 2);
  EXPECT(in_template(-1), 2);
  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
