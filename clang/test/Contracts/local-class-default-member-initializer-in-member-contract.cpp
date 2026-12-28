// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

// A class that is declared in the lambda-expression of the contract specifier
// of a member function, in the class that has the function, has default member
// initializers, and they name its members. The initializer of a member that is
// parsed when the class is complete is in the context of the local class, and
// the type of 'this' of the initializer was made from the context of the
// function that has the lambda by a walk up the contexts which had assertions
// for a context whose parent is a function: the function of the class is one,
// and so is the lambda's call operator.

struct X {
  int f(int q) pre([] {
    struct B {
      int a = 1;
      int w = a + 1;
    };
    return B().w == 2;
  }()) {
    return q;
  }

  static int s(int q) pre([] {
    struct B {
      int a = 1;
      int w = a + 1;
      int u = this_is_not_used();
      static int this_is_not_used() { return 1; }
    };
    return B().w == 2;
  }()) {
    return q;
  }
};

struct Declared {
  int h(int q) pre([] {
    struct B {
      int a = 1;
      int w = [this] { return a + 1; }();
    };
    return B().w == 2;
  }());
};
int Declared::h(int q) { return q; }

template <class T> struct TX {
  int f(T q) pre([] {
    struct B {
      T a = 1;
      T w = a + 1;
    };
    return B().w == 2;
  }()) {
    return q;
  }
};

int use() { return X().f(1) + X::s(1) + Declared().h(1) + TX<int>().f(1); }

// CHECK-LABEL: define {{.*}} @_Z3usev
// CHECK: call {{.*}} @_ZN1X1fEi
