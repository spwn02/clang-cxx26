// RUN: rm -rf %t && mkdir -p %t
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe %s -o %t/a
// RUN: %t/a | FileCheck %s
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -DEXPLICIT %s -o %t/b
// RUN: %t/b | FileCheck %s
// RUN: %clangxx -std=c++26 -fcontract-evaluation-semantic=observe -DEXPLICIT -O2 %s -o %t/c
// RUN: %t/c | FileCheck %s

// The function-contract-specifier-seq is on the first declaration of a member
// of a class template, and the definition out of the class has none. An
// explicit instantiation of the class made the function from the definition
// only: its contract was never checked, or the compiler crashed.

#include <stdio.h>

extern "C" void __handle_contract_violation_v3(unsigned, unsigned, void *) {
  printf("violation ");
}

template <class T> struct Y {
  int m(const T q) pre(q > 3);
  int n(T q) post(r : r > 3);
  int l(const T q) pre([](T k) { return k > 3; }(q));
  template <class U> int t(const U u, const T q) pre(u > 3 && q > 3);
  struct I { int i(const T q) pre(q > 3); };
  Y() {}
  Y(const T q) pre(q > 3);
  static int s(const T q) pre(q > 3);
};
template <class T> int Y<T>::m(const T q) { return 1; }
template <class T> int Y<T>::n(T q) { return q; }
template <class T> int Y<T>::l(const T q) { return 2; }
template <class T> template <class U> int Y<T>::t(const U u, const T q) { return q; }
template <class T> int Y<T>::I::i(const T q) { return q; }
template <class T> Y<T>::Y(const T q) {}
template <class T> int Y<T>::s(const T q) { return q; }

#ifdef EXPLICIT
template struct Y<int>;
template int Y<int>::t(const long, const int);
#endif

int main() {
  Y<int> z;
  printf("%d\n", z.m(2)); // CHECK: {{^}}violation 1{{$}}
  printf("%d\n", z.m(5)); // CHECK-NEXT: {{^}}1{{$}}
  printf("%d\n", z.n(2)); // CHECK-NEXT: {{^}}violation 2{{$}}
  printf("%d\n", z.n(5)); // CHECK-NEXT: {{^}}5{{$}}
  printf("%d\n", z.l(2)); // CHECK-NEXT: {{^}}violation 2{{$}}
  printf("%d\n", z.l(5)); // CHECK-NEXT: {{^}}2{{$}}
  printf("%d\n", z.t(2L, 5)); // CHECK-NEXT: {{^}}violation 5{{$}}
  printf("%d\n", z.t(5L, 5)); // CHECK-NEXT: {{^}}5{{$}}
  printf("%d\n", Y<int>::I().i(2)); // CHECK-NEXT: {{^}}violation 2{{$}}
  printf("%d\n", Y<int>::I().i(5)); // CHECK-NEXT: {{^}}5{{$}}
  Y<int> a(2);
  Y<int> b(5);
  printf("made\n"); // CHECK-NEXT: {{^}}violation made{{$}}
  printf("%d\n", Y<int>::s(2)); // CHECK-NEXT: {{^}}violation 2{{$}}
  printf("%d\n", Y<int>::s(5)); // CHECK-NEXT: {{^}}5{{$}}
}
