// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s -fexperimental-new-constant-interpreter

// A new-expression creates an object and modifies none ([dcl.type.cv]p4), so a
// const member can be created. What is undefined is to create an object in the
// storage of a const complete object ([basic.life]).

namespace std {
using size_t = decltype(sizeof(0));
}
constexpr void *operator new(std::size_t, void *p) { return p; }
constexpr void *operator new[](std::size_t, void *p) { return p; }

union Named { int other; const int n; };

constexpr int inactive(int v) {
  Named u{0};
  ::new (const_cast<int *>(&u.n)) const int(v);
  return u.n;
}
static_assert(inactive(42) == 42);

constexpr int unqualifiedType(int v) {
  Named u{0};
  ::new (const_cast<int *>(&u.n)) int(v);
  return u.n;
}
static_assert(unqualifiedType(42) == 42);

constexpr int again() {
  Named u{0};
  ::new (const_cast<int *>(&u.n)) const int(1);
  ::new (const_cast<int *>(&u.n)) const int(2);
  int first = u.n;
  ::new (&u.other) int(3);
  return first * 10 + u.other;
}
static_assert(again() == 23);

struct Cell {
  bool engaged;
  union { char none; const int n; };
  constexpr Cell() : engaged(false), none(0) {}
  constexpr Cell(int v) : engaged(true) { ::new (const_cast<int *>(&n)) const int(v); }
  constexpr Cell(Cell &&other) : engaged(other.engaged), none(0) {
    if (engaged)
      ::new (const_cast<int *>(&n)) const int(other.n);
  }
};
constexpr int moved(int v) {
  Cell a(v);
  Cell b(static_cast<Cell &&>(a));
  return b.engaged ? b.n : -1;
}
static_assert(moved(7) == 7);
constexpr Cell global(5);
static_assert(global.n == 5);

struct Point { int x; const int y; constexpr Point(int x, int y) : x(x), y(y) {} };
union Classes { int other; const Point p; constexpr Classes() : other(0) {} };
constexpr int classMember() {
  Classes u;
  ::new (const_cast<Point *>(&u.p)) const Point(3, 4);
  return u.p.x * 10 + u.p.y;
}
static_assert(classMember() == 34);

union Arrays { int other; const int a[2]; };
constexpr int arrayMember() {
  Arrays u{0};
  ::new (const_cast<int(*)[2]>(&u.a)) const int[2]{5, 6};
  return u.a[0] * 10 + u.a[1];
}
static_assert(arrayMember() == 56);

struct Direct { const int n; };
constexpr int directMember() {
  Direct d{1};
  ::new (const_cast<int *>(&d.n)) const int(9);
  return d.n;
}
static_assert(directMember() == 9);

// Still errors.

constexpr int assign() {
  Named u{0};
  ::new (const_cast<int *>(&u.n)) const int(1);
  *const_cast<int *>(&u.n) = 2; // expected-note {{modification of object of const-qualified type 'const int' is not allowed in a constant expression}}
  return u.n;
}
static_assert(assign() == 2); // expected-error {{not an integral constant expression}} expected-note {{in call to 'assign()'}}

constexpr int increment() {
  Direct d{1};
  ++*const_cast<int *>(&d.n); // expected-note {{modification of object of const-qualified type 'const int' is not allowed in a constant expression}}
  return d.n;
}
static_assert(increment() == 2); // expected-error {{not an integral constant expression}} expected-note {{in call to 'increment()'}}

constexpr int constVariable() {
  const int n = 1;
  ::new (const_cast<int *>(&n)) const int(2); // expected-note {{modification of object of const-qualified type 'const int' is not allowed in a constant expression}}
  return n;
}
static_assert(constVariable() == 2); // expected-error {{not an integral constant expression}} expected-note {{in call to 'constVariable()'}}

constexpr int memberOfConst() {
  const Named u{0};
  ::new (const_cast<int *>(&u.n)) const int(2); // expected-note {{modification of object of const-qualified type 'const int' is not allowed in a constant expression}}
  return u.n;
}
static_assert(memberOfConst() == 2); // expected-error {{not an integral constant expression}} expected-note {{in call to 'memberOfConst()'}}

constexpr int mutableMemberOfConst() {
  const Named u{0};
  ::new (const_cast<int *>(&u.other)) int(2); // expected-note {{modification of object of const-qualified type}}
  return u.other;
}
static_assert(mutableMemberOfConst() == 2); // expected-error {{not an integral constant expression}} expected-note {{in call to 'mutableMemberOfConst()'}}
