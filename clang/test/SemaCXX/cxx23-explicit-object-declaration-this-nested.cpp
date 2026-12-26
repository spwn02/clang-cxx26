// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// The declaration of an explicit object member function has no 'this'
// ([expr.prim.this]), and no 'this' of an enclosing class either. Where it is
// parsed in a context that has a 'this' of its own (a default member
// initializer, a noexcept-specifier, a trailing return type, a default
// argument, a contract specifier or a requires-clause of the member of a class
// that encloses it through a lambda), the names are looked up in its class, as
// they are for a member function with an implicit object, and a data member of
// that class in an unevaluated operand is well-formed. The scope of 'this' of
// the declaration was left out and the one of the enclosing class stayed, so
// the data member was looked up in the enclosing class ('x' is not a member of
// class 'Outer'). See cxx23-explicit-object-declaration-this.cpp for the
// declarations outside of such contexts.

// A default member initializer.
struct NSDMI {
  int d = []{
    struct L {
      int x;
      auto f(this L &s) -> decltype(x) { return s.x; }
      void n(this L &) noexcept(sizeof(x) > 0) {}
      auto i(this L &s, int a = sizeof(x)) -> int { return s.x + a; }
    };
    L l{3};
    l.n();
    return l.f() + l.i();
  }();
};

// A noexcept-specifier of the enclosing member.
struct Noexcept {
  void m() noexcept(noexcept([]{
    struct L { int x; auto f(this L &) -> decltype(x) { return 0; } };
    return 0;
  }()));
};

// A trailing return type of the enclosing member.
struct Trailing {
  auto m() -> decltype([]{
    struct L { int x; auto f(this L &) -> decltype(x) { return 0; } };
    return 0;
  }());
};

// A default argument of the enclosing member.
struct DefaultArgument {
  int m(int a = []{
    struct L { int x; auto f(this L &s) -> decltype(x) { return s.x; } };
    L l{4};
    return l.f();
  }());
};

#if __cplusplus > 202302L
// A contract specifier, of a member and of a function that is not one.
struct Contract {
  void m() pre([]{
    struct L { int x; auto f(this L &) -> decltype(x) { return 1; } };
    L l{1};
    return l.f() > 0;
  }());
  void p() post([]{
    struct L { int x; auto f(this L &) -> decltype(x) { return 1; } };
    L l{1};
    return l.f() > 0;
  }());
};
int contract_free(int a) pre([]{
  struct L { int x; auto f(this L &s) -> decltype(x) { return s.x; } };
  L l{1};
  return l.f() > 0;
}());
#endif

// Two levels of enclosing contexts that each have a 'this' of their own.
struct Levels {
  int a = []{
    struct Mid {
      int mid;
      int m = []{
        struct L { int x; auto f(this L &s) -> decltype(x) { return s.x; } };
        L l{2};
        return l.f();
      }();
      auto f(this Mid &s) -> decltype(mid) { return s.mid; }
    };
    Mid mm{1};
    return mm.f() + mm.m;
  }();
};

// A class template, where a member of the local class may have a
// requires-clause.
template <class T> struct Template {
  int d = []{
    struct L {
      T x;
      auto f(this L &s) -> decltype(x) { return s.x; }
      auto h(this L &s) -> T requires (sizeof(x) > 0) { return s.x; }
      void n(this L &) noexcept(sizeof(x) > 0) {}
    };
    L l{};
    l.n();
    return l.f() + l.h();
  }();
  auto m() -> decltype([]{
    struct L { T x; auto f(this L &) -> decltype(x) { return T(); } };
    return 0;
  }());
  void p() noexcept(noexcept([]{
    struct L { T x; auto f(this L &) -> decltype(x) { return T(); } };
    return 0;
  }()));
};
Template<int> instantiated;

// A static data member and a static member function have no 'this', and the
// body of a member function has the one of its own class.
struct Static {
  static inline int d = []{
    struct L { int x; auto f(this L &s) -> decltype(x) { return s.x; } };
    L l{1};
    return l.f();
  }();
  static int g() {
    struct L { int x; auto f(this L &s) -> decltype(x) { return s.x; } };
    L l{1};
    return l.f();
  }
  int h() {
    struct L { int x; auto f(this L &s) -> decltype(x) { return s.x; } };
    L l{1};
    return l.f();
  }
};

// The names of the enclosing class are still found, as they are from any
// local class.
struct Enclosing {
  int outer = 1;
  int d = []{
    struct L {
      int x;
      auto f(this L &) -> decltype(outer) { return 0; }
    };
    L l{};
    return l.f();
  }();
};

// 'this', and a call of a member function without an object, are rejected in
// the declaration, whatever encloses it.
struct Rejected {
  int d = []{
    struct L {
      int x;
      bool ok() const { return true; }
      auto a(this L &) -> decltype(this) { __builtin_trap(); } // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
      auto b(this L &) -> decltype(this->x) { __builtin_trap(); } // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
      auto d(this L &) -> decltype(ok()) { __builtin_trap(); } // expected-error {{call to non-static member function without an object argument}}
      void f(this L &) noexcept(ok()) {} // expected-error {{call to non-static member function without an object argument}}
    };
    return 0;
  }();
};

// The function with an implicit object keeps its 'this', whatever encloses it.
struct Controls {
  int d = []{
    struct L {
      int x;
      bool ok() const { return true; }
      auto i() -> decltype(this->x) { return x; }
      auto j() -> decltype(ok()) { return true; }
      void n() noexcept(noexcept(ok())) {}
    };
    return 0;
  }();
};
