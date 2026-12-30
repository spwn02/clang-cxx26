// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// The body of a lambda in the declaration of a friend is instantiated while the
// class is being defined, and has no layout: an expression in it that names a
// member of a parameter is not evaluated then.

template <class T> struct C {
  T v;
  struct { T w; };
  T a[2];
  friend constexpr auto f(const C &t) -> decltype([&t] { return t.v + 1; }()) { return t.v + 1; }
  friend constexpr auto g(const C &t) -> decltype([&t] { return t.w * 2; }()) { return t.w * 2; }
  friend constexpr auto h(const C &t) -> decltype([&t] { return t.a[1] - 1; }()) { return t.a[1] - 1; }
  friend constexpr auto k(const C &t) -> decltype([&t] { return &t.v + 1; }()) { return &t.v + 1; }
};
constexpr C<int> c{1, {2}, {3, 4}};
static_assert(f(c) == 2 && g(c) == 4 && h(c) == 3 && k(c) == &c.v + 1);
static_assert(__is_same(decltype(f(c)), int) && __is_same(decltype(f(C<long>())), long) && __is_same(decltype(k(c)), const int *));

// The members of the bases, and the lambda in an alias.
struct A { long l = 1; };
struct B { long b = 2; };
struct V { long w = 3; };
template <class T> struct D : A, B, virtual V {
  T v = 1;
  static D g;
  using E = decltype([] { return &g.b + 1; });
  using F = decltype([] { return &g.w + 1; });
  using H = decltype([] { return __builtin_object_size(&g.v, 1) + (g.b + 1); });
  friend auto m(const D &t) -> decltype([&t] { return t.b + t.w; }()) { return t.b + t.w; }
};
template <class T> D<T> D<T>::g;
static_assert(D<int>::E{}() == &D<int>::g.b + 1);
const long *p = D<int>::F{}();
long q = D<int>::H{}() + m(D<int>::g);
