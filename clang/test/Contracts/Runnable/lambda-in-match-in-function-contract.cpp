// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t
// RUN: %t

// A lambda that captures a parameter of a function (or the result, or the
// variable of the match) in the predicate of a function contract specifier,
// where the predicate is a match or a do-expression, run: the predicate is
// evaluated where the function is called, the lambda holds the value that the
// parameter had, and a violation is reported by the handler (observe: the
// evaluation goes on) exactly when the predicate is false. The values and the
// violations are computed by hand. The lambda asserted in
// Sema::tryCaptureVariable when it captured a parameter in the hidden context
// of a match (the function does not exist where the specifier is parsed), and
// the explicit capture in a do-expression was dropped.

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

// Captured by copy, explicitly.
int by_copy(int q) pre(match (q) { case 0 => false; case int w => [q]{ return q > 0; }(); }) { return q * 2; }
// Captured by reference, implicitly: the capture is const (the parameter is
// outside of the assertion), and it is the parameter.
int by_ref(int q) pre(match (q) { case 0 => false; case int w => [&]{ return q > 4; }(); }) { return q + 1; }
// Captured by copy, by default.
int by_default_copy(int q) pre(match (q) { case 0 => false; case int w => [=]{ return q > 4; }(); }) { return q - 1; }
// The pattern variable, with the parameter.
int with_variable(int q) pre(match (q * 2) { case int w => [q, w]{ return w == q * 2 && q > 0; }(); }) { return q; }
// A lambda that takes the variable as an argument.
int with_argument(int q) pre(match (q) { case int w => [](int a) { return a > 2; }(w); }) { return q; }
// A lambda in a lambda.
int nested(int q) pre(match (q) { case int w => [q]{ return [q]{ return q > 1; }(); }(); }) { return q; }
// The result, the variable and the parameter in a postcondition.
int result(const int q) post(r : match (r) { case int w => [r, w, q]{ return r == w && r == q && r > 0; }(); }) { return q; }
// In a do-expression: the explicit capture was dropped.
int in_do(int q) pre(do { do_return [q]{ return q > 1; }(); }) { return q + 1; }
int in_do_ref(int q) pre(do { do_return [&]{ return q > 1; }(); }) { return q + 2; }

// A function in a namespace, a member, a member of a class template, a
// function template.
namespace N {
int f(int q) pre(match (q) { case int w => [q]{ return q > 0; }(); }) { return q; }
}
struct S {
  int m(int q) pre(match (q) { case int w => [q, this]{ return q > 0 && this != nullptr; }(); }) { return q; }
  int n(this S &, int q) pre(match (q) { case int w => [&]{ return q > 0; }(); }) { return q; }
  static int s(int q) pre(match (q) { case int w => [q]{ return q > 0; }(); }) { return q; }
};
template <class T>
struct TS {
  T m(T q) pre(match (q) { case 0 => false; case T w => [q]{ return q > 0; }(); }) { return q; }
};
template <class T>
T tf(T q) pre(match (q) { case 0 => false; case T w => [q]{ return q > 0; }(); }) { return q; }

int main() {
  EXPECT(by_copy(5), 10, 0);
  EXPECT(by_copy(-3), -6, 1);
  EXPECT(by_copy(0), 0, 1);

  // 5 > 4: held; 4 > 4: violated; 0: the first case.
  EXPECT(by_ref(5), 6, 0);
  EXPECT(by_ref(4), 5, 1);
  EXPECT(by_ref(0), 1, 1);

  EXPECT(by_default_copy(6), 5, 0);
  EXPECT(by_default_copy(2), 1, 1);

  // w is 2 * q: for q = 3, 6 == 6 and 3 > 0; for q = -2, -4 == -4 and -2 > 0
  // is false.
  EXPECT(with_variable(3), 3, 0);
  EXPECT(with_variable(-2), -2, 1);

  EXPECT(with_argument(3), 3, 0);
  EXPECT(with_argument(2), 2, 1);

  EXPECT(nested(2), 2, 0);
  EXPECT(nested(1), 1, 1);

  EXPECT(result(4), 4, 0);
  EXPECT(result(-1), -1, 1);

  EXPECT(in_do(2), 3, 0);
  EXPECT(in_do(1), 2, 1);
  EXPECT(in_do_ref(2), 4, 0);
  EXPECT(in_do_ref(1), 3, 1);

  EXPECT(N::f(1), 1, 0);
  EXPECT(N::f(-1), -1, 1);

  S s;
  EXPECT(s.m(1), 1, 0);
  EXPECT(s.m(0), 0, 1);
  EXPECT(s.n(2), 2, 0);
  EXPECT(s.n(-2), -2, 1);
  EXPECT(S::s(7), 7, 0);
  EXPECT(S::s(-7), -7, 1);

  EXPECT(TS<int>().m(3), 3, 0);
  EXPECT(TS<int>().m(-3), -3, 1);
  EXPECT(TS<int>().m(0), 0, 1);
  EXPECT(TS<long>().m(3L), 3L, 0);

  EXPECT(tf(8), 8, 0);
  EXPECT(tf(-8), -8, 1);
  EXPECT(tf(0), 0, 1);
  EXPECT(tf(2.5), 2.5, 0);

  if (failed)
    return 1;
  puts("ok");
  return 0;
}
