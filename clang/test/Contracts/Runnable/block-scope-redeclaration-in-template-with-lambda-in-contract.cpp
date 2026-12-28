// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o26
// RUN: %t/o26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// A function that is declared again in the body of a function template, or as a
// friend in a class template, is the function of its first declaration, and its
// precondition (a lambda-expression) is checked at every call, whichever
// declaration the call names.

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

#define EXPECT(CALL, VIOLATIONS)                                              \
  do {                                                                        \
    int Before = violations;                                                  \
    (void)(CALL);                                                             \
    if (violations - Before != (VIOLATIONS)) {                                \
      ++failed;                                                               \
      printf("FAIL line %d: %s: %d violations, wanted %d\n", __LINE__,        \
             #CALL, violations - Before, (VIOLATIONS));                       \
    }                                                                         \
  } while (0)

int bs(int f) pre([&] { return f > 0; }()) { return f; }
int es(int f) pre([](int x) constexpr { return x > 0; }(f)) { return f; }

template <class U> int block_scope(U q) {
  int bs(int a) pre([&] { return a > 0; }());
  return bs(int(q));
}
template <class U> int block_scope_inherited(U q) {
  int bs(int a);
  return bs(int(q));
}
template <class U> int block_scope_constexpr(U q) {
  int es(int a) pre([](int x) constexpr { return x > 0; }(a));
  return es(int(q));
}
template <class U> struct Box {
  friend int bs(int a) pre([&] { return a > 0; }());
  static int call(U q) { return bs(int(q)); }
};

int main() {
  EXPECT(block_scope(3), 0);
  EXPECT(block_scope(0), 1);
  EXPECT(block_scope(-2L), 1);
  EXPECT(block_scope_inherited(3), 0);
  EXPECT(block_scope_inherited(-3), 1);
  EXPECT(block_scope_constexpr(3), 0);
  EXPECT(block_scope_constexpr(0), 1);
  EXPECT(Box<int>::call(3), 0);
  EXPECT(Box<int>::call(-3), 1);
  EXPECT(bs(1), 0);
  EXPECT(bs(0), 1);
  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
