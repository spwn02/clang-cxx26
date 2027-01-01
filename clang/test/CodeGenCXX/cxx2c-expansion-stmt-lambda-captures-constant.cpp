// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// expected-no-diagnostics

// A lambda in an expansion statement captures a constant that it odr-uses, and
// does not need to capture one whose value it only reads.

constexpr int use(const int &a) { return a; }

constexpr int captures(int a) {
  int s = 0;
  constexpr int c = 7;
  template for (constexpr int i : {1, 2}) {
    auto r = [&] { return use(i) + use(c); };
    auto v = [=] { return use(i) + use(c); };
    auto e = [c, z = i] { return use(c) + use(z); };
    auto n = [&] { return [&] { return use(i) + use(c) + a; }(); };
    auto g = [&](auto x) { return use(i) + x; };
    s += r() + v() + e() + n() + g(a);
  }
  return s;
}
// (8 + 8 + 8 + 9 + 2) + (9 + 9 + 9 + 10 + 3)
static_assert(captures(1) == 75);

template <class T> constexpr int inTemplate(T a) {
  int s = 0;
  constexpr T c = 7;
  template for (constexpr T i : {1, 2}) {
    constexpr T k[2] = {i, 2};
    auto r = [&] { return use(i) + use(c); };
    auto n = [=] { return [=] { return use(i) + a; }(); };
    auto l = [&] { return k[0] + k[1]; };
    s += r() + n() + l();
  }
  return s;
}
static_assert(inTemplate(1) == (8 + 2 + 3) + (9 + 3 + 4));

constexpr int reads(int a) {
  int s = 0;
  const int m = 3;
  template for (constexpr int i : {1, 2}) {
    auto r = [] { return i; };
    auto g = [](auto x) { return i + m + x; };
    struct L {
      int q = 1;
      constexpr int f() { return [this] { return m + q; }(); }
    };
    s += r() + g(a) + L().f();
  }
  return s;
}
static_assert(reads(1) == (1 + 5 + 4) + (2 + 6 + 4));

int run(int a) { return captures(a) + inTemplate(a) + reads(a); }

// The address of the constant is in the closure.
int one() {
  int s = 0;
  template for (constexpr int i : {5}) {
    auto l = [&] { return use(i); };
    s += l();
  }
  return s;
}
// CHECK-LABEL: define {{.*}} @_Z3onev(
// CHECK: store i32 5, ptr [[I:%[a-z0-9.]+]],
// CHECK: store ptr [[I]], ptr %
