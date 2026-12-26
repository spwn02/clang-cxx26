// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A pattern that is the declaration of the element in the heading of a
// range-based for statement or an expansion statement that has an init-statement
// runs the body for the elements it matches.

struct Pair { int a; int b; };

// O0-LABEL: define {{.*}} @plain(
// O0: for.cond:
// O0: for.body:
// O2-LABEL: define {{.*}} @plain(
// O2: ret i32 360
extern "C" int plain() {
  int a[] = {1, 2, 3};
  int s = 0;
  for (int i = 100; case auto t : a) { s += t * 10 + i; }
  return s;
}

// O0-LABEL: define {{.*}} @plain_filter(
// O2-LABEL: define {{.*}} @plain_filter(
// O2: ret i32 204
extern "C" int plain_filter() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  int s = 0;
  for (int i = 100; case [auto x, 0] : p) { s += x + i; }
  return s;
}

// O0-LABEL: define {{.*}} @expansion(
// O2-LABEL: define {{.*}} @expansion(
// O2: ret i32 306
extern "C" int expansion() {
  int a[] = {1, 2, 3};
  int s = 0;
  template for (int i = 100; case auto t : a) { s += t + i; }
  return s;
}

// O0-LABEL: define {{.*}} @expansion_filter(
// O2-LABEL: define {{.*}} @expansion_filter(
// O2: ret i32 204
extern "C" int expansion_filter() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  int s = 0;
  template for (int i = 100; case [auto x, 0] : p) { s += x + i; }
  return s;
}

template <class T, int N>
int in_template(T (&a)[N]) {
  int s = 0;
  for (int i = 1; case [auto x, 0] : a) { s += x * 10 + i; }
  template for (int i = 1; case [auto x, 0] : a) { s += x * 1000 + i; }
  return s;
}

// O0-LABEL: define {{.*}} @use_in_template(
// O2-LABEL: define {{.*}} @use_in_template(
// O2: ret i32 4044
extern "C" int use_in_template() {
  Pair p[] = {{1, 0}, {2, 1}, {3, 0}};
  return in_template(p);
}
