// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t

// The members that using-declarations name in a local class that is in an
// expansion statement in a handler, which is copied twice.

struct P { int a, b; }; struct Q { using T = long; int p; int f(int) { return 1; } };
int f(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    template for (int z : {1, 2}) {
      struct B { using T = long; int q; int f(int) { return 1; } };
      struct A : B { enum class E { p = 4 }; using E::p; using B::q; using B::T; using B::f; int f(long) { return 2; } T t; };
      A a{{v}, 3}; if ((int)A::p + a.q + a.f(1) + a.f(1L) + (int)sizeof(a.t) + (int)sizeof(A::T) != 23 + v - 0) return z;
    }
    return v;
  }
  return 0;
}
enum class E { p = 4 };
int usingEnum(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    template for (int z : {1}) { struct A { using enum E; }; struct B { enum class F { q = 5 }; using enum F; }; return (int)A::p + (int)B::q; }
  }
  return 0;
}
int main() { return !(f({0, 4}) == 4 && f({5, 0}) == 5 && usingEnum({0, 4}) == 9 && usingEnum({4, 0}) == 9); }
