// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
//
// The contract specifier of a function that has a lambda in it, and a
// redeclaration that omits it (the redeclaration has a closure type of its
// own, and its own parameters), through a precompiled header and through a
// module, run: the violations are reported exactly when the predicate is
// false, for the parameters of the declaration that is defined (an
// out-of-class definition of a member, a function template's member, a
// closure that captures a parameter).
//
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -x c++-header %t/h.h -o %t/h26.pch
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -include-pch %t/h26.pch %t/main.cpp -o %t/pch26
// RUN: %t/pch26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -x c++-header %t/h.h -o %t/h29.pch
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -include-pch %t/h29.pch %t/main.cpp -o %t/pch29
// RUN: %t/pch29
//
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe --precompile %t/m.cppm -o %t/m26.pcm
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -c %t/m26.pcm -o %t/m26.o
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -fmodule-file=m=%t/m26.pcm %t/main-module.cpp %t/m26.o -o %t/mod26
// RUN: %t/mod26
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe --precompile %t/m.cppm -o %t/m29.pcm
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -c %t/m29.pcm -o %t/m29.o
// RUN: %clangxx -std=c++29 -fcontract-evaluation-semantic=observe -fmodule-file=m=%t/m29.pcm %t/main-module.cpp %t/m29.o -o %t/mod29
// RUN: %t/mod29

//--- check.h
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
//--- h.h
inline int f(int a) pre([](int x) { return x > 0; }(a));
inline int f(int a) { return a; }

struct S {
  int m(int x) pre([](int a) { return a > 0; }(x));
};
inline int S::m(int x) { return x; }

inline int h(int a) pre([](int x) { return x > 0; }(a));
inline int h(int a);
inline int h(int a) { return a; }

template <class T> struct TS {
  T m(T x) pre([](T a) { return a > 0; }(x));
};
template <class T> T TS<T>::m(T x) { return x; }

inline int g(int a) pre([&] { return a > 0; }());
inline int g(int a) { return a; }
//--- main.cpp
#include "check.h"

int main() {
  // The argument is returned, and positive: no violation. A negative one
  // violates the predicate once (observe: the call goes on, and returns it).
  EXPECT(f(3), 3, 0);
  EXPECT(f(-3), -3, 1);
  EXPECT(S().m(6), 6, 0);
  EXPECT(S().m(-6), -6, 1);
  EXPECT(h(5), 5, 0);
  EXPECT(h(-5), -5, 1);
  EXPECT(TS<int>().m(2), 2, 0);
  EXPECT(TS<int>().m(-2), -2, 1);
  EXPECT(g(4), 4, 0);
  EXPECT(g(-4), -4, 1);
  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
//--- m.cppm
export module m;
export constexpr int f(int a) pre([](int x) { return x > 0; }(a));
constexpr int f(int a) { return a; }

export struct S {
  constexpr int m(int x) pre([](int a) { return a > 0; }(x));
};
constexpr int S::m(int x) { return x; }

export template <class T> struct TS {
  constexpr T m(T x) pre([](T a) { return a > 0; }(x));
};
template <class T> constexpr T TS<T>::m(T x) { return x; }

export namespace ns {
int g(int a) pre([&] { return a > 0; }());
int g(int a) { return a; }
} // namespace ns
//--- main-module.cpp
#include "check.h"
import m;

int main() {
  EXPECT(f(3), 3, 0);
  EXPECT(f(-3), -3, 1);
  EXPECT(S().m(6), 6, 0);
  EXPECT(S().m(-6), -6, 1);
  EXPECT(TS<int>().m(2), 2, 0);
  EXPECT(TS<int>().m(-2), -2, 1);
  EXPECT(ns::g(4), 4, 0);
  EXPECT(ns::g(-4), -4, 1);
  if (failed) {
    printf("%d failures\n", failed);
    return 1;
  }
  return 0;
}
