// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fno-exceptions %s -o %t
// RUN: %t

// A contract_assert in a statement of the predicate of another contract
// assertion (a do-expression), run: the nested assertion is evaluated when the
// outer predicate is, each one reports its own violation (observe: the
// evaluation goes on), the value of the outer predicate is not that of the
// nested assertion. The nested contract_assert asserted in
// Sema::PushContractScope (it was pushed in the context of the outer one, in
// the same function scope) and in CodeGenFunction::EmitContractStmt (a
// contract is being emitted). The values and the violations are computed by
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

// In the body of a function.
int in_body(int q) {
  contract_assert(do { contract_assert(q > 0); do_return q > 5; });
  return q;
}
int in_body_twice(int q) {
  contract_assert(do { contract_assert(do { contract_assert(q > 0); do_return q > 1; }); do_return q > 2; });
  return q;
}
// Before and after the nested one, in the same predicate.
int in_body_sequence(int q) {
  contract_assert(do {
    contract_assert(q != 1);
    contract_assert(q != 2);
    do_return q != 3;
  });
  return q;
}
// A variable of the outer predicate, used by the nested assertion.
int in_body_variable(int q) {
  contract_assert(do { int y = q * 2; contract_assert(y > 4); do_return y > 8; });
  return q;
}

// In the predicate of a function contract specifier.
int in_match(int q) pre(match (q) { case int w => do { contract_assert(w > 0); do_return true; }; }) { return q; }
int in_do(int q) pre(do { contract_assert(q > 0); do_return q > 5; }) { return q; }
int in_post(int q) post(r : do { contract_assert(r > 0); do_return r > 5; }) { return q; }
// A function with another one in the predicate, whose body has an assertion.
int helper(int a) { contract_assert(a > 0); return a; }
int calls_helper(int q) pre(helper(q) > 5) { return q; }

// A lambda in the predicate, whose body has an assertion.
int in_lambda(int q) pre([q] { contract_assert(q > 0); return q > 5; }()) { return q; }

// A member, a template.
struct S {
  int m(int q) pre(do { contract_assert(q > 0); do_return q > 5; }) { return q; }
};
template <class T>
T tf(T q) pre(do { contract_assert(q > 0); do_return q > 5; }) { return q; }
template <class T>
T tb(T q) {
  contract_assert(do { contract_assert(q > 0); do_return q > 5; });
  return q;
}

int main() {
  // The nested assertion holds and the outer one holds / does not.
  EXPECT(in_body(7), 7, 0);
  EXPECT(in_body(3), 3, 1);
  // Both fail.
  EXPECT(in_body(-1), -1, 2);

  EXPECT(in_body_twice(3), 3, 0);
  // The outermost: 2 > 2 is false.
  EXPECT(in_body_twice(2), 2, 1);
  // The middle and the outermost.
  EXPECT(in_body_twice(1), 1, 2);
  // The three.
  EXPECT(in_body_twice(-1), -1, 3);

  EXPECT(in_body_sequence(0), 0, 0);
  EXPECT(in_body_sequence(1), 1, 1);
  EXPECT(in_body_sequence(2), 2, 1);
  EXPECT(in_body_sequence(3), 3, 1);

  // y = 2 * q: y > 4 for q = 3, y > 8 for q = 5.
  EXPECT(in_body_variable(5), 5, 0);
  EXPECT(in_body_variable(3), 3, 1);
  EXPECT(in_body_variable(2), 2, 2);

  // The assertion of the match holds for w > 0; the predicate is true.
  EXPECT(in_match(3), 3, 0);
  EXPECT(in_match(-3), -3, 1);
  EXPECT(in_match(0), 0, 1);

  EXPECT(in_do(7), 7, 0);
  EXPECT(in_do(3), 3, 1);
  EXPECT(in_do(-3), -3, 2);

  EXPECT(in_post(7), 7, 0);
  EXPECT(in_post(3), 3, 1);
  EXPECT(in_post(-3), -3, 2);

  // helper(3): its assertion holds; 3 > 5 does not. helper(-3): both.
  EXPECT(calls_helper(7), 7, 0);
  EXPECT(calls_helper(3), 3, 1);
  EXPECT(calls_helper(-3), -3, 2);

  EXPECT(in_lambda(7), 7, 0);
  EXPECT(in_lambda(3), 3, 1);
  EXPECT(in_lambda(-3), -3, 2);

  EXPECT(S().m(7), 7, 0);
  EXPECT(S().m(-7), -7, 2);
  EXPECT(tf(7), 7, 0);
  EXPECT(tf(-7L), -7L, 2);
  EXPECT(tf(3.5), 3.5, 1);
  EXPECT(tb(7), 7, 0);
  EXPECT(tb(-7L), -7L, 2);
  EXPECT(tb(3.5), 3.5, 1);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
