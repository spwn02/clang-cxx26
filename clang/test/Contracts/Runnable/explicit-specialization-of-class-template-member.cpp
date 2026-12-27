// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a26
// RUN: %t/a26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe %s -o %t/a29
// RUN: %t/a29
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -O2 %s -o %t/o29
// RUN: %t/o29

// [temp.expl.spec]p12 and [dcl.contract.func]p3: the member of a class template
// that is explicitly specialized has the contract assertions that its own first
// declaration has, not the ones of the member of the template; a later
// declaration that omits the specifier has them too. The member of the class
// template that is specialized is the one that the class template made, and it
// shares the specifier of the member of the template (a predicate that names
// the parameter x of the template), which is made again for the declaration of
// the specialization: the parameter of the declaration is another one, and the
// predicate was rejected for naming a local variable of the function of the
// template.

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

// A precondition on the specialization, its definition omits it.
template <class T> struct A {
  int m(T x) pre(x > 100) { return 1; }
};
template <> int A<long>::m(long x) pre(x > 5);
template <> int A<long>::m(long x) { return 2; }

// A static member, another specialization of the class made in between, and a
// declaration of the specialization that omits the specifier before the
// definition.
template <class T> struct C {
  static int m(T x) pre(x > 100) { return 1; }
};
C<int> ci;
template <> int C<long>::m(long x) pre(x > 5);
template <> int C<long>::m(long x);
template <> int C<long>::m(long x) { return 2; }
C<char> cc;

// The predicate of the template names a member that the specialization does
// not: the specialization has its own.
template <class T> struct D {
  int y = 7;
  int m(T x) pre(x > y) { return 1; }
};
template <> int D<long>::m(long x) pre(x > 5);
template <> int D<long>::m(long x) { return 2; }

// A postcondition with a result name, on a parameter that is const.
template <class T> struct B {
  int m(const T x) post(r : r > x + 100) { return x; }
};
template <> int B<long>::m(const long x) post(r : r > x);
template <> int B<long>::m(const long x) { return 3; }

// A member template of a class template, and a partial specialization of the
// class template: neither is the member that is specialized.
template <class T> struct F {
  template <class U> int m(U x) pre(x > 100) { return 1; }
};
template <class T> struct F<T *> {
  int m(T x) pre(x > 50) { return 5; }
};
template <> int F<char *>::m(char x) pre(x > 5);
template <> int F<char *>::m(char x) { return 6; }

int main() {
  A<int> ai;
  A<long> al;
  // The template: 10 > 100 is violated. The specialization: 10 > 5 holds, and
  // 3 > 5 is violated.
  EXPECT(ai.m(10), 1, 1);
  EXPECT(al.m(10), 2, 0);
  EXPECT(al.m(3), 2, 1);

  EXPECT(C<int>::m(10), 1, 1);
  EXPECT(C<long>::m(10), 2, 0);
  EXPECT(C<long>::m(1), 2, 1);
  EXPECT(C<char>::m(10), 1, 1);

  D<int> di;
  D<long> dl;
  // The template: 5 > 7 is violated. The specialization: 6 > 5 holds (it is
  // not 6 > y, which is 6 > 7), and 5 > 5 is violated.
  EXPECT(di.m(5), 1, 1);
  EXPECT(dl.m(6), 2, 0);
  EXPECT(dl.m(5), 2, 1);

  B<int> bi;
  B<long> bl;
  // The template: the result is 10, and 10 > 110 is violated. The
  // specialization: the result is 3, and 3 > 2 holds, 3 > 10 is violated.
  EXPECT(bi.m(10), 10, 1);
  EXPECT(bl.m(2), 3, 0);
  EXPECT(bl.m(10), 3, 1);

  F<int> fi;
  F<char *> fc;
  EXPECT(fi.m(10), 1, 1);
  EXPECT(fc.m(10), 6, 0);
  EXPECT(fc.m(2), 6, 1);

  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
