// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -Wno-unused %s
// expected-no-diagnostics

// P2688R6, P1306R5: a class that the body of an expansion statement declares is
// a class for each iteration, and one for the alternatives of the or-pattern
// whose handler has the expansion statement. The code of each copy of the
// handler names the members of the class that this copy declares: the member of
// the class that they share was not found, and that was a crash.

struct P { int a, b; };

#define BOTH(f, value)                                                         \
  static_assert(f(P{5, 1}) == value);                                          \
  static_assert(f(P{1, 5}) == value);                                          \
  static_assert(f(P{2, 5}) == -1);

constexpr int member_function(P v) {
  int r = 0;
  if (case [int x, 1] or [1, int x] = v) {
    template for (constexpr int u : {1, 2}) {
      struct A { constexpr int h() { return u; } };
      r = r * 10 + A{}.h();
    }
    return r;
  }
  return -1;
}
BOTH(member_function, 12)

constexpr int in_match(P v) {
  return match (v) {
    case [int x, 1] or [1, int x] => do {
      int r = 0;
      template for (constexpr int u : {1, 2}) {
        struct A {
          decltype(x) m = u;
          constexpr A() = default;
          constexpr A(int n) : m(n + u) {}
          constexpr int h() const { return m; }
          constexpr int operator()(int n) const { return n * m; }
          constexpr operator int() const { return m + 1; }
        };
        A a, b(10);
        r = r * 1000 + a.h() * 100 + b(2) + a;
      }
      do_return r;
    };
    case _ => -1;
  };
}
// 1: 100 + 22 + 2; 2: 200 + 24 + 3
BOTH(in_match, 124227)

template <class T> constexpr int members(T v) {
  int r = 0;
  if (case [auto x, 1] or [1, auto x] = v) {
    template for (constexpr int u : {1, 2}) {
      struct A {
        struct Inner { constexpr int g() { return u * 2; } };
        enum E { e = u * 3 };
        enum class F { f = u };
        union { int i; char c; };
        struct { int j; };
        int bits : 4;
        using Type = Inner;
        static constexpr int s() { return u * 4; }
        constexpr int t(int n) { return n + u; }
        constexpr int operator+(int n) { return n + u; }
      };
      A a{};
      a.i = 1;
      a.j = 1;
      a.bits = 1;
      r += A::Inner{}.g() + typename A::Type{}.g() + A::e + (int)A::F::f + A::s() +
           a.t(1) + (a + 1) + a.i + a.j + a.bits;
    }
    return r;
  }
  return -1;
}
// For each u: 2u + 2u + 3u + u + 4u + (1 + u) + (1 + u) + 3
BOTH(members, 52)

// A default member initializer names a constant of the copy that declares the
// class, which the evaluation of another copy has not initialized (also where
// the class is declared outside of an expansion statement).
constexpr int default_initializer(P v) {
  if (case [int x, 1] or [1, int x] = v) {
    constexpr int k = 3;
    struct K { int m = k; };
    int r = K{}.m;
    template for (constexpr int u : {1, 2}) {
      struct A { int m = u; int n = k; };
      r = r * 100 + A{}.m * 10 + A{}.n;
    }
    return r;
  }
  return -1;
}
BOTH(default_initializer, 31323)

constexpr int nested(P v) {
  int r = 0;
  if (case [int x, 1] or [1, int x] = v) {
    template for (constexpr int u : {1, 2}) {
      struct A { constexpr int h() { return u; } };
      template for (constexpr int w : {3, 4}) {
        struct B { A a; constexpr int h() { return a.h() * 10 + w; } };
        r = r * 100 + B{}.h();
      }
    }
    return r;
  }
  return -1;
}
BOTH(nested, 13142324)

constexpr int with_lambda(P v) {
  int r = 0;
  if (case [int x, 1] or [1, int x] = v) {
    template for (constexpr int u : {1, 2}) {
      struct A {
        constexpr int h() {
          auto l = [](auto z) requires (u == 2) { return u; };
          return requires { l(1); } ? 1 : 2;
        }
      };
      auto m = [](A a) { return a.h(); };
      r = r * 10 + m(A{});
    }
    return r;
  }
  return -1;
}
BOTH(with_lambda, 21)
