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

// A structured binding in a lambda (or a do-expression) in a contract that is
// rebuilt: the specifier of a function whose return type is deduced is rebuilt
// with the type that is deduced, and the specifier of a declaration is rebuilt
// for a redeclaration that omits it. The rebuilt predicate declared again the
// variables of the predicate, but not the structure of a structured binding nor
// its names: the lambda that was rebuilt named a binding that is declared in
// the lambda that it was rebuilt from ("reference to local binding 'v'
// declared in enclosing lambda expression").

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

struct P {
  int v;
};
struct Q {
  int a;
  int b;
};

// The return type is deduced: the postcondition is rebuilt for it.
auto deduced(const int q) post(r : [&] {
  auto [v] = P{r};
  return v > 0;
}()) {
  return q;
}
// Two bindings, one of them used.
auto deduced_two(const int q) post(r : [&] {
  auto [a, b] = Q{r, 2};
  return b > 0 && a > 1;
}()) {
  return q;
}
// A binding of a reference to a variable, with its own use of the other.
auto deduced_ref(const int q) post(r : [&] {
  Q s{r, 1};
  auto &[a, b] = s;
  ++b;
  return a > 0 && b == 2;
}()) {
  return q;
}

// A redeclaration that omits the specifier has it rebuilt.
int declared(const int q) pre([&] {
  auto [v] = P{q};
  return v > 0;
}());
int declared(const int q) { return q; }

#if __cplusplus >= 202900L
auto deduced_do(const int q) post(r : do {
  auto [v] = P{r};
  do_return v > 0;
}) {
  return q;
}
int declared_do(const int q) pre(do {
  auto [v] = P{q};
  do_return v > 0;
});
int declared_do(const int q) { return q; }
#endif

int main() {
  EXPECT(deduced(3), 3, 0);
  EXPECT(deduced_two(3), 3, 0);
  EXPECT(deduced_ref(3), 3, 0);
  EXPECT(declared(2), 2, 0);
#if __cplusplus >= 202900L
  EXPECT(deduced_do(3), 3, 0);
  EXPECT(declared_do(2), 2, 0);
#endif
#if VIOLATING_CALLS
  // v is the result (or the argument): 0 is not above 0.
  EXPECT(deduced(0), 0, V(1));
  // a is the result: 1 is not above 1.
  EXPECT(deduced_two(1), 1, V(1));
  // a is the result: 0 is not above 0 (b is 2 after the increment).
  EXPECT(deduced_ref(0), 0, V(1));
  EXPECT(declared(0), 0, V(1));
#if __cplusplus >= 202900L
  EXPECT(deduced_do(-1), -1, V(1));
  EXPECT(declared_do(0), 0, V(1));
#endif
#endif
  return failed != 0;
}
