// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

// A redeclaration of a function leaves a parameter without a name, and the
// contract specifier of the function (the first declaration) has a lambda that
// captures the parameter. The contract specifier is made again for the
// redeclaration, and the lambda names the parameter of the redeclaration. A
// parameter that has no name was rejected as one that 'cannot be implicitly
// captured in a lambda expression', where it is not the lambda that is wrong:
// the parameter is the one that the name of the first declaration is for.

int f(const int q) pre([&] { return q > 0; }());
int f(const int);
int f(const int q) { return q; }

int g(const int q) pre([q] { return q > 0; }());
int g(const int);

int h(const int q) pre([k = q] { return k > 0; }());
int h(const int);

int i(const int q) pre([=] { return q > 0; }()) post(r : [&] { return r > 0 && q > 0; }());
int i(const int);

int j(const int q, const int p) pre([&] { return q > 0; }()) pre([&] { return p > 0; }());
int j(const int, const int p);
int j(const int q, const int);

struct S {
  int m(const int q) pre([&] { return q > 0; }());
  friend int fr(const int q) pre([&] { return q > 0; }());
};
int S::m(const int) { return 1; }
int fr(const int) { return 1; }

template <class T> int t(const T q) pre([&] { return q > 0; }());
template <class T> int t(const T) { return 1; }

int use() { return f(1) + g(1) + h(1) + i(1) + j(1, 1) + S().m(1) + fr(1) + t(1); }

// The closure of the lambda holds the parameter that has no name, and the
// lambda reads it.
// CHECK-LABEL: define {{.*}} @_ZN1S1mEi(ptr {{.*}} %this, i32 noundef %0)
// CHECK: store i32 %0, ptr [[ADDR:%[^,]+]], align 4
// CHECK: store ptr [[ADDR]], ptr
// CHECK: {{invoke|call}} {{.*}} @{{.*}}_ZZN1S1mEiENK{{.*}}clEv
// CHECK-LABEL: define {{.*}} @{{.*}}_ZZN1S1mEiENK{{.*}}clEv
// CHECK: icmp sgt i32 %{{.*}}, 0
