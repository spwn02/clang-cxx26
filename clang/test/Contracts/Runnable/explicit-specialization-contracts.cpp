// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o26
// RUN: %t/o26

// [dcl.contract.func]p3-4: the function-contract-specifiers of the first
// declaration of a function are its contract assertions, and a later
// declaration has the same ones when it has none. [temp.expl.spec]p12: the
// function-contract-specifiers of the declaration of a template have no effect
// on an explicit specialization of the template. The first declaration of an
// explicit specialization is the declaration of the specialization (not the
// template, and not the implicit instantiation that it replaces): its
// specifier was dropped when the definition came later and had none, and the
// specialization was called without a check.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

// Calls the function, and checks the value and the number of violations.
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

// The specialization declares the precondition, its definition omits it.
template <class T> int f(T x) { return 1; }
template <> int f<long>(long x) pre(x > 5);
template <> int f<long>(long x) { return 2; }

// The same, with a declaration in between that omits it too, and a use before
// the definition.
template <class T> int u(T x) { return 1; }
template <> int u<long>(long x) pre(x > 5);
template <> int u<long>(long x);
int call_u(long x) { return u<long>(x); }
template <> int u<long>(long x) { return 3; }

// A member of a class template, specialized.
template <class T> struct A {
  int m(T x) { return 1; }
};
template <> int A<long>::m(long x) pre(x > 5);
template <> int A<long>::m(long x) { return 2; }

// The precondition of the template is not the one of the specialization: it
// has none (the definition of an explicit specialization omits it), so there
// is none to check.
template <class T> int p(T x) pre(x > 100) { return 1; }
template <> int p<long>(long x) { return 2; }

// ... and the specialization that has its own is checked, with the parameters
// of the declaration that defines it, and not the precondition of the template.
template <class T> int q(T x) pre(x > 100) { return 1; }
template <> int q<long>(long x) pre(x > 5);
template <> int q<long>(long x) { return 2; }

// The same specifier on both declarations of the specialization.
template <class T> int r(T x) { return 1; }
template <> int r<long>(long x) pre(x > 5);
template <> int r<long>(long x) pre(x > 5) { return 2; }

// A postcondition with a result name.
template <class T> T s(T x) { return x; }
template <> long s<long>(long x) post(v: v > 5);
template <> long s<long>(long x) { return x; }

int main() {
  // f<long>: 2 whatever the argument; the precondition x > 5 is violated for 3
  // (once), and satisfied for 9.
  EXPECT(f<long>(3), 2, 1);
  EXPECT(f<long>(9), 2, 0);
  // The primary template has no precondition.
  EXPECT(f<int>(3), 1, 0);

  EXPECT(call_u(3), 3, 1);
  EXPECT(call_u(9), 3, 0);
  EXPECT(u<int>(3), 1, 0);

  EXPECT(A<long>().m(3), 2, 1);
  EXPECT(A<long>().m(9), 2, 0);
  EXPECT(A<int>().m(3), 1, 0);

  // p<long> has no precondition: 3 is fine, and 200 too; p<int> has the one
  // of the template, violated for 3.
  EXPECT(p<long>(3), 2, 0);
  EXPECT(p<int>(3), 1, 1);
  EXPECT(p<int>(300), 1, 0);

  // q<long> has x > 5 and not x > 100: 50 is fine for it, 3 is not; q<int> has
  // the one of the template, violated for 50.
  EXPECT(q<long>(50), 2, 0);
  EXPECT(q<long>(3), 2, 1);
  EXPECT(q<int>(50), 1, 1);

  EXPECT(r<long>(3), 2, 1);
  EXPECT(r<long>(9), 2, 0);

  // The result is the argument: 3 violates v > 5, 9 does not.
  EXPECT(static_cast<int>(s<long>(3)), 3, 1);
  EXPECT(static_cast<int>(s<long>(9)), 9, 0);
  EXPECT(s<int>(3), 3, 0);

  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
