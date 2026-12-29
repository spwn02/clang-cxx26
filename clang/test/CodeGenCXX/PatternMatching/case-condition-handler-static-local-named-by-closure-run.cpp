// RUN: %clangxx -std=c++29 -w -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// Variables with static storage duration of the handler of a case condition,
// named by what the handler declares: a lambda, a generic lambda, a member
// function of a class, and a template argument. The handler is one statement,
// so that each name is the one variable, that the code of the handler names as
// well. The values are computed by hand (see the header for N and V).

#include "Inputs/case-condition-handler-places.h"

namespace std {
template <class T> struct tuple_size;
template <decltype(sizeof(0)) I, class T> struct tuple_element;
}

// Four increments for each call.
HANDLER(counter, (4 * N - 3) * 1000 + (4 * N - 2) * 100 + (4 * N - 1) * 10 +
                     4 * N,
        static int n = 0;
        struct A {
          int g() { return ++n; }
          static int &r() { return n; }
        };
        auto l = [] { return ++n; };
        auto g = [](auto) { return ++n; };
        int r = A{}.g() * 1000;
        r += l() * 100;
        r += g(1) * 10;
        ++n;
        return r + A::r();)

// The initializer is not the same code in each copy: the value of the first
// call.
HANDLER_OF_ONE_TYPE(initialized_with_value, 7 + 3 * N,
                    static int n = v;
                    struct A { int g() { return ++n; } };
                    auto l = [] { return ++n; };
                    A{}.g();
                    l();
                    return ++n;)

template <int *Pointer> struct Of {
  static int &get() { return *Pointer; }
};
HANDLER(template_argument, (2 * N) * 10 + 2 * N - 1,
        static int n = 0;
        ++n;
        int old = Of<&n>::get();
        auto l = [] { return ++Of<&n>::get(); };
        l();
        return n * 10 + old;)

// The variables of a structured binding: of a class, and of a type with the
// tuple interface, whose elements have variables of their own.
struct Tuple {
  int p, q;
  template <int I> int &get() { return I ? q : p; }
};
template <> struct std::tuple_size<Tuple> {
  static constexpr decltype(sizeof(0)) value = 2;
};
template <decltype(sizeof(0)) I> struct std::tuple_element<I, Tuple> {
  using type = int;
};
HANDLER_OF_ONE_TYPE(structured_binding, 7 * 10 + 2 * N * 11,
                    static auto [x, y] = P{(int)v, 0};
                    ++x;
                    auto l = [] {
                      ++y;
                      return ++x * 10 + ++y;
                    };
                    return l();)
HANDLER_OF_ONE_TYPE(tuple_binding, 7 * 10 + 2 * N * 11,
                    static auto [x, y] = Tuple{(int)v, 0};
                    ++x;
                    auto l = [] {
                      ++y;
                      return ++x * 10 + ++y;
                    };
                    return l();)

int main() {
  counter_check();
  initialized_with_value_check_one_type();
  template_argument_check();
  structured_binding_check_one_type();
  tuple_binding_check_one_type();
  return failed;
}
