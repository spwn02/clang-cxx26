// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fno-exceptions %s -o %t
// RUN: %t

// A contract_assert in the body of a do-expression (or of a match) that is not
// in a function (a variable template, a default argument and a default member
// initializer of a template: the body has a hidden function of its own), run:
// the assertion is evaluated when the body is, each time, and reports a
// violation exactly when it does not hold (observe: the evaluation goes on).
// The assertion in a template was rebuilt by TreeTransform::TransformContractStmt,
// which asserted that the function-level context is a function (the hidden
// function is skipped by Sema::getFunctionLevelDeclContext) when the
// template was instantiated. The values and the violations are computed by
// hand.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VALUE, VIOLATIONS)                                       \
  do {                                                                        \
    int Before = violations;                                                  \
    auto Got = (CALL);                                                        \
    if (!(Got == (VALUE)) || violations - Before != (VIOLATIONS)) {           \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %g with %d violations, wanted %g with "   \
             "%d\n",                                                          \
             __LINE__, #CALL, (double)Got, violations - Before,               \
             (double)(VALUE), (VIOLATIONS));                                  \
    }                                                                         \
  } while (0)

__attribute__((noinline)) int rt(int X) { return X; }

// A variable template: the variable is initialized when the program starts
// (the violations of that are before main).
template <class T> T vt = do { int y = rt(1); contract_assert(y > 0); do_return T(y); };
template <class T> T vt_fails = do { int y = rt(-1); contract_assert(y > 0); do_return T(y); };
template <class T> T vt_match = match (rt(3)) -> T {
  case int q => do { contract_assert(q > 5); do_return T(q); };
};

// A default argument of a function template: evaluated at each call.
template <class T> T dflt(T x = do { int y = rt(4); contract_assert(y > 5); do_return T(y); }) {
  return x;
}

// A default member initializer of a class template: evaluated by each
// constructor that does not give it.
template <class T> struct S {
  T m = do { int y = rt(2); contract_assert(y == 2); do_return T(y); };
  T n = do { int y = rt(2); contract_assert(y == 3); do_return T(y); };
};

// Not a template.
int plain = do { int y = rt(1); contract_assert(y > 5); do_return y; };

int main() {
  // vt<int> holds, vt_fails<int> does not (-1 > 0), vt_match<int> does not
  // (3 > 5), and neither does plain (1 > 5): three violations before main, and
  // the values are 1, -1, 3 and 1.
  if (violations != 3 || vt<int> != 1 || vt_fails<int> != -1 ||
      vt_match<int> != 3 || plain != 1) {
    ++failed;
    printf("FAIL: at start: %d violations, %d %d %d %d\n", violations, vt<int>,
           vt_fails<int>, vt_match<int>, plain);
  }
  // The default argument: 4 > 5 is false, each call reports one violation.
  EXPECT(dflt<int>(), 4, 1);
  EXPECT(dflt<int>(), 4, 1);
  EXPECT(dflt<int>(9), 9, 0);
  EXPECT(dflt<long>(), 4, 1);
  // The members: m holds (2 == 2), n does not (2 == 3): one violation for each
  // object that is default constructed.
  {
    int Before = violations;
    S<int> A;
    S<long> B;
    if (A.m != 2 || A.n != 2 || B.m != 2 || B.n != 2 || violations - Before != 2) {
      ++failed;
      printf("FAIL: members: %d %d %d %d, %d violations\n", A.m, A.n, (int)B.m, (int)B.n, violations - Before);
    }
  }
  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
