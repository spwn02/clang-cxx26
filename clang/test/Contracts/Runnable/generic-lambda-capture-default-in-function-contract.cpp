// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// A generic lambda in a function contract that captures a parameter, or the
// result, implicitly ([&], [=]): the capture is not known where the lambda is
// parsed, and is made when its call operator is instantiated. The parameter is
// that of a declarator that is not yet a function (a prototype scope, parented
// to the translation unit), and the result name is not a variable: neither was
// recorded as something that the lambda may capture, so the instantiated lambda
// used what it did not capture, and code generation asserted
// (CodeGenFunction::EmitDeclRefLValue, a reference to a variable of a
// function that is not the one that is emitted), and for the result name
// instantiation did (findInstantiationOf).

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VALUE, VIOLATIONS)                                       \
  do {                                                                        \
    int Before = violations;                                                  \
    int Got = (CALL);                                                         \
    if (Got != (VALUE) || violations - Before != (VIOLATIONS)) {              \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %d with %d violations, wanted %d with "   \
             "%d\n",                                                          \
             __LINE__, #CALL, Got, violations - Before, (VALUE),              \
             (VIOLATIONS));                                                   \
    }                                                                         \
  } while (0)

// A precondition: x is 1, so the predicate holds for q == 3.
int pre_ref(const int q) pre([&](auto x) { return x + q; }(1) == 4) { return q; }
int pre_copy(const int q) pre([=](auto x) { return x + q; }(1) == 4) { return q; }
// The capture is by reference to an object that is read in the lambda only.
int pre_two(const int q, const int p) pre([&](auto x) { return x + q * p; }(1) == 7) { return q + p; }

// A postcondition: the result is 7 (above 5) when q is.
int post_ref(const int q) post(r : [&](auto v) { return v > 5 && r > 5; }(r)) { return q; }
int post_copy(const int q) post(r : [=](auto v) { return v > 5 && r > 5; }(r)) { return q; }
// The result is named in the lambda, and not passed to it.
int post_named(const int q) post(r : [&](auto v) { return v > 0 && r > 5; }(1)) { return q; }

#if __cplusplus >= 202900L
// The lambda in a do-expression that names a parameter.
int do_ref(const int q) pre(do { auto l = [&](auto x) { return x + q; }; do_return l(1) == 4; }) { return q; }
int do_copy(const int q) pre(do { auto l = [=](auto x) { return x + q; }; do_return l(1) == 4; }) { return q; }
#endif

// In a function template, a member, a member of a class template.
template <class T> int tmpl(const T q) pre([&](auto x) { return x + q; }(1) == 4) { return q; }
struct S {
  int m(const int q) pre([&](auto x) { return x + q; }(1) == 4) { return q; }
};
template <class T> struct C {
  int m(const T q) pre([&](auto x) { return x + q; }(1) == 4) { return q; }
};

// A lambda in the lambda: the inner one names a parameter of the function.
int nested(const int q) pre([&](auto x) { return [&](auto y) { return x + y + q; }(1) == 5; }(1)) { return q; }

int main() {
  // 1 + 3 == 4 holds, 1 + 2 == 3 does not.
  EXPECT(pre_ref(3), 3, 0);
  EXPECT(pre_ref(2), 2, 1);
  EXPECT(pre_copy(3), 3, 0);
  EXPECT(pre_copy(2), 2, 1);
  // 1 + 2 * 3 == 7 holds, 1 + 2 * 2 == 5 does not.
  EXPECT(pre_two(2, 3), 5, 0);
  EXPECT(pre_two(2, 2), 4, 1);

  // 7 is above 5, 3 is not: the lambda is violated by both conditions (v and r
  // are the same here), once.
  EXPECT(post_ref(7), 7, 0);
  EXPECT(post_ref(3), 3, 1);
  EXPECT(post_copy(7), 7, 0);
  EXPECT(post_copy(3), 3, 1);
  EXPECT(post_named(7), 7, 0);
  EXPECT(post_named(3), 3, 1);

#if __cplusplus >= 202900L
  EXPECT(do_ref(3), 3, 0);
  EXPECT(do_ref(2), 2, 1);
  EXPECT(do_copy(3), 3, 0);
  EXPECT(do_copy(2), 2, 1);
#endif

  EXPECT(tmpl<int>(3), 3, 0);
  EXPECT(tmpl<int>(2), 2, 1);
  EXPECT(tmpl<long>(3L), 3, 0);
  EXPECT(tmpl<long>(2L), 2, 1);
  S s;
  EXPECT(s.m(3), 3, 0);
  EXPECT(s.m(2), 2, 1);
  C<int> c;
  EXPECT(c.m(3), 3, 0);
  EXPECT(c.m(2), 2, 1);

  // x == 1, y == 1: 1 + 1 + 3 == 5 holds, 1 + 1 + 2 == 4 does not.
  EXPECT(nested(3), 3, 0);
  EXPECT(nested(2), 2, 1);

  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
