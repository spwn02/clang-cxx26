// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// A lambda in the postcondition of a function whose return type is deduced from
// its body names the result by copy ([r], [=], an init-capture of it): the
// result has the type that is deduced, which the closure type has a member of.
// The closure type could not be laid out where the contract is instantiated
// with the type still unknown (a function template, a member of a class
// template, a member template, a generic lambda in the predicate), and asserted
// (ASTContext::getASTRecordLayout). The lambda is built again with the type.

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

// Not a template.
auto plain(int a) post(r : [r] { return r > 0; }()) { return a; }
auto plain_default(int a) post(r : [=] { return r > 0; }()) { return a; }
auto plain_init(int a) post(r : [x = r] { return x > 0; }()) { return a; }
auto plain_ref(int a) post(r : [&] { return r > 0; }()) { return a; }
// The result is not named by the lambda, but by what it is called with.
auto plain_arg(int a) post(r : [](int v) { return v > 0; }(r)) { return a; }

// A function template.
template <class T> auto tmpl(T a) post(r : [r] { return r > 0; }()) { return a; }
template <class T> auto tmpl_default(T a) post(r : [=] { return r > 0; }()) { return a; }

// A member of a class template, and a member template.
template <class T> struct A {
  auto m(T a) post(r : [r] { return r > 0; }()) { return a; }
  template <class U> auto n(U a) post(r : [=] { return r > 0; }()) { return a; }
};

// A generic lambda in the predicate, that the result is passed to.
auto generic(int a) post(r : [](auto v) { return v > 0; }(r)) { return a; }
auto generic_capture(int a) post(r : [r](auto v) { return v > 0 && r > 0; }(r)) { return a; }

// The result copied is the one that the function returns: 5 is positive, -5 is
// not (one violation); a long result is a long.
auto wide(long a) post(r : [r] { return r > 100000000000L; }()) { return a; }

int main() {
  EXPECT(plain(5), 5, 0);
  EXPECT(plain(-5), -5, 1);
  EXPECT(plain_default(5), 5, 0);
  EXPECT(plain_default(-5), -5, 1);
  EXPECT(plain_init(5), 5, 0);
  EXPECT(plain_init(-5), -5, 1);
  EXPECT(plain_ref(5), 5, 0);
  EXPECT(plain_ref(-5), -5, 1);
  EXPECT(plain_arg(5), 5, 0);
  EXPECT(plain_arg(-5), -5, 1);

  EXPECT(tmpl(5), 5, 0);
  EXPECT(tmpl(-5), -5, 1);
  EXPECT(static_cast<int>(tmpl(5L)), 5, 0);
  EXPECT(tmpl_default(5), 5, 0);
  EXPECT(tmpl_default(-5), -5, 1);

  A<int> a;
  EXPECT(a.m(5), 5, 0);
  EXPECT(a.m(-5), -5, 1);
  EXPECT(a.n(5), 5, 0);
  EXPECT(a.n(-5), -5, 1);
  EXPECT(a.n(5L) == 5L, 1, 0);
  EXPECT(a.n(-5L) == -5L, 1, 1);

  EXPECT(generic(5), 5, 0);
  EXPECT(generic(-5), -5, 1);
  EXPECT(generic_capture(5), 5, 0);
  EXPECT(generic_capture(-5), -5, 1);

  // 5 is not greater than 10^11: the postcondition is violated; the value is a
  // long that holds more than an int does.
  EXPECT(wide(5L) == 5L, 1, 1);
  EXPECT(wide(300000000000L) == 300000000000L, 1, 0);

  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
