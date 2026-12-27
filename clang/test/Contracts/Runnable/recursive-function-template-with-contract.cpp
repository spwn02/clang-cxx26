// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=ignore -DSEM_IGNORE %s -o %t/ignore
// RUN: %t/ignore
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -DSEM_OBSERVE %s -o %t/observe
// RUN: %t/observe
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=enforce %s -o %t/enforce
// RUN: %t/enforce
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=quick_enforce %s -o %t/quick
// RUN: %t/quick
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -DSEM_OBSERVE -O2 %s -o %t/observe29
// RUN: %t/observe29

// The specialization of a function template that calls itself (a recursive call
// in its own body) when its definition is instantiated before the first
// reference to it from outside: for the deduction of the return type, or by an
// explicit instantiation. The reference in the body asked for the specifier of
// the function while the scope of the definition already held its parameters,
// and the second declaration of them asserted (LocalInstantiationScope::
// InstantiatedLocal: "Instantiated local in inner and outer scopes"). The
// specifier is instantiated when the body is done.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

// A call that does not satisfy the contract is made only when the semantic
// does not end the program: ignore does not evaluate the predicate (no
// violation), observe reports it and goes on.
#if defined(SEM_IGNORE)
#define VIOLATING_CALLS 1
#define V(N) 0
#elif defined(SEM_OBSERVE)
#define VIOLATING_CALLS 1
#define V(N) N
#else
#define VIOLATING_CALLS 0
#define V(N) 0
#endif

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

// The factorial: the return type is deduced, so the definition is instantiated
// by the call that needs the type, which is the first reference.
template <class T> auto fact(const T x) pre(x > 0) {
  if (x <= 1)
    return 1;
  return x * fact(x - 1);
}
// The result is named in the postcondition: its type is the deduced one.
template <class T> auto fact_post(const T x) post(r : r > 0) {
  if (x <= 1)
    return 1;
  return x * fact_post(x - 1);
}
// A postcondition that does not hold for the result of the last call.
template <class T> auto sum_to(const T x) post(r : r >= 0) {
  if (x <= 0)
    return -1;
  return x + sum_to(x - 1);
}
// A return type that is not deduced, instantiated explicitly.
template <class T> int fact_int(const T x) pre(x > 0) {
  if (x <= 1)
    return 1;
  return x * fact_int(x - 1);
}
template int fact_int<int>(const int);
template int fact_int<short>(const short);

struct M {
  // A member of a class (not a template), a member template, and a member of a
  // class template.
  template <class T> auto fact(const T x) pre(x > 0) {
    if (x <= 1)
      return 1;
    return x * fact(x - 1);
  }
};
template <class T> struct S {
  auto fact(const T x) pre(x > 0) {
    if (x <= 1)
      return T(1);
    return x * fact(x - 1);
  }
};

int main() {
  EXPECT(fact(3), 6, 0);
  EXPECT(fact(1), 1, 0);
  EXPECT(fact_post(4), 24, 0);
  EXPECT(fact_int(4), 24, 0);
  EXPECT(fact_int<short>(3), 6, 0);
  EXPECT(M().fact(3), 6, 0);
  EXPECT(S<int>().fact(3), 6, 0);
  EXPECT(S<long>().fact(3), 6, 0);
#if VIOLATING_CALLS
  // fact(0): the precondition does not hold, one violation, and the call
  // returns 1.
  EXPECT(fact(0), 1, V(1));
  // The call that is not recursive is the only one that is made.
  EXPECT(fact_int(-2), 1, V(1));
  EXPECT(M().fact(0), 1, V(1));
  EXPECT(S<int>().fact(0), 1, V(1));
  // sum_to(2) = 2 + sum_to(1) = 2 + (1 + sum_to(0)), and sum_to(0) is -1: its
  // postcondition does not hold (one violation); sum_to(1) is 0 and sum_to(2)
  // is 2, which hold.
  EXPECT(sum_to(2), 2, V(1));
#endif
  return failed != 0;
}
