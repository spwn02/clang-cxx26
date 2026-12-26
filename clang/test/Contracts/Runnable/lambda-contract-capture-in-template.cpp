// RUN: %clangxx -std=c++26 %s -o %t -fcontract-evaluation-semantic=observe
// RUN: %t
// RUN: %clangxx -std=c++26 -O2 %s -o %t -fcontract-evaluation-semantic=observe
// RUN: %t
// RUN: %clangxx -std=c++29 %s -o %t -fcontract-evaluation-semantic=observe
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t -fcontract-evaluation-semantic=observe
// RUN: %t

// The contract specifier of a lambda in a template that names a capture of the
// lambda, run: the specifier is substituted with the lambda, the captured
// value is the one of the instantiation, a violation is reported by the
// handler (observe: the evaluation goes on) exactly when the predicate is
// false, and the contract of a generic lambda is not lost. See
// contract-lambda-capture-in-template.cpp (in the parent directory) for the
// same cases checked in constant expressions.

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

// A capture by copy, by reference, a capture default, an init-capture.
template <class T> int copy(T, int arg) {
  int n = 3;
  auto l = [n](int a) pre(a > n) { return a + n; };
  return l(arg);
}
template <class T> int ref(T, int arg) {
  int n = 3;
  auto l = [&n](int a) pre(a > n) { return a + n; };
  return l(arg);
}
template <class T> int default_copy(T, int arg) {
  int n = 3;
  auto l = [=](int a) pre(a > n) { return a * n; };
  return l(arg);
}
template <class T> int default_ref(T, int arg) {
  int n = 3;
  auto l = [&](int a) pre(a > n) { return a - n; };
  return l(arg);
}
template <class T> int init_capture(T, int arg) {
  int n = 3;
  auto l = [m = n + 1](int a) pre(a < m) { return m - a; };
  return l(arg);
}
// A postcondition with a result name, and a parameter of the enclosing function.
template <class T> int post_result(T p, int arg) {
  int n = 3;
  auto l = [n, p](int a) post(r : r > n + p) { return a + n + p; };
  return l(arg);
}
// A generic lambda.
template <class T, class A> A generic(T, A arg) {
  int n = 3;
  auto l = [n](auto a) pre(a > n) { return a + n; };
  return l(arg);
}
template <class T, class A> A generic_post(T, A arg) {
  int n = 3;
  auto l = [n](auto a) post(r : r > n) { return a + n; };
  return l(arg);
}
// A lambda that outlives the instantiation that made it.
template <class T> auto make(T) {
  int n = 3;
  return [n](int a) pre(a > n) { return a + n; };
}
template <class T> auto make_generic(T) {
  int n = 3;
  return [n](auto a) pre(a > n) { return a + n; };
}
template <class T> auto make_init(T) {
  int n = 3;
  return [m = n + 1](auto a) pre(a < m) { return m - a; };
}
// Nested lambdas.
template <class T> int nested(T, int arg) {
  int n = 3;
  auto outer = [n](int a) pre(a > 0) {
    auto inner = [n, a](int b) pre(b > n + a) { return b - n - a; };
    return inner(10);
  };
  return outer(arg);
}
// A capture of 'this' in a member of a class template, and a member template.
template <class T> struct W {
  int base = 10;
  int by_this(int arg) const {
    auto l = [this](int a) pre(a > base) { return a + base; };
    return l(arg);
  }
  template <class U> int member_template(U u, int arg) const {
    auto l = [this, u](auto a) pre(a > base + u) { return a + base + u; };
    return l(arg);
  }
};

int main() {
  // Each lambda is called with an argument that satisfies the precondition (the
  // result is computed from the captured value, no violation), and with one that
  // does not (a violation; the call is evaluated all the same).
  EXPECT(copy(1, 4), 7, 0);            // 4 > 3: 4 + 3
  EXPECT(copy(1, 2), 5, 1);            // 2 > 3 is false
  EXPECT(copy(1L, 4), 7, 0);
  EXPECT(ref('c', 4), 7, 0);
  EXPECT(ref('c', 3), 6, 1);           // 3 > 3 is false
  EXPECT(default_copy(1, 4), 12, 0);   // 4 > 3: 4 * 3
  EXPECT(default_copy(1, 1), 3, 1);
  EXPECT(default_ref(1, 10), 7, 0);    // 10 - 3
  EXPECT(default_ref(1, -4), -7, 1);
  EXPECT(init_capture(1, 3), 1, 0);    // m = 4: 3 < 4: 4 - 3
  EXPECT(init_capture(1, 5), -1, 1);   // 5 < 4 is false: 4 - 5
  EXPECT(post_result(2, 1), 6, 0);     // 1 + 3 + 2 = 6 > 3 + 2
  EXPECT(post_result(2, -1), 4, 1);    // 4 > 5 is false
  EXPECT(generic(1, 4), 7, 0);         // the contract of a generic lambda
  EXPECT(generic(1, 2), 5, 1);
  EXPECT(generic(1, 4L), 7L, 0);
  EXPECT(generic(1, 2L), 5L, 1);
  EXPECT(generic(1, 4.5), 7.5, 0);
  EXPECT(generic(1, 2.5), 5.5, 1);
  EXPECT(generic_post(1, 1), 4, 0);    // 4 > 3
  EXPECT(generic_post(1, -1), 2, 1);   // 2 > 3 is false
  EXPECT(generic_post(1, 1.5), 4.5, 0);

  auto m = make(1);
  EXPECT(m(4), 7, 0);
  EXPECT(m(1), 4, 1);
  auto mg = make_generic(1);
  EXPECT(mg(4), 7, 0);
  EXPECT(mg(1), 4, 1);
  EXPECT(mg(4L), 7L, 0);
  EXPECT(mg(0.5), 3.5, 1);
  auto mi = make_init(1);              // m = 4
  EXPECT(mi(1), 3, 0);
  EXPECT(mi(7), -3, 1);
  EXPECT(mi(1.5), 2.5, 0);

  EXPECT(nested(1, 1), 6, 0);          // inner: 10 > 3 + 1: 10 - 3 - 1
  EXPECT(nested(1, 8), -1, 1);         // inner: 10 > 3 + 8 is false: 10 - 3 - 8

  W<int> w;
  EXPECT(w.by_this(11), 21, 0);        // 11 > 10: 11 + 10
  EXPECT(w.by_this(10), 20, 1);
  EXPECT(w.member_template(2, 20), 32, 0); // 20 > 10 + 2: 20 + 10 + 2
  EXPECT(w.member_template(2, 12), 24, 1); // 12 > 12 is false
  EXPECT(w.member_template(2.0, 20), 32.0, 0);

  // A second instantiation has a capture of its own.
  EXPECT(copy(1, 4) + copy('a', 4), 14, 0);

  return failed;
}
