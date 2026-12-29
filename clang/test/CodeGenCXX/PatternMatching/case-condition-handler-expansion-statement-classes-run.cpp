// RUN: %clangxx -std=c++29 -w -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// Expansion statements in the handler of a case condition, with local classes
// that name what the condition around the handler, or the statement around the
// class, declares. Each iteration declares its own entities, and the copies of
// the handler have one of each for an iteration. The values are computed by
// hand (see the header for N, D and V).

#include "Inputs/case-condition-handler-places.h"

// The class names the value of the outer condition, in the handler of an inner
// one.
HANDLER(names_outer_value, D * 1000 + 20 + V,
        P q = {1, 2};
        if (case [1, int w] or [int w, 1] = q) {
          template for (auto i : {w}) {
            struct A {
              decltype(v) m;
              int g() { return (int)m; }
            };
            return id(A{v}) * 1000 + i * 10 + A{v}.g();
          }
        }
        return -1;)

// A class for each iteration, with the counts N, N and N.
HANDLER(class_of_iteration, D * 100 + D * 10 + D,
        P q = {2, 1};
        int r = 0;
        if (case [1, int w] or [int w, 1] = q) {
          template for (auto i : {1, 2L, 3}) {
            struct A { decltype(v) m; decltype(i) n; };
            A a;
            a.m = v;
            a.n = i;
            r = r * 10 + id(a);
          }
        }
        return r;)

// A class with a member of a class of the outer statement: two iterations of
// the outer one, with two iterations of the inner one each.
HANDLER(nested_statements, N * 1111,
        int r = 0;
        template for (auto x : {1, 2}) {
          struct O { int o; };
          template for (auto y : {1, 2}) {
            struct A { O q; };
            r = r * 10 + id(A{});
          }
        }
        return r;)

// The handler is in expansion statements, and has two in it.
void in_expansion_statements(P p, int Wanted) {
  template for (constexpr int i : {0, 1}) {
    template for (constexpr int j : {0, 1}) {
      if (case [0, int v] or [int v, 0] = p) {
        int r = 0;
        template for (auto x : {1, 2}) {
          struct O { int o; };
          template for (auto y : {1, 2}) {
            struct A { O q; };
            r = r * 10 + id(A{});
          }
        }
        expect("in_expansion_statements", "if", r, Wanted);
      }
    }
  }
}

int main() {
  names_outer_value_check();
  class_of_iteration_check();
  nested_statements_check();
  in_expansion_statements({0, 7}, 1111);
  in_expansion_statements({9, 0}, 2222);
  in_expansion_statements({0, 7}, 3333);
  return failed;
}
