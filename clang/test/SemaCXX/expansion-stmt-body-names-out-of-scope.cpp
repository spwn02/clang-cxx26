// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The declarations in the body of an expansion statement are in the scope of
// their block. The context of the statement has those of all of the blocks, and
// a lambda or a local class found the ones of a block that had ended: it named
// another variable than the one that is in scope.

int q = 7;
struct T { static constexpr int v = 1; };
enum { E = 2 };
constexpr int fn() { return 4; }
template <class U> struct TT { static constexpr int v = 5; };

constexpr int lambda() {
  int q = 3, s = 0;
  template for (auto x : {1, 2}) {
    { struct T { int z; }; enum { E = 20 }; int q = 30; int fn(int); using TT = int; (void)q; }
    auto l = [&] { return T::v + 10 * E + 100 * q + 1000 * fn() + 10000 * TT<int>::v; };
    s = l();
  }
  return s;
}
static_assert(lambda() == 54321);

constexpr int local_class() {
  int s = 0;
  template for (auto x : {1, 2}) {
    { struct T { int z; }; enum { E = 20 }; int fn(int); using TT = int; }
    struct L {
      constexpr int m() { return T::v + 10 * E + 1000 * fn() + 10000 * TT<int>::v; }
    };
    s = L{}.m();
  }
  return s;
}
static_assert(local_class() == 54021);

constexpr int nested() {
  int q = 6, s = 0;
  template for (auto x : {1, 2}) {
    template for (auto y : {1, 2}) {
      { int q = 60; (void)q; }
      auto l = [&](auto z) { return [=] { return q + z; }(); };
      s += l(1);
    }
    { int q = 70; (void)q; }
    s += [&] { return q; }();
  }
  return s;
}
static_assert(nested() == 4 * 7 + 2 * 6);

template <class A> constexpr int in_template(A a) {
  A q = 6;
  int s = 0;
  template for (auto x : {1, 2}) {
    { A q = 60; (void)q; }
    auto l = [&] { return q; };
    s += l();
  }
  return s;
}
static_assert(in_template(1) == 12);

constexpr int inner_one_is_in_scope() {
  int q = 6, s = 0;
  template for (auto x : {1, 2}) {
    int q = 8;
    { int q = 60; (void)q; }
    auto l = [&] { return q; };
    s += l();
  }
  return s;
}
static_assert(inner_one_is_in_scope() == 16);

constexpr int expansion_variable() {
  int x = 9, s = 0;
  template for (auto x : {1, 2}) {
    { int x = 90; (void)x; }
    s += [&] { return x; }();
  }
  return s + x;
}
static_assert(expansion_variable() == 12);

constexpr int structured_binding() {
  struct P { int a, b; } p{1, 2};
  int a = 7, s = 0;
  template for (auto x : {1, 2}) {
    { auto [a, b] = p; s += a + b; }
    s += [&] { return a; }();
  }
  return s;
}
static_assert(structured_binding() == 20);

int not_in_scope() {
  int s = 0;
  template for (auto x : {1, 2}) {
    { int gone = 1; s += gone; struct Gone {}; }
    (void)[&] { return gone; }; // expected-error {{use of undeclared identifier 'gone'}}
  }
  template for (auto x : {1, 2}) {
    { struct Gone {}; }
    struct L { Gone g; }; // expected-error {{unknown type name 'Gone'}}
  }
  return s;
}
