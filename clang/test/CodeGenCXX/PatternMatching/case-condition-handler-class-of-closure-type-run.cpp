// RUN: %clangxx -std=c++29 -w -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// Classes that the handler of a case condition declares with the closure type
// of a lambda of the handler: as the type of a member, as the type of a member
// of a member, as a base, and as a template argument of a base. The default
// member initializers and the member functions name members of the class, of
// the base and of the closure type. The values are computed by hand (see the
// header for N, D and V).

#include "Inputs/case-condition-handler-places.h"

template <class F> struct Box {
  F f;
  int k = 1;
  int m() const { return f(); }
};

#define LAMBDA auto l = [v] { return (int)v; };

// The closure type is the type of a member.
HANDLER(member_calls_closure, D * 100 + V,
        LAMBDA struct A { decltype(l) x; int q = x(); };
        return id(A{l}) * 100 + A{l}.q;)
HANDLER(member_names_member, D * 100 + V + 3,
        LAMBDA struct A {
          decltype(l) x;
          int k = 1;
          int q = k;
          int z = this->k + q;
        };
        return id(A{l}) * 100 + A{l}.x() + A{l}.q + A{l}.z;)
HANDLER(member_of_member, D * 1000 + D * 100 + V + 1,
        LAMBDA struct A {
          Box<decltype(l)> b;
          int q = this->b.k;
          int z = b.m();
        };
        A a{{l}};
        return id(a) * 1000 + id(a.b) * 100 + a.q + a.z;)
HANDLER(members_of_base, D * 100 + 4 * V,
        LAMBDA struct B { decltype(l) x; int y = x(); };
        struct O : B {
          int z = x();
          int w = B::x();
          int u = this->x();
        };
        O o{{l}};
        return id(o) * 100 + o.y + o.z + o.w + o.u;)
HANDLER(result_of_closure, D * 1000 + N * 100 + 2 * V + 1,
        struct K { int k; };
        auto l = [v] { return K{(int)v}; };
        struct A {
          decltype(l()) x;
          int y = A::x.k;
          int z = x.k + 1;
        };
        A a{l()};
        return id(a) * 1000 + id(a.x) * 100 + a.y + a.z;)

// The closure type is a base, or a template argument of one.
HANDLER(base_member_functions, D * 100 + 3 * V,
        LAMBDA struct A : decltype(l) {
          using B = decltype(l);
          int g() { return B::operator()(); }
          int h() { return (*this)() * 2; }
        };
        A a{l};
        return id(a) * 100 + a.g() + a.h();)
HANDLER(base_members, D * 1000 + 100 + 2 * V,
        LAMBDA struct A : Box<decltype(l)> {
          int q = this->f();
          int r = this->k;
          int s = this->m();
        };
        A a{l};
        return id(a) * 1000 + a.r * 100 + a.q + a.s;)
HANDLER(base_using_declaration, D * 1000 + 100 + V + 1,
        LAMBDA struct A : Box<decltype(l)> {
          using Box<decltype(l)>::k;
          using Box<decltype(l)>::m;
          int q = k;
          int g() { return m() + k; }
        };
        A a{l};
        return id(a) * 1000 + a.q * 100 + a.g();)
HANDLER(base_member_pointer, D * 1000 + 100 + V,
        LAMBDA struct A : Box<decltype(l)> {
          int A::*p() { return &A::k; }
          auto r() { return &A::m; }
        };
        A a{l};
        return id(a) * 1000 + a.*a.p() * 100 + (a.*a.r())();)
HANDLER(base_nested_class, D * 1000 + D * 100 + V,
        LAMBDA struct A : Box<decltype(l)> {
          struct I : Box<decltype(l)> {
            int h() { return this->m(); }
          };
          int g() { return I{this->f}.h(); }
        };
        A a{l};
        return id(a) * 1000 + id(typename A::I{l}) * 100 + a.g();)

// In a function that is not a template, no name of the class depends on a
// template argument: the members of the base are found without `this`.
int names_without_this(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    LAMBDA struct A : Box<decltype(l)> {
      int q = k;
      struct I : Box<decltype(l)> {
        int h() { return m(); }
      };
      int g() { return I{f}.h() + k; }
    };
    A a{l};
    return id(a) * 1000 + id(A::I{l}) * 100 + a.q * 10 + a.g();
  }
  return -1;
}
int names_without_this_in_match(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] => do -> int {
      LAMBDA struct A : Box<decltype(l)> {
        int q = k;
        int g() { return m() + k; }
      };
      A a{l};
      do_return id(a) * 1000 + a.q * 10 + a.g();
    };
    case _ => -1;
  };
}

int main() {
  member_calls_closure_check();
  member_names_member_check();
  member_of_member_check();
  members_of_base_check();
  result_of_closure_check();
  base_member_functions_check();
  base_members_check();
  base_using_declaration_check();
  base_member_pointer_check();
  base_nested_class_check();
  expect("names_without_this", "if", names_without_this({0, 7}), 1118);
  expect("names_without_this", "if", names_without_this({9, 0}), 2220);
  expect("names_without_this", "match", names_without_this_in_match({0, 7}),
         1018);
  expect("names_without_this", "match", names_without_this_in_match({9, 0}),
         2020);
  return failed;
}
