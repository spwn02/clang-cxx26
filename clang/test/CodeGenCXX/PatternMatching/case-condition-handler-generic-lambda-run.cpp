// RUN: %clangxx -std=c++29 -w -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// Generic lambdas in the handler of a case condition: with a parameter pack, a
// pack of template parameters, a class that is local to the lambda and has the
// types of the pack as its bases, and a call with explicit template arguments.
// The values are computed by hand (see the header for N and V).

#include "Inputs/case-condition-handler-places.h"

HANDLER(class_in_lambda, N * 1000 + N * 100 + 11,
        auto make = [](auto... f) {
          struct O { int x = 1; };
          return O{};
        };
        return id(make(1)) * 1000 + id(make(1, 2)) * 100 + make(1).x * 10 +
               make().x;)
HANDLER(named_object, D * 10 + 1,
        auto make = [](auto... f) {
          struct O { int x = 1; } o;
          return o;
        };
        return id(make(v)) * 10 + make(v).x;)
HANDLER(size_of_pack, N * 1000 + 100 + 20 + 4,
        auto make = [](auto... f) {
          struct O {
            char x[sizeof...(f)];
            int y = sizeof...(f);
            int g() { return y * 2; }
          };
          return O{};
        };
        return id(make(1)) * 1000 + (int)sizeof(make(1).x) * 100 +
               make(1, 2L).y * 10 + make(1, 2L).g();)
HANDLER(types_of_pack, D * 1000 + 100 + 12,
        auto make = []<class... T>(T... f) {
          struct O {
            int x = sizeof...(T);
            int s = (0 + ... + (int)sizeof(T));
          };
          return O{};
        };
        return id(make(v)) * 1000 + make(v).x * 100 + make(1, 2LL).s;)
HANDLER(values_of_pack, N * 1000 + N * 100 + 30 + 0,
        auto make = []<int... I>() {
          struct O {
            int x = (0 + ... + I);
            static int g() { static int n = 0; return ++n; }
          };
          return O{};
        };
        return make.template operator()<3>().g() * 1000 + make().g() * 100 +
               make.template operator()<1, 2>().x * 10 + make().x;)
HANDLER(capture, D * 100 + V + 1,
        auto make = [v](auto... f) {
          struct O { int x; };
          return O{(int)v + (int)sizeof...(f)};
        };
        return id(make(1)) * 100 + make(1).x;)

// The bases are a pack.
HANDLER(bases, D * 100 + V,
        auto make = [](auto... f) {
          struct O : decltype(f)... {};
          return O{f...};
        };
        auto o = make([v] { return (int)v; });
        return id(o) * 100 + o();)
HANDLER(using_declaration_of_bases, D * 100 + V + 3 * V,
        auto make = [](auto... f) {
          struct O : decltype(f)... { using decltype(f)::operator()...; };
          return O{f...};
        };
        auto o = make([v] { return (int)v; },
                      [v](int q) { return (int)v * q; });
        return id(o) * 100 + o() + o(3);)
HANDLER(calls_of_bases, D * 1000 + 2 * V + 20,
        auto make = [](auto... f) {
          struct O : decltype(f)... {
            int sum() { return (0 + ... + decltype(f)::operator()()); }
          };
          return O{f...};
        };
        auto l = [v] { return (int)v; };
        return id(make(l)) * 1000 + make(l).sum() +
               make(l, [] { return 20; }).sum();)

// Explicit template arguments.
HANDLER(explicit_arguments, 300 + V + (int)sizeof(long),
        auto g = []<int I>() { return I; };
        auto h = []<class T>(T x) { return (int)sizeof(T) + (int)x; };
        return g.template operator()<3>() * 100 +
               h.template operator()<long>(v);)
HANDLER(member_pointer, N * 1000 + N * 10 + 6,
        auto g = []<class T, T I>(auto x) {
          static int n = 0;
          return (int)(I + x + 10 * ++n);
        };
        int (decltype(g)::*p)(int) const =
            &decltype(g)::template operator()<int, 5>;
        return (g.*p)(1) + id(g) * 1000;)

// The same pack of bases in a function template, with a type that is a base of
// two specializations.
template <class... T> struct Bases : T... {
  using T::operator()...;
};
template <class... T> int in_function_template(T... f) {
  struct O : T... { using T::operator()...; };
  struct Q : Bases<T>... { using Bases<T>::operator()...; };
  O o{f...};
  Q q{Bases<T>{f}...};
  return o() + o(3) + q() + q(3);
}

int main() {
  class_in_lambda_check();
  named_object_check();
  size_of_pack_check();
  types_of_pack_check();
  values_of_pack_check();
  capture_check();
  bases_check();
  using_declaration_of_bases_check();
  calls_of_bases_check();
  explicit_arguments_check();
  member_pointer_check();
  expect("bases", "function template",
         in_function_template([] { return 1; }, [](int x) { return x * 10; }),
         62);
  return failed;
}
