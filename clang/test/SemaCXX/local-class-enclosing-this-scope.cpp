// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [expr.prim.this]: the 'this' of a default member initializer, of a
// noexcept-specifier or of a trailing return type is the one of the class it
// belongs to, and a member of a class that is defined in it (a local class of a
// lambda) is a member of that other class. The scope of 'this' of the
// initializer is still entered while the parts of the local class that are
// parsed before its members exist (the parameters, the type of a data member)
// are, and the name of a member of the local class was taken for an implicit
// access through that 'this': it was built as a member of the class of the
// initializer ('L::x' is not a member of class 'NSDMI'). The 'this' itself is
// still the one of the initializer there (CXX/drs/cwg18xx.cpp, cwg1837).
//
// Apart from it, the state that says that 'this' is invalid because the
// enclosing declaration is an explicit object one was not part of the context
// that Sema::ContextRAII saves, and a 'this' in a static member of a local class
// in such a declaration said that it was in a function with an explicit object
// parameter.

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

//===----------------------------------------------------------------------===//
// A local class of a lambda in a default member initializer.
//===----------------------------------------------------------------------===//
struct NSDMI {
  int outer = 5;
  int d = [] {
    struct L {
      int x;
      int y = 2;
      decltype(y) z = 3;                              // the type of a member
      int i(int a = sizeof(x)) { return a; }          // a default argument
      int j(decltype(y) a, int b = sizeof(y)) { return a + b; }
      int k() noexcept(noexcept(x)) { return x; }     // a noexcept-specifier
      auto m() -> decltype(x) { return x; }           // a trailing return type
      static int n(int a = sizeof(y)) { return a; }
      int bad(int a = x) { return a; } // expected-error {{invalid use of non-static data member 'x'}}
      static_assert(Same<decltype(z), int>::value, "");
    };
    return L{1}.i() + L{1}.j(1) + L{1}.k() + L{1}.m() + L::n();
  }();
  // The member of the enclosing class is still the one of the enclosing class
  // in the default member initializer itself.
  int e = [this] { return outer; }();
  int f = [] { return sizeof(outer); }();
};

#if __cplusplus >= 202302L
// A parameter-declaration-clause of an explicit object member function: the
// parameters are parsed before the scope of its own declaration is entered.
struct ExplicitNSDMI {
  int d = [] {
    struct L {
      int x;
      int y = 2;
      int f(this L &s, decltype(y) a) { return a; }
      int g(this L &s, int a = sizeof(x)) { return a; }
      auto m(this L &s) -> decltype(x) { return s.x; }
      int bad(this L &s, int a = x) { return a; } // expected-error {{invalid use of non-static data member 'x'}}
    };
    L l{1};
    return l.f(1) + l.g() + l.m();
  }();
};
#endif

//===----------------------------------------------------------------------===//
// A local class of a lambda in the declaration of a member function.
//===----------------------------------------------------------------------===//
struct Decl {
  int outer;
  auto f() -> decltype([] {
    struct L {
      int x;
      int y = 2;
      int i(int a = sizeof(x)) { return a; }
      decltype(y) z = 3;
    };
    return L{1}.i();
  }());
  void g() noexcept(noexcept([] {
    struct L {
      int x;
      int i(int a = sizeof(x)) { return a; }
    };
    return L{1}.i();
  }()));
};

//===----------------------------------------------------------------------===//
// 'this' of a static member of a local class is not the one of the enclosing
// declaration, which is the declaration of an explicit object member function:
// there is no 'this' in the static member function.
//===----------------------------------------------------------------------===//
#if __cplusplus >= 202302L
struct ExplicitDecl {
  int v;
  void f(this ExplicitDecl &) noexcept(noexcept([] {
    struct L {
      static void g() { (void)this; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
    };
  }));
  template <class Self>
  void h(this Self &&) noexcept(noexcept([] {
    struct L {
      static void g() { (void)this; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
    };
  }));
  void i(this ExplicitDecl &, int = [] {
    struct L {
      static void g() { (void)this; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
    };
    return 0;
  }());
};
#endif

//===----------------------------------------------------------------------===//
// 'this' in the members of a local class whose enclosing declaration has one
// (a default member initializer, the noexcept-specifier or the trailing return
// type of a member function): it is the one of the member of the local class,
// never the one of the declaration around it. The late-parsed default arguments
// and bodies of the members of the local class were entered with the scope of
// 'this' of the enclosing declaration still in force, so that a static member
// function (which has none) used the one of the class around it: code was
// accepted that had no object to load 'this' from, and code generation
// asserted. A default argument is no place for 'this' either way.
//===----------------------------------------------------------------------===//
struct StaticMembersNSDMI {
  int x;
  int d = [] {
    struct L {
      int y;
      static int a() { return this->x; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static unsigned long b() { return sizeof(this); } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static void c() { auto p = this; (void)p; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static void e() { (void)[this] {}; } // expected-error {{'this' cannot be captured in this context}}
      static void f() { (void)[=] { return this; }; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static int g(int a = sizeof(this)) { return a; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int h(int a = sizeof(this->y)) { return a; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int i(int a = this->y) { return a; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static int j(int a = this->y) { return a; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      // The non-static members have a 'this' of their own.
      int k() { return this->y + int(sizeof(this)); }
      int l() { auto p = this; return p->y; }
      int m() { return [this] { return y; }(); }
    };
    return 0;
  }();
};

struct StaticMembersHosts {
  int x;
  void f() noexcept(noexcept([] {
    struct L {
      static int a() { return this->x; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static unsigned long b() { return sizeof(this); } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int c() { return sizeof(this); }
    };
    return 0;
  }()));
  auto g() -> decltype([] {
    struct L {
      static int a() { return this->x; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static unsigned long b() { return sizeof(this); } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int c() { return sizeof(this); }
    };
    return 0;
  }());
  static auto h() -> decltype([] {
    struct L {
      static int a() { return this->x; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static unsigned long b() { return sizeof(this); } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int c() { return sizeof(this); }
    };
    return 0;
  }());
  static void i() noexcept(noexcept([] {
    struct L {
      static int a() { return this->x; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static unsigned long b() { return sizeof(this); } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int c() { return sizeof(this); }
    };
    return 0;
  }()));
};

#if __cplusplus >= 202302L
// The default argument of a member function with an implicit object parameter,
// in the declaration of an explicit object member function: the wording was
// that of an explicit object function ('this' in a function with an explicit
// object parameter), which the member of the local class is not.
struct ExplicitHosts {
  int x;
  template <class Self>
  auto h(this Self &&, int a = [] {
    struct L {
      int y;
      int c(int z = sizeof(this->y)) { return z; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      static int d(int z = sizeof(this)) { return z; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
      int e() { return y; }
    };
    return 0;
  }()) { return a; }
  void f(this ExplicitHosts &, int = [] {
    struct L {
      int y;
      int c(int z = sizeof(this->y)) { return z; } // expected-error {{invalid use of 'this' outside of a non-static member function}}
    };
    return 0;
  }());
};
#endif

//===----------------------------------------------------------------------===//
// A local class of a lambda in a member function that has a 'this': the
// members of the local class are its own as well.
//===----------------------------------------------------------------------===//
struct Body {
  int outer;
  int f() {
    return [this] {
      struct L {
        int x;
        int i(int a = sizeof(x)) { return a; }
        int bad(int a = x) { return a; } // expected-error {{invalid use of non-static data member 'x'}}
      };
      return L{1}.i() + outer;
    }();
  }
};

//===----------------------------------------------------------------------===//
// A class template.
//===----------------------------------------------------------------------===//
template <class T> struct TemplateNSDMI {
  int d = [] {
    struct L {
      T x;
      T y = T();
      int i(int a = sizeof(x)) { return a; }
      int j(decltype(y) a) { return sizeof(a); }
#if __cplusplus >= 202302L
      int k(this L &s, decltype(y) a, int b = sizeof(x)) { return sizeof(a) + b; }
#endif
    };
    L l{T()};
    int r = l.i() + l.j(T());
#if __cplusplus >= 202302L
    r += l.k(T());
#endif
    return r;
  }();
};
TemplateNSDMI<short> templateNSDMI;
