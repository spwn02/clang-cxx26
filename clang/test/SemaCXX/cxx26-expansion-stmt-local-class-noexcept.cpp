// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -Wno-unused %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wno-unused %s

// expected-no-diagnostics

// P1306R5, CWG1484: the members of a local class are instantiated with the
// function, their exception specifications too. The one of a member of a class
// that the body of an expansion statement declares was never substituted when
// it depends on the iteration: that was a crash where it is used.

constexpr long long in_function() {
  long long r = 0;
  template for (constexpr int u : {1, 2, 3}) {
    struct A {
      constexpr A() noexcept(u != 3) {}
      constexpr int f() noexcept(u == 1) { return u; }
      static constexpr int s() noexcept(u == 2) { return u; }
      struct Inner { constexpr void g() noexcept(u != 2) {} };
    };
    A a;
    r = r * 10000 + noexcept(A()) * 1000 + noexcept(a.f()) * 100 +
        noexcept(A::s()) * 10 + noexcept(typename A::Inner().g());
  }
  return r;
}
static_assert(in_function() == 1101'1010'0001);

template <class T> constexpr int in_template() {
  int r = 0;
  template for (auto x : {T(1), T(2)}) {
    using X = decltype(x);
    struct A {
      constexpr int f() noexcept(sizeof(X) == 4) { return 0; }
      constexpr int g() noexcept(noexcept(T(x))) { return 0; }
    };
    r = r * 100 + noexcept(A().f()) * 10 + noexcept(A().g());
  }
  return r;
}
struct Throws {
  int v;
  constexpr Throws(int v) : v(v) {}
  constexpr Throws(const Throws &o) noexcept(false) : v(o.v) {}
};
static_assert(in_template<int>() == 1111);
static_assert(in_template<Throws>() == 1010);
static_assert(in_template<long long>() == 101);
