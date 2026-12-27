// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t | FileCheck %s

// The variables and the parameters that a member function of a local class
// declares are used by the function, whatever the expression that has the class
// is: the default member initializer and the default argument that have a
// do-expression with a local class are not evaluated where they are written,
// and what the member functions of the class use is not what a use of the
// expression marks.

#include <stdio.h>

struct S {
  int x = do {
    struct L {
      static int g() { int s = 3; return s * 2; }
      int h(int p) { return p + 1; }
    };
    do_return L::g() + L{}.h(10);
  };
};

int f(int y = do {
        struct L {
          static int g(int q) { int t = q; return t + 100; }
        };
        do_return L::g(5);
      }) {
  return y;
}

// The same in a member function of a class template, and in a nested class of
// the local class.
template <class T> struct U {
  T v = do {
    struct L {
      struct M { static int k() { int w = 7; return w; } };
      static int g() { int s = 4; return s + M::k(); }
    };
    do_return L::g();
  };
};

int main() {
  S s;
  U<int> u;
  printf("%d %d %d %d\n", s.x, f(), f(1), u.v);
}

// s.x is 6 + 11, f() is the default argument 105, f(1) is its argument, and
// u.v is 4 + 7.
// CHECK: 17 105 1 11
