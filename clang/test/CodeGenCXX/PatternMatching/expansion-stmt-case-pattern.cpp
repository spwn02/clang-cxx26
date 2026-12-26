// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A pattern in the heading of an expansion statement filters its body: each
// expansion tests its element against the pattern, and runs the body for the
// elements that match.

struct Pair { int a; int b; };

// O0-LABEL: define {{.*}} @_Z8filteredRA3_4Pair(
// O0: expand.nxt.0:
// O0: icmp eq i32 %{{.*}}, 0
// O0: expand.nxt.1:
// O0: icmp eq i32 %{{.*}}, 0
// O0: expand.nxt.2:
// O0: icmp eq i32 %{{.*}}, 0
// O0: ret i32
int filtered(Pair (&ps)[3]) {
  int s = 0;
  template for (case [auto x, 0] : ps) { s += x; }
  return s;
}

// The elements that match, 1 and 3 and 4, then the two 2 of the list, and the
// elements of the array before the one that breaks the expansion, but not the
// one that continues it.
// O2-LABEL: define {{.*}} @_Z9constantsv(
// O2: ret i32 4208
int constants() {
  Pair ps[] = {{1, 0}, {2, 1}, {3, 0}, {4, 0}};
  int a[] = {1, 2, 3, 4, 5};
  int s = 0;
  template for (case [auto x, 0] : ps) { s += x; }
  template for (case 2 : {1, 2, 3, 2}) { s += 100; }
  template for (case auto x : a) {
    if (x == 2)
      continue;
    if (x == 4)
      break;
    s += 1000 * x;
  }
  return s;
}

// A range of a template.
template <class T, int N>
int sum_zero_second(T (&arr)[N]) {
  int s = 0;
  template for (case [auto x, 0] : arr) { s += x; }
  return s;
}

// O2-LABEL: define {{.*}} @_Z3usev(
// O2: ret i32 4
int use() {
  Pair ps[] = {{1, 0}, {2, 5}, {3, 0}};
  return sum_zero_second(ps);
}
