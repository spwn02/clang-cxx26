// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o26
// RUN: %t/o26
// RUN: %clangxx -std=c++29 -DCXX29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -DCXX29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// A local class that a lambda-expression, or a do-expression, in the
// postcondition of a function template declares, and that has the template
// parameter or the result in its members ('T v', 'decltype(r) v'): the layout
// of the class was asked for where a member of it is called, and the class was
// not one of a dependent context (the do-expression), or had a member whose
// type was not known (the result of a function whose return type is deduced,
// with which the specifier is made before the type is used for it). The
// values are those of the code that is written.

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

// A local class that has the template parameter, in a lambda.
template <class T> T f1(const T q)
    post(r : [&] { struct L { T v; T g(T a) const { return a + v; } };
                   return L{q}.g(r) > 0; }()) { return q; }

// ... and the result that has a deduced type.
template <class T> auto f2(const T q)
    post(r : [&] { struct L { decltype(r) v; int g() const { return v; } };
                   return L{r}.g() > 0; }()) { return q; }

// ... and a function that is abbreviated.
auto f3(const auto q)
    post(r : [&] { struct L { decltype(r) v; int g(decltype(r) a) const { return a - v; } };
                   return L{r}.g(r + 1) == 1; }()) { return q; }

// A local class that is not the one of the first call, the second type.
template <class T> auto f4(const T q)
    post(r : [&] { struct L { T v; decltype(r) w; bool ok() const { return v == w; } };
                   return L{q, r}.ok(); }()) { return q; }

#ifdef CXX29
// The same in the do-expression of a function template.
template <class T> T f5(const T q)
    post(r : do { struct L { T v; T g(T a) const { return a + v; } };
                  do_return L{q}.g(r) > 0; }) { return q; }

template <class T> auto f6(const T q)
    post(r : do { struct L { decltype(r) v; int g() const { return v; } };
                  do_return L{r}.g() > 0; }) { return q; }
#endif

int main() {
  EXPECT(f1(1), 0);
  EXPECT(f1(-1), 1);
  EXPECT(f1(0), 1);
  EXPECT(f1(2.5), 0);
  EXPECT(f2(1), 0);
  EXPECT(f2(-3), 1);
  EXPECT(f3(5), 0);
  EXPECT(f3(-5), 0);
  EXPECT(f4(7), 0);
  EXPECT(f4(1L), 0);
#ifdef CXX29
  EXPECT(f5(1), 0);
  EXPECT(f5(-1), 1);
  EXPECT(f5(0), 1);
  EXPECT(f6(1), 0);
  EXPECT(f6(-4), 1);
#endif
  if (failed)
    return 1;
  printf("ok\n");
  return 0;
}
