// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t | FileCheck %s

// A local class that the body of the initializer of a variable template
// declares depends on the parameters of the template: each specialization has
// its own class, and the members of it have what the parameters are (the
// members that name a template parameter, or have its type, do not have the
// dependent types of the pattern).

#include <stdio.h>

template <class X>
int tv = do {
  struct L { int f() { return sizeof(X); } };
  do_return L{}.f();
};

template <class X>
inline int tw = do {
  struct L {
    X value;
    static int count() { static int c = 0; return ++c; }
  };
  L l{};
  do_return sizeof(l.value) * 10 + L::count();
};

// A partial specialization is a template too.
template <class X> int pv = 0;
template <class X>
int pv<X *> = do {
  struct L { int f() { return sizeof(X) + 1000; } };
  do_return L{}.f();
};

int main() {
  printf("%d %d\n", tv<char>, tv<long>);
  printf("%d %d %d\n", tw<char>, tw<long>, tw<char>);
  printf("%d %d\n", pv<int *>, pv<char *>);
}

// CHECK: 1 8
// CHECK: 11 81 11
// CHECK: 1004 1001
