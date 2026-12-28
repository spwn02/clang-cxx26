// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// P2688R6 [stmt.pre]: a local class of the handler of a case condition that
// names what a candidate declares (a closure type of the handler, the type of
// a name that an alternative declares with a placeholder) is declared again for
// the copies that give those names other types, and the code that uses it is
// the code of the copy. A generic lambda in the handler that declares a local
// class of its own, with a member of the class of the handler, is a context
// that the copy of the handler is made in: the member was substituted for the
// copy's class where the object was initialized, and the member access found
// the class that was parsed (the whole statement was dropped, with no error,
// and the program printed -1).

extern "C" int printf(const char *, ...);
struct P { int a, b; };

int closure_member(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] { return v; };
    struct A { decltype(l) x; };
    auto g = [&](auto q) { struct C { A a; }; C c{A{l}}; return c.a.x() + q; };
    return g(0);
  }
  return -1;
}

int deduced_member(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    struct A { decltype(v) x; };
    auto g = [](auto q) { struct C { A a; }; C c{{q}}; return c.a.x; };
    return g(3);
  }
  return -1;
}

int deduced_member_and_parameter(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    struct A { decltype(v) x; };
    auto g = [&](auto q) { struct C { decltype(q) y; A a; }; C c{q, {v}}; return (int)(c.y + c.a.x); };
    return g(1);
  }
  return -1;
}

int main() {
  printf("%d %d\n", closure_member(P{0, 7}), closure_member(P{9, 0}));
  // CHECK: 7 9
  printf("%d %d %d\n", deduced_member(P{0, 7}), deduced_member(P{9, 0}), deduced_member(P{1, 1}));
  // CHECK-NEXT: 3 3 -1
  printf("%d %d %d\n", deduced_member_and_parameter(P{0, 7}), deduced_member_and_parameter(P{9, 0}),
         deduced_member_and_parameter(P{1, 1}));
  // CHECK-NEXT: 8 10 -1
}
