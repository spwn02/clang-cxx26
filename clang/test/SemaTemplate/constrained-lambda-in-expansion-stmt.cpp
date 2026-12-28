// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// An expansion statement is a level of template parameters for what its body
// declares, and what it declares is made again for each element. The constraints
// of a lambda in the body are kept as they were written: they were checked with
// the arguments of the lambda one level too far out, which left them dependent
// (every constraint was satisfied), and they named what the body declared as it
// was parsed instead of what was declared for the element.

template <class T> concept Int = sizeof(T) == 4;
template <class A, class B> concept Same = __is_same(A, B);

#define CAN(...) (requires { __VA_ARGS__; } ? 1 : 2)

// A constraint that does not name the element.
constexpr int type_constraint() {
  template for (auto u : {1}) {
    auto l = [](Int auto z) { return 1; };
    return CAN(l(1)) * 10 + CAN(l(1L));
  }
}
static_assert(type_constraint() == 12);

constexpr int trailing_clause() {
  template for (auto u : {1}) {
    auto l = []<class Z>(Z z) requires Int<Z> { return 1; };
    return CAN(l(1)) * 10 + CAN(l(1L));
  }
}
static_assert(trailing_clause() == 12);

constexpr int nested() {
  template for (auto u : {1}) {
    template for (auto w : {2}) {
      auto l = [](auto z) { return [](Int auto y) { return 1; }; }(0);
      return CAN(l(1)) * 10 + CAN(l(1L));
    }
  }
}
static_assert(nested() == 12);

// In a template: the levels are those of the template and of the statement.
template <class T> constexpr int in_template(T t) {
  template for (auto u : {1}) {
    auto l = []<class Z>(Z z) requires (Same<Z, T> || Int<Z>) { return 1; };
    return CAN(l(1)) * 100 + CAN(l(1L)) * 10 + CAN(l('c'));
  }
}
static_assert(in_template(1) == 122);
static_assert(in_template(1L) == 112);
static_assert(in_template('c') == 121);

template <class T> struct X {
  template <class U> static constexpr int f(U) {
    int r = 0;
    template for (constexpr int u : {1, (int)sizeof(T)}) {
      auto l = []<class V>(V) requires (u == 8 && Same<V, T> && Int<U>) {};
      r = r * 100 + CAN(l(1)) * 10 + CAN(l(1L));
    }
    return r;
  }
};
static_assert(X<long>::f(1) == (sizeof(long) == 8 ? 2221 : 2222));
static_assert(X<long>::f('c') == 2222);

// A constraint that names the element, or what is declared from it.
constexpr int value() {
  int r = 0;
  template for (constexpr int u : {1, 2, 3}) {
    auto l = [](auto z) requires (u == 2) { return 1; };
    r = r * 10 + CAN(l(0));
  }
  return r;
}
static_assert(value() == 212);

constexpr int type() {
  int r = 0;
  template for (auto u : {1, 'c'}) {
    using U = decltype(u);
    auto l = [](Same<decltype(u)> auto z) { return 1; };
    auto m = [](Same<U> auto z) { return 1; };
    r = r * 10000 + CAN(l(1)) * 1000 + CAN(l('c')) * 100 + CAN(m(1)) * 10 +
        CAN(m('c'));
  }
  return r;
}
static_assert(type() == 12122121);

constexpr int declared_in_the_body() {
  int r = 0;
  template for (constexpr int u : {1, 2}) {
    constexpr int w = u * 2;
    enum { E = u };
    struct A { char m[u]; };
    auto l = [](auto z) requires (w == 4) { return 1; };
    auto m = [](auto z) requires (E == 2) { return 1; };
    auto n = [](auto z) requires (sizeof(A) == 2) { return 1; };
    r = r * 1000 + CAN(l(0)) * 100 + CAN(m(0)) * 10 + CAN(n(0));
  }
  return r;
}
static_assert(declared_in_the_body() == 222111);

struct P { int a; int b; };
constexpr int bindings() {
  int r = 0;
  template for (constexpr auto [a, b] : {P{1, 2}, P{3, 4}}) {
    auto l = [](auto z) requires (a == 3 && b == 4) { return 1; };
    r = r * 10 + CAN(l(0));
  }
  return r;
}
static_assert(bindings() == 21);

constexpr int nested_elements() {
  int r = 0;
  template for (constexpr int u : {1, 2}) {
    template for (constexpr int w : {1, 2}) {
      auto l = [](auto y) {
        return [](auto z) requires (u == 2 && w == 1 && Int<decltype(y)>) {};
      };
      r = r * 100 + CAN(l(0)(0)) * 10 + CAN(l('c')(0));
    }
  }
  return r;
}
static_assert(nested_elements() == 22221222);

template <class... Ts> constexpr int pack(Ts... ts) {
  int r = 0;
  template for (auto x : {ts...}) {
    auto l = [](Same<decltype(x)> auto... z)
      requires (sizeof...(z) == sizeof...(Ts)) {};
    r = r * 100 + CAN(l(1, 1)) * 10 + CAN(l('c', 'c'));
  }
  return r;
}
static_assert(pack(1, 'c') == 1221);
static_assert(pack(1) == 22);

// The lambda is called when the statement is not being expanded any more.
template <int J> constexpr auto returned() {
  template for (constexpr int u : {1, 2}) {
    if constexpr (u == J)
      return [](auto z) requires (u == 2 && Int<decltype(z)>) { return u; };
  }
}
template <class L, class A> concept Callable = requires (L l, A a) { l(a); };
static_assert(!Callable<decltype(returned<1>()), int>);
static_assert(Callable<decltype(returned<2>()), int>);
static_assert(!Callable<decltype(returned<2>()), char>);
static_assert(returned<2>()(0) == 2);

// In a member function of a local class. A generic lambda was not callable
// there: its template parameters were left at the depth that they had in the
// body of the statement.
constexpr int local_class() {
  int r = 0;
  template for (constexpr int u : {1, 2}) {
    struct A {
      int m = [](auto z) { return z; }(1);
      struct B {
        constexpr int f(int d = [](auto z) { return z; }(1)) {
          auto l = [](auto z) requires (u == 2 && Int<decltype(z)>) {};
          return CAN(l(1)) * 10 + CAN(l('c')) + d - 1;
        }
      };
      constexpr int g() { return [*this](auto z) { return m + z; }(-1); }
      constexpr void h() requires (u == 2) {}
    };
    A a;
    r = r * 1000 + typename A::B().f() * 10 + CAN(a.h()) + a.g();
  }
  return r;
}
static_assert(local_class() == 222121);

template <class T> constexpr int local_class_in_template(T t) {
  int r = 0;
  template for (auto u : {t}) {
    template for (constexpr int w : {1, 2}) {
      struct A {
        constexpr int f() {
          auto l = [](Same<T> auto z) requires (w == 2) { return z; };
          return CAN(l(T())) * 10 + CAN(l(nullptr));
        }
      };
      r = r * 100 + A().f();
    }
  }
  return r;
}
static_assert(local_class_in_template(1) == 2212);

// A local class of a function template (an assertion failed: the variable of the
// function was not known where the constraint of the lambda was checked).
template <int I> constexpr int no_statement() {
  constexpr int u = I;
  struct A {
    struct B {
      constexpr int f() {
        auto l = [](auto z) requires (u == 2 && Int<decltype(z)>) {};
        return CAN(l(1)) * 10 + CAN(l('c'));
      }
    };
  };
  return typename A::B().f();
}
static_assert(no_statement<1>() == 22);
static_assert(no_statement<2>() == 12);

void diagnosed() {
  template for (constexpr int u : {1, 2}) { // expected-note {{in instantiation of expansion statement requested here}}
    auto l = [](auto z) requires (u == 2) {}; // expected-note {{candidate template ignored: constraints not satisfied [with z:auto = int]}} \
                                              // expected-note {{because 'u == 2' (1 == 2) evaluated to false}}
    l(0); // expected-error {{no matching function for call to object of type}}
  }
}
