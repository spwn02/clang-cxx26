// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -fsyntax-only -Wcast-align -Wno-unused-value -Wno-invalid-offsetof -verify %s

// Nothing asks for the layout of a class while it is being defined: a layout
// that is made then is wrong, and is kept.

struct B { int b = 11; };
struct C : B {
  auto m(const C &t) -> decltype([&t] { return t.b + 1; }()) { return t.b + 1; }
  int v = 1;
  long z = 5;
};
static_assert(sizeof(C) == 16);
static_assert(__builtin_offsetof(C, z) == 8);

struct __attribute__((packed)) Packed {
  char v = 1;
  long z = 5;
  auto f(const Packed &t) -> decltype([&t] { return &t.z; }()) { return &t.z; } // expected-warning {{taking address of packed member 'z'}}
  long y = 6;
};
static_assert(sizeof(Packed) == 17);

struct Cast : B {
  int v = 1;
  char a[8] = {};
  auto g() -> decltype((const long *)&a[1]) { return 0; } // expected-warning {{increases required alignment from 1 to 8}}
  auto h() -> decltype([this] { return (const long *)&a[1]; }()) { return 0; } // expected-warning {{increases required alignment from 1 to 8}}
  long y = 6;
};
static_assert(sizeof(Cast) == 24);

struct Offsets : B {
  int v = 1;
  long w = 2;
  static constexpr auto o = __builtin_offsetof(B, b);
  long y;
};
static_assert(sizeof(Offsets) == 24);
