// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fno-exceptions %s -o %t
// RUN: %t

// A do-expression with statements of every kind in a contract assertion,
// compiled and run: the code generation asked each child of the predicate
// whether it can throw, and a child that is absent (the init-statement of a
// do-expression, the operand of a do_return, the missing parts of a `for`)
// asserted ("dyn_cast on a non-existent value" in StmtCanThrow), also without
// any `if`. The values and the violations (observe: the evaluation goes on) are
// computed by hand.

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

// No `if`: a local, and the operand of do_return.
int with_local(int q) pre(do { int y = q; do_return y > 0; }) { return q; }
int with_no_local(int q) pre(do { do_return q > 0; }) { return q; }
int with_two_locals(int q) pre(do { int a = q; int b = a + 1; do_return b > a && a > 0; }) { return q; }

int with_if(int q) {
  contract_assert(do { if (q > 0) { do_return q > 1; } do_return false; });
  return q;
}
int with_if_else(int q) {
  contract_assert(do { if (q > 0) do_return q > 1; else do_return q < -1; });
  return q;
}
int with_for(int q) {
  contract_assert(do { int s = 0; for (int i = 0; i < q; ++i) s += i; do_return s > 3; });
  return q;
}
int with_for_no_parts(int q) {
  contract_assert(do { int n = 0; for (;;) { if (++n > q) break; } do_return n > 2; });
  return q;
}
int with_while(int q) {
  contract_assert(do { int n = q; while (n > 10) n -= 10; do_return n > 2; });
  return q;
}
int with_switch(int q) {
  contract_assert(do { switch (q) { case 1: do_return false; case 2: do_return true; default: do_return q > 5; } });
  return q;
}
int with_do_while(int q) {
  contract_assert(do { int n = 0; do { n += 2; } while (n < q); do_return n > 4; });
  return q;
}
int with_empty_statement(int q) {
  contract_assert(do { ; do_return q > 0; });
  return q;
}
int with_nested_do(int q) {
  contract_assert(do { int y = do { do_return q * 2; }; do_return y > 4; });
  return q;
}

// A predicate that calls a function that throws, in a do-expression, when
// exceptions are enabled.
#if __cpp_exceptions
int may_throw(int q) { if (q == 7) throw 7; return q; }
int with_throwing_call(int q) {
  contract_assert(do { int y = may_throw(q); do_return y > 0; });
  return q;
}
#endif

int main() {
  EXPECT(with_local(3), 3, 0);
  EXPECT(with_local(-3), -3, 1);
  EXPECT(with_no_local(3), 3, 0);
  EXPECT(with_no_local(0), 0, 1);
  EXPECT(with_two_locals(3), 3, 0);
  EXPECT(with_two_locals(0), 0, 1);

  EXPECT(with_if(5), 5, 0);
  EXPECT(with_if(1), 1, 1);
  EXPECT(with_if(-1), -1, 1);
  EXPECT(with_if_else(5), 5, 0);
  EXPECT(with_if_else(-5), -5, 0);
  EXPECT(with_if_else(1), 1, 1);
  EXPECT(with_if_else(-1), -1, 1);

  // 0 + 1 + 2 = 3, not > 3; 0 + 1 + 2 + 3 = 6.
  EXPECT(with_for(3), 3, 1);
  EXPECT(with_for(4), 4, 0);
  // n counts up to q + 1: 3 > 2 for q = 2, 2 > 2 for q = 1.
  EXPECT(with_for_no_parts(2), 2, 0);
  EXPECT(with_for_no_parts(1), 1, 1);
  // 25 -> 15 -> 5; 5 > 2. 20 -> 10; 10 > 2. 12 -> 2; 2 > 2 is false.
  EXPECT(with_while(25), 25, 0);
  EXPECT(with_while(20), 20, 0);
  EXPECT(with_while(12), 12, 1);
  EXPECT(with_switch(1), 1, 1);
  EXPECT(with_switch(2), 2, 0);
  EXPECT(with_switch(9), 9, 0);
  EXPECT(with_switch(3), 3, 1);
  // 2, 4, 6 ... for q = 5: n = 6; for q = 3: n = 4.
  EXPECT(with_do_while(5), 5, 0);
  EXPECT(with_do_while(3), 3, 1);
  EXPECT(with_empty_statement(1), 1, 0);
  EXPECT(with_empty_statement(-1), -1, 1);
  EXPECT(with_nested_do(3), 3, 0);
  EXPECT(with_nested_do(2), 2, 1);

#if __cpp_exceptions
  EXPECT(with_throwing_call(3), 3, 0);
  EXPECT(with_throwing_call(-3), -3, 1);
  // The predicate exits via an exception: a violation, the evaluation goes on.
  EXPECT(with_throwing_call(7), 7, 1);
#endif

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
