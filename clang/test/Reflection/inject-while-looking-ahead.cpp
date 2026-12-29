// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A class template can be instantiated while the parser looks ahead. The tokens
// that this injects are no part of what is read again afterwards.

#include "Inputs/token-sequence.h"

namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}

template <class T> struct O {
  consteval {
    std::meta::queue_injection(^^{
      static inline int r = 1;
      static int f() { return 1; }
      template <class U> using A = U;
      using type = T;
      using fn = int(T);
    });
  }
};
template <int *> void u() {}
template <int *> struct X { static int m; X(int = 0); };
template <int *P> int X<P>::m = 1;

template void u<&O<char>::r>();
template <> void u<&O<short>::r>() {}
extern template void u<&O<int>::r>();
template <> int X<&O<long>::r>::m = 2;

void use() {
  X<&O<unsigned>::r> x(int(O<unsigned char>::r + 1));
  X<&O<unsigned short>::r> (y)(O<unsigned long>::r);
  (O<signed char>::f)();
  O<float>::A<int> (*z)[2] = nullptr;
  (void)(O<double>::type (*)(O<long double>::type))nullptr;
  for (O<int *>::A<int> i(0); i < O<char *>::r; ++i) {}
  if (O<long *>::type p = nullptr) {}
  auto l = [](O<short *>::type) -> O<float *>::type { return nullptr; };
  (void)sizeof(O<double *>::fn *);
  switch (O<const int>::r) { case 0 ... 1: break; }
}
int (*g)(O<char **>::type), h(O<int **>::type);
