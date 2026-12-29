// RUN: %clangxx -std=c++29 -w -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// An enumeration that the handler of a case condition declares, with an
// enumerator that names another one of it: the copies of the handler have one
// enumeration. The values are computed by hand (see the header for N and V).

#include "Inputs/case-condition-handler-places.h"

HANDLER(enumerators, N * 10 + 5,
        enum E { K = 3, L = K + 2 };
        return id(K) * 10 + L;)
HANDLER(scoped, N * 10 + 3,
        enum class E { K = 1, L = K, M = K | L, W = M + 2 };
        return id(E::M) * 10 + (int)E::W;)
HANDLER(underlying_type, N * 100 + 24,
        enum E : short { K = 2, L = K * 2 };
        return id(L) * 100 + (int)sizeof(E) * 10 + L;)
// (An enumerator that is the size of a type of the copy.)
HANDLER(size_of_value, D * 10 + (Long ? 9 : 5),
        enum E { K = sizeof(v), L = K + 1 };
        return id(L) * 10 + L;)

// Enumerations of a class that the handler declares.
HANDLER(members, N * 100 + N * 10 + 4,
        struct A {
          enum { X = 2, Y = X + 1 };
          enum class I { Z = Y, W = Z + 1 };
          I i;
        };
        return id(A{A::I::W}) * 100 + id(A::I::Z) * 10 + (int)A::I::W;)

// Classes and lambdas that name the enumerators.
HANDLER(class_that_names_enumerators, N * 100 + N * 10 + 4,
        enum E { K = 2, L = K * 2 };
        struct A {
          char a[L];
          E g() { return L; }
        };
        return id(A{}) * 100 + id(A{}.g()) * 10 + (int)sizeof(A);)
HANDLER(lambda_that_names_enumerators, (2 * N - 1) * 100 + 2 * N * 10 + 3,
        enum E { K = 3, L = K + 2 };
        auto l = [] { return L; };
        auto g = [](auto x) { return x == L ? K : L; };
        return id(l()) * 100 + id(g(L)) * 10 + g(L);)

// A static variable of the enumeration, and one next to it.
HANDLER_OF_ONE_TYPE(static_variable, N * 100 + N * 10 + (N == 1 ? 3 : 5),
                    enum E { K = 3, L = K + 2 };
                    static E e = K;
                    static int n;
                    struct A { E e; };
                    E old = e;
                    e = L;
                    return id(A{L}) * 100 + ++n * 10 + old;)

// The enumeration of each iteration of an expansion statement in the handler.
HANDLER(iterations, N * 1000 + 10 + N * 100 + 1,
        int r = 0;
        template for (constexpr int x : {1, 2}) {
          enum E { K = x * 10, L = K + 1 };
          struct A { int a = L; };
          r = x == 1 ? id(A{}) * 1000 + K : r + id(L) * 100 + A{}.a % 10;
        }
        return r;)

// The placeholder of a function's return type is deduced from an enumerator.
auto deduced(P p) {
  while (case [0, auto v] or [auto v, 0] = p) {
    enum E { K = 1, L = K << 1 };
    return L;
  }
  __builtin_unreachable();
}

int main() {
  enumerators_check();
  scoped_check();
  underlying_type_check();
  size_of_value_check();
  members_check();
  class_that_names_enumerators_check();
  lambda_that_names_enumerators_check();
  static_variable_check_one_type();
  iterations_check();
  expect("deduced", "function", deduced({0, 1}), 2);
  return failed;
}
