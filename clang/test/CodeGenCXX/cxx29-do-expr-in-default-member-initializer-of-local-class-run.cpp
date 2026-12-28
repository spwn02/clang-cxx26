// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// A do-expression in a default member initializer, or in a default argument,
// of a class that is local to a function (the class is not a member of a
// namespace, and the function it is in can be a template): the class that the
// body declares is a local class of the function that the body is in, and not
// a member of the local class. Its member functions, the constructors that
// take arguments and the ones that initialize with a call of a function
// template are used where the initializer is used.

extern "C" int printf(const char *, ...);
template <class T> int ht(T t) { return t; }
struct A { int a, b; };

// A local class in the initializer of a local class.
int f1() {
  struct Q { int m = do { struct L { int g() { return 1; } }; do_return L{}.g(); }; };
  return Q{}.m;
}

// In a function template: the class is another one for each specialization.
template <class T> int f2() {
  struct Q { int m = do { struct L { int g() { return sizeof(T); } }; do_return L{}.g(); }; };
  return Q{}.m;
}

// Two levels.
int f3() {
  struct Q {
    int m = do {
      struct L {
        int n = do { struct K { int g() { return 33; } }; do_return K{}.g(); };
        int g() { return n; }
      };
      do_return L{}.g();
    };
  };
  return Q{}.m;
}

// A default argument of a member function of the local class.
int f4() {
  struct Q {
    static int f(int x = do { struct L { int g() { return 44; } }; do_return L{}.g(); }) { return x; }
  };
  return Q::f();
}

// A constructor with a parameter.
struct C1 { int m = do { struct A { int v; A(int v) : v(v) {} }; do_return A{14}.v; }; };

// A constructor that initializes with a call of a function template, and one
// that has a structured binding.
struct C2 { int m = do { struct B { int v; B() : v(ht(15)) {} }; do_return B{}.v; }; };
struct C3 { int m = do { struct B { int v; B() : v([] { auto [p, q] = A{16, 2}; return p; }()) {} }; do_return B{}.v; }; };

// A lambda that captures in a member function of the class.
template <class T> int ft(T, int x = do { struct L { int g() { int z = 17; return [z] { return z; }(); } }; do_return L{}.g(); }) { return x; }

// A match and a condition with a pattern in the initializer, and in the default
// argument, of a local class: their body declares a local class too.
int f5() {
  struct Q {
    int m = match (1) -> int { case int q => do { struct L { int g() { return 31; } }; do_return L{}.g(); }; };
  };
  return Q{}.m;
}
template <class T> int f6() {
  struct Q {
    int m = match (2) -> int { case int q => do { struct L { int g() { return 2 + sizeof(T); } }; do_return L{}.g(); }; };
    int f(int x = do { if (case int r = 3) { struct K { int g() { return 3 + sizeof(T); } }; do_return K{}.g(); } do_return 0; }) { return x; }
  };
  return Q{}.m * 100 + Q{}.f();
}

int main() {
  printf("%d %d %d\n", f5(), f6<char>(), f6<long>());
  printf("%d %d %d %d\n", f1(), f2<char>(), f2<long>(), f3());
  printf("%d %d %d %d %d\n", f4(), C1{}.m, C2{}.m, C3{}.m, ft(1));
}

// CHECK: 31 304 1011
// CHECK-NEXT: 1 1 8 33
// CHECK-NEXT: 44 14 15 16 17
