// RUN: %clang_cc1 -std=c++2d -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++2d -include-pch %t.pch -verify -emit-llvm -o - %s | FileCheck %s
// expected-no-diagnostics

// The filter of an expansion statement with a pattern, a case condition of the
// body of each expansion and, in a template, of the body of the statement, is
// read back from a PCH.

#ifndef HEADER
#define HEADER

struct Pair { int a; int b; };

inline constexpr int plain() {
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}};
  int s = 0;
  template for (case [auto x, 0] : ps) { s += x; }
  return s;
}

template <class T, int N>
constexpr int tmpl(T (&arr)[N]) {
  int s = 0;
  template for (case [auto x, 0] : arr) { s += x; }
  return s;
}

#else

static_assert(plain() == 4);

constexpr int use() {
  Pair ps[] = {{1, 0}, {2, 5}, {3, 0}};
  return tmpl(ps);
}
static_assert(use() == 4);

int g() { return plain() + use(); }

// CHECK-LABEL: define linkonce_odr {{.*}} @_Z5plainv(
// CHECK-COUNT-3: icmp eq i32 %{{[0-9]+}}, 0
// CHECK-LABEL: define linkonce_odr {{.*}} @_Z3usev(
// CHECK-LABEL: define linkonce_odr {{.*}} @_Z4tmplI4PairLi3EEiRAT0__T_(
// CHECK-COUNT-3: icmp eq i32 %{{[0-9]+}}, 0

#endif
