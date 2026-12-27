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

// The result name of a function whose return type is deduced and is a
// reference ('auto &', 'const auto &', 'auto &&') or a pointer ('auto *'), or
// 'decltype(auto)': the type of the result name is not known until the
// definition is complete, as it is not for a plain 'auto', but only the plain
// one was given a placeholder. What named the result had the type 'auto' (a
// false "invalid operands to binary expression ('const auto' and 'const
// int')"), and a use that needs the layout of the type (sizeof, a copy into a
// lambda) asserted (ASTContext::getTypeInfoImpl).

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

static int other = 7;
static int four = 4;

// The result is the object that the argument names (or the other one).
auto &same(const int &a) post(r : r == a) { return a; }
auto &different(const int &a) post(r : r == a) { return other; }
const auto &cref(const int &a) post(r : &r == &a) { return a; }
auto &&fwd(const int &a) post(r : &r == &a) { return a; }
decltype(auto) dt_ref(const int &a) post(r : &r == &a) { return (a); }
decltype(auto) dt_val(const int a) post(r : r == a + 1) { return a + 1; }
auto *ptr(const int *const p) post(r : r == p) { return p; }
// A use that needs the size of the type.
auto &sized(const int &a) post(r : sizeof(r) == 4) { return a; }
// The result copied into a lambda.
auto &copied(const int &a) post(r : [r] { return r == 3; }()) { return a; }
auto &captured(const int &a) post(r : [&] { return r == 3; }()) { return a; }

template <class T> auto &tcopy(T &a) post(r : [r] { return r == 3; }()) {
  return a;
}
template <class T> auto &tref(T &a) post(r : [&r] { return r == 3; }()) {
  return a;
}
template <class T> const auto &tsized(const T &a) post(r : sizeof(r) == 4) {
  return a;
}

int main() {
  EXPECT(same(5), 5, 0);
  EXPECT(different(7), 7, 0);
  EXPECT(cref(5), 5, 0);
  int x = 9;
  EXPECT(fwd(x), 9, 0);
  EXPECT(dt_ref(x), 9, 0);
  EXPECT(dt_val(5), 6, 0);
  int y = 2;
  EXPECT(*ptr(&y), 2, 0);
  EXPECT(sized(5), 5, 0);
  EXPECT(copied(3), 3, 0);
  EXPECT(captured(3), 3, 0);
  int three = 3;
  EXPECT(tcopy(three), 3, 0);
  EXPECT(tref(three), 3, 0);
  EXPECT(tsized(8), 8, 0);
#if VIOLATING_CALLS
  // different(5) returns the other object (7): 7 == 5 does not hold.
  EXPECT(different(5), 7, V(1));
  // The result is 5, not 3, in both lambdas.
  EXPECT(copied(5), 5, V(1));
  EXPECT(captured(5), 5, V(1));
  // four is 4: neither lambda sees 3.
  EXPECT(tcopy(four), 4, V(1));
  EXPECT(tref(four), 4, V(1));
#endif
  return failed != 0;
}
