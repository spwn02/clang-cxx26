// RUN: %clangxx -std=c++29 -w -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -w -O2 %s -o %t
// RUN: %t

// Classes, unions and enumerations that the handler of a case condition
// declares before it defines them, and that refer to each other: the copies of
// the handler have one of each. The values are computed by hand (see the header
// for N and V).

#include "Inputs/case-condition-handler-places.h"

HANDLER(two_classes, N * 1000 + N * 100 + V,
        struct A;
        struct C { A *a; };
        struct A { C c; int x; };
        A k{{}, (int)v};
        k.c.a = &k;
        return id(k) * 1000 + id(k.c) * 100 + k.c.a->x;)
HANDLER(class_of_itself, N * 100 + V,
        struct A;
        struct A { A *next; int x; };
        A k{nullptr, (int)v};
        k.next = &k;
        return id(k) * 100 + k.next->next->x;)
HANDLER(two_unions, N * 1000 + N * 100 + V,
        union A;
        union C { A *a; int z; };
        union A { C *c; int x; };
        A k;
        k.x = (int)v;
        C c{&k};
        return id(k) * 1000 + id(c) * 100 + c.a->x;)
// (The member of a type of the copy.)
HANDLER(type_of_value, D * 1000 + D * 100 + V,
        struct A;
        struct C { A *a; int g(); };
        struct A { decltype(v) x; C *c; int h() { return (int)x; } };
        C c;
        A k{v, &c};
        c.a = &k;
        return id(k) * 1000 + id(c) * 100 + c.a->h();)
HANDLER(names_of_pointers, N * 1000 + N * 100 + 5,
        struct A;
        typedef A *Pointer;
        using Reference = A &;
        struct C { Pointer a; int g(Reference) { return 5; } };
        struct A { int x; };
        A k;
        C c{&k};
        return id(k) * 1000 + id(c) * 100 + c.g(*c.a);)
HANDLER(enumeration, N * 1000 + N * 100 + N * 10 + 2,
        struct A;
        enum E : int;
        struct C { A *a; E e; };
        enum E : int { K = 1, L = K + 1 };
        struct A { E e = L; C c; };
        A k;
        return id(k) * 1000 + id(k.c) * 100 + id(k.e) * 10 + k.e;)
HANDLER(member_of_other_class, N * 100 + N * 10 + (int)sizeof(void *),
        struct A;
        struct C {
          struct I { A *a; C *c; } i;
        };
        struct A { C::I j; };
        A k{};
        return id(k) * 100 + id(k.j) * 10 + (int)sizeof(k.j.a);)

int main() {
  two_classes_check();
  class_of_itself_check();
  two_unions_check();
  type_of_value_check();
  names_of_pointers_check();
  enumeration_check();
  member_of_other_class_check();
  return failed;
}
