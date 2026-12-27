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

// A lambda that captures a parameter by the capture default, in the contract of
// a member function template that is declared in its class and defined out of
// line, is the contract that is evaluated (it is the same predicate as the
// declaration has, whichever of the two has the capture of the parameter in the
// tree), and a generic lambda in the contract of a function with a parameter
// that is declared 'auto' is called with what it is called with (its template
// parameter was the one of the parameter of the function: not deduced).

#include <stdio.h>

static int violations = 0;
static int failed = 0;
extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  ++violations;
}

// The functions with a contract that does not hold are called only when the
// semantic does not end the program: ignore does not evaluate the predicate
// (no violation), observe reports it and goes on.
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

struct M {
  template <class T> int ref(const T q) pre([&] { return q > 0; }());
  template <class T> int copy(const T q) pre([=] { return q > 0; }());
  template <class T> int generic(const T q) pre([&](auto a) { return a + q > 0; }(1));
  template <class T> int generic_copy(const T q) pre([=](auto a) { return a + q > 0; }(1));
  template <class T> int named(const T q) pre([q] { return q > 0; }());
  template <class T> int post_ref(const T q) post(r : [&](int a) { return a + r > 0; }(1));
  template <class T> int post_copy(const T q) post(r : [=] { return r > 0; }());
  template <class T> static int stat(const T q) pre([&](auto a) { return a + q > 0; }(1));
  template <class T> int constant(const T q) const pre([&](auto a) { return a + q > 0; }(1));
  template <class T> auto trailing(const T q) -> int pre([&](auto a) { return a + q > 0; }(1));
  template <class T> int operator()(const T q) pre([&](auto a) { return a + q > 0; }(1));
  template <class T> M(const T q, int) pre([&](auto a) { return a + q > 0; }(1));
  M() = default;
  // Terse: the parameter declared 'auto', a lambda whose parameter is 'auto'
  // too, called with a double.
  int terse(const auto q) pre([&](auto a) { return a + q > 0; }(1.5));
};
template <class T> int M::ref(const T q) pre([&] { return q > 0; }()) { return q; }
template <class T> int M::copy(const T q) pre([=] { return q > 0; }()) { return q; }
template <class T> int M::generic(const T q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }
template <class T> int M::generic_copy(const T q) pre([=](auto a) { return a + q > 0; }(1)) { return q; }
template <class T> int M::named(const T q) pre([q] { return q > 0; }()) { return q; }
template <class T> int M::post_ref(const T q) post(r : [&](int a) { return a + r > 0; }(1)) { return q; }
template <class T> int M::post_copy(const T q) post(r : [=] { return r > 0; }()) { return q; }
template <class T> int M::stat(const T q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }
template <class T> int M::constant(const T q) const pre([&](auto a) { return a + q > 0; }(1)) { return q; }
template <class T> auto M::trailing(const T q) -> int pre([&](auto a) { return a + q > 0; }(1)) { return q; }
template <class T> int M::operator()(const T q) pre([&](auto a) { return a + q > 0; }(1)) { return q; }
template <class T> M::M(const T q, int) pre([&](auto a) { return a + q > 0; }(1)) {}
int M::terse(const auto q) pre([&](auto a) { return a + q > 0; }(1.5)) { return q; }

// The same, with the terse function that is not a member.
int terse_free(const auto q) pre([&](auto a) { return a + q > 0; }(1.5)) { return q; }
int terse_free_copy(const auto q) pre([=](auto a) { return a * 2 + q > 0; }(1.5)) { return q; }
// A terse function with a parameter that is declared 'auto' and a template
// parameter list: the lambda is one level further in than both.
template <class T> int terse_mixed(const T p, const auto q) pre([&](auto a) { return a + p + q > 0; }(1.5)) { return p; }

int main() {
  M m;
  EXPECT(m.ref(3), 3, 0);
  EXPECT(m.copy(3), 3, 0);
  EXPECT(m.generic(3), 3, 0);
  EXPECT(m.generic_copy(3), 3, 0);
  EXPECT(m.named(3), 3, 0);
  EXPECT(m.post_ref(3), 3, 0);
  EXPECT(m.post_copy(3), 3, 0);
  EXPECT(M::stat(3), 3, 0);
  EXPECT(m.constant(3), 3, 0);
  EXPECT(m.trailing(3), 3, 0);
  EXPECT(m(3), 3, 0);
  EXPECT((M(3, 0), 5), 5, 0);
  EXPECT(m.terse(3), 3, 0);
  EXPECT(m.terse(0), 0, 0);
  EXPECT(terse_free(3), 3, 0);
  EXPECT(terse_free_copy(3), 3, 0);
  EXPECT(terse_mixed(3, 4), 3, 0);
  EXPECT(terse_mixed(-2, 1), -2, 0);   // 1.5 + -2 + 1 > 0
  // The same with the other types of the parameter.
  EXPECT(m.ref(3L), 3, 0);
  EXPECT(m.generic(3.0), 3, 0);
  EXPECT(m.terse(3L), 3, 0);
  // q == 0 holds for 1 + q > 0, and q > 0 does not.
  EXPECT(m.generic(0), 0, 0);
  EXPECT(m.terse(-1), -1, 0);       // 1.5 + -1 > 0
  EXPECT(terse_free(-1), -1, 0);    // 1.5 + -1 > 0
  EXPECT(terse_free_copy(-2), -2, 0); // 3 + -2 > 0
#if VIOLATING_CALLS
  // One assertion, one violation each.
  EXPECT(m.ref(0), 0, V(1));            // 0 > 0
  EXPECT(m.ref(-1), -1, V(1));
  EXPECT(m.copy(0), 0, V(1));
  EXPECT(m.generic(-1), -1, V(1));      // 1 + -1 > 0
  EXPECT(m.generic_copy(-1), -1, V(1));
  EXPECT(m.named(0), 0, V(1));
  EXPECT(m.post_ref(-1), -1, V(1));     // 1 + -1 > 0
  EXPECT(m.post_copy(-1), -1, V(1));    // -1 > 0
  EXPECT(M::stat(-1), -1, V(1));
  EXPECT(m.constant(-1), -1, V(1));
  EXPECT(m.trailing(-1), -1, V(1));
  EXPECT(m(-1), -1, V(1));
  EXPECT((M(-1, 0), 5), 5, V(1));
  EXPECT(m.terse(-2), -2, V(1));        // 1.5 + -2 > 0
  EXPECT(terse_free(-2), -2, V(1));
  EXPECT(terse_free_copy(-4), -4, V(1)); // 3 + -4 > 0
  EXPECT(terse_mixed(-3, 1), -3, V(1)); // 1.5 + -3 + 1 > 0
#endif
  return failed != 0;
}
