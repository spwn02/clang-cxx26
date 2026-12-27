// RUN: %clang_cc1 -std=c++11 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++17 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [expr.prim.this]: 'this' shall not appear within the declaration of a static
// member function. [expr.prim.id.general]p2 makes the id-expression that names
// a non-static data member a member access on (*this) where 'this' can be used,
// and p4 lets it be used in an unevaluated operand without one: the operand of
// decltype, sizeof and the noexcept operator, and the requires-clause
// ([temp.pre]p9). The declaration of a static member function that is parsed
// with the scope of 'this' rejected such a name as an implicit use of 'this',
// where the explicit object member function, which has no 'this' either, took
// it (SemaCXX/cxx23-explicit-object-declaration-member-name.cpp). An evaluated
// use is still the implicit use of 'this' it was, and so is the call of a
// member function.

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

//===----------------------------------------------------------------------===//
// A member class.
//===----------------------------------------------------------------------===//
struct Member {
  int v;
  char c[3];
  bool ok();

  static auto a() -> decltype(v);
  static auto b() -> decltype(v + 1L);
  static auto d() -> decltype((c));
  static auto e() -> decltype(sizeof(v));
  static auto f() -> decltype(c[1]);
  static int g() noexcept(noexcept(v + 2));
  static int h() noexcept(sizeof(v) > 0);
  static int i(int = sizeof(v));
  static auto j() -> decltype(v) { return 0; }
  static decltype(v) k() { return 0; }
  template <class T> static auto l(T) -> decltype(v + T());
  constexpr static auto m() -> decltype(v) { return 0; }
  static inline auto n() noexcept(noexcept(v)) -> decltype(v) { return 0; }

};
// The type of the declaration is the type of the member, as the leading return
// type of a static member function has it.
static_assert(Same<decltype(Member::a()), int>::value, "");
static_assert(Same<decltype(Member::b()), long>::value, "");
static_assert(Same<decltype(Member::d()), char (&)[3]>::value, "");
static_assert(Same<decltype(Member::e()), unsigned long>::value, "");
static_assert(Same<decltype(Member::f()), char &>::value, "");
static_assert(noexcept(Member::g()), "");
static_assert(noexcept(Member::h()), "");
static_assert(Same<decltype(Member::j()), int>::value, "");
static_assert(Same<decltype(Member::k()), int>::value, "");
static_assert(Same<decltype(Member::l(1L)), long>::value, "");
static_assert(Same<decltype(Member::l(1.0f)), float>::value, "");
static_assert(Same<decltype(Member::n()), int>::value, "");

//===----------------------------------------------------------------------===//
// Still diagnosed: 'this', the evaluated name of a member, a call of a member
// function.
//===----------------------------------------------------------------------===//
struct Diagnosed {
  int v;
  bool ok();
  static constexpr int sv = 1;

  static auto a() -> decltype(this->v); // expected-error {{'this' cannot be used in a static member function declaration}}
  static auto b() -> decltype(ok()); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
  static int d() noexcept(noexcept(ok())); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
  static int e() noexcept(noexcept(this->v)); // expected-error {{'this' cannot be used in a static member function declaration}}

  // A static member needs no object.
  static auto f() -> decltype(sv);
  static int g() noexcept(sv > 0);
  static_assert(Same<decltype(f()), int>::value, "");
};

//===----------------------------------------------------------------------===//
// The name of the member is looked up where it is declared: a member that is
// declared later is not visible, as in the declaration of any member function.
//===----------------------------------------------------------------------===//
namespace Later {
int v;
struct S {
  static auto a() -> decltype(v);
  char v;
};
static_assert(Same<decltype(S::a()), int>::value, "");
} // namespace Later

//===----------------------------------------------------------------------===//
// A class template: the type of the member is dependent.
//===----------------------------------------------------------------------===//
template <class T> struct Template {
  T v;
  T arr[2];
  static auto a() -> decltype(v) { return T(); }
  static auto b() -> decltype(v + 1) { return 0; }
  static int c() noexcept(noexcept(v));
  static int d() noexcept(sizeof(v) > 2);
  template <class U> static auto f(U) -> decltype(v + U());
};
static_assert(Same<decltype(Template<char>::a()), char>::value, "");
static_assert(Same<decltype(Template<char>::b()), int>::value, "");
static_assert(Same<decltype(Template<long>::b()), long>::value, "");
static_assert(noexcept(Template<int>::d()), "");
static_assert(!noexcept(Template<char>::d()), "");
static_assert(Same<decltype(Template<int>::f(1.0)), double>::value, "");
void use_template() {
  (void)Template<int>::a();
  (void)Template<int>::b();
  (void)Template<int>::c();
  (void)Template<int>::f(1);
}

//===----------------------------------------------------------------------===//
// A local class, and a local class in a lambda.
//===----------------------------------------------------------------------===//
void local() {
  struct L {
    int v;
    static auto a() -> decltype(v) { return 1; }
    static int b() noexcept(noexcept(v));
    static int c() noexcept(sizeof(v) > 0) { return 2; }
    static auto d() -> decltype(this->v); // expected-error {{'this' cannot be used in a static member function declaration}}
  };
  static_assert(Same<decltype(L::a()), int>::value, "");
  static_assert(noexcept(L::b()), "");
  (void)L::a();
  (void)L::c();
}
void local_in_lambda() {
#if __cplusplus >= 201402L
  auto l = [] {
    struct L {
      char v;
      static auto a() -> decltype(v) { return 1; }
      int arr[4];
      static auto b() -> decltype(sizeof(arr)) { return 1; }
    };
    static_assert(Same<decltype(L::a()), char>::value, "");
    return L::a() + L::b();
  };
  (void)l();
#endif
}
template <class T> void local_in_template() {
  struct L {
    T v;
    static auto a() -> decltype(v) { return T(); }
  };
  static_assert(Same<decltype(L::a()), T>::value, "");
  (void)L::a();
}
template void local_in_template<short>();

//===----------------------------------------------------------------------===//
// The requires-clause is an unevaluated operand ([temp.pre]p9) too.
//===----------------------------------------------------------------------===//
#if __cplusplus >= 202002L
struct Requires {
  int v;
  bool ok();

  template <class T> static auto a(T) -> int requires (sizeof(v) > 0);
  template <class T> static auto b(T) -> int requires (v > 0);
  template <class T> static auto c(T) -> int requires (sizeof(v) > 0) && (sizeof(T) > 0);
  template <class T> static auto d(T) -> int requires (ok()); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
  template <class T> static auto e(T) -> int requires (this->v > 0); // expected-error {{'this' cannot be used in a static member function declaration}}
  template <class T> static auto f(T) -> decltype(v) requires (sizeof(v) > 0);
};
#endif

//===----------------------------------------------------------------------===//
// An operator that is a static member function.
//===----------------------------------------------------------------------===//
#if __cplusplus >= 202302L
struct Call {
  int v;
  static auto operator()(int) -> decltype(v);
  static auto operator[](int) -> decltype(v);
  static auto operator()(long) -> decltype(this->v); // expected-error {{'this' cannot be used in a static member function declaration}}
};
#endif

//===----------------------------------------------------------------------===//
// A data member of a base class that is a template parameter: the declaration
// of the static member function of the instantiation has the member by its
// name in the same way as the one of the template.
//===----------------------------------------------------------------------===//
namespace DependentBase {
struct B {
  int v;
  char c[2];
};
template <class T> struct Derived : T {
  static auto a() -> decltype(T::v) { return 1; }
  static auto b() -> decltype(sizeof(T::c)) { return 2; }
  static int c() noexcept(noexcept(T::v)) { return 3; }
  static int d() noexcept(sizeof(T::v) > 0);
  template <class U> static auto e(U) -> decltype(T::v + U()) { return 4; }
  static int g(int = sizeof(T::v)) { return 5; }
};
template <class T> struct UsingBase : T {
  using T::v;
  static auto a() -> decltype(v) { return 1; }
  static auto b() -> decltype(v + 1L) { return 2; }
};
template <class T> struct Bad : T {
  static auto a() -> decltype(this->v); // expected-error {{'this' cannot be used in a static member function declaration}}
};
template struct Derived<B>;
template struct UsingBase<B>;
static_assert(Same<decltype(Derived<B>::a()), int>::value, "");
static_assert(Same<decltype(Derived<B>::b()), decltype(sizeof(0))>::value, "");
static_assert(Same<decltype(Derived<B>::e(1L)), long>::value, "");
static_assert(noexcept(Derived<B>::c()), "");
static_assert(noexcept(Derived<B>::d()), "");
static_assert(Same<decltype(UsingBase<B>::a()), int>::value, "");
static_assert(Same<decltype(UsingBase<B>::b()), long>::value, "");
} // namespace DependentBase

//===----------------------------------------------------------------------===//
// A lambda-expression in the declaration, that defines a local class: its
// members have 'this' of their own, which is not the one of the declaration.
//===----------------------------------------------------------------------===//
#if __cplusplus >= 202002L
namespace LocalClassInDeclaration {
struct S {
  int v;
  static auto a() -> decltype([] {
    struct L {
      int y = 2;
      auto g() -> decltype(y) { return y; }
      int h(int z = sizeof(y)) noexcept(noexcept(y)) { return y + z; }
      static int i() { return 1; }
    };
    return 0;
  }());
  static int b() noexcept(noexcept([] {
    struct L {
      int y = 2;
      auto g() -> decltype(y) { return y; }
    };
    return 0;
  }()));
  // 'this' of the declaration of the function itself is still diagnosed, with
  // the members of the local class around it.
  static auto c() -> decltype([] { // expected-note {{explicitly capture 'this'}}
    struct L {
      int y = 2;
      auto g() -> decltype(y) { return y; }
    };
    return this->v; // expected-error {{'this' cannot be implicitly captured in this context}}
  }());
  static auto d() -> decltype([this] { return 1; }()); // expected-error {{'this' cannot be used in a static member function declaration}}
};
void local() {
  struct H {
    static auto a() -> decltype([] {
      struct L {
        int y = 2;
        auto g() -> decltype(y) { return y; }
      };
      return 0;
    }());
  };
}
} // namespace LocalClassInDeclaration
#endif

//===----------------------------------------------------------------------===//
// The definition of a static member function outside of its class does not
// repeat 'static', and the declaration of the class is the one that has the
// member by its name.
//===----------------------------------------------------------------------===//
namespace OutOfLine {
struct X {
  int m;
  char c[3];
  bool ok();

  static auto a() -> decltype(m);
  static auto b() -> decltype(X::m);
  static auto d() noexcept(noexcept(m)) -> decltype(sizeof(m));
  static auto e(int) -> decltype(m);
  static auto e(long) -> decltype(m + 1L);
  template <class U> static auto f(U) -> decltype(m + U());
  static auto g() -> decltype(this->m); // expected-error {{'this' cannot be used in a static member function declaration}}
  static auto h() -> decltype(ok()); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
  auto i() -> decltype(m);
  static auto j(int) -> decltype(m);
  auto j(long) -> decltype(m);
  static auto k(int) -> decltype(m);
  template <class U> auto k(U) -> decltype(m);
  template <class U> static auto l(U) -> decltype(m);
  auto l(int) -> decltype(m);
  static auto n(...) -> decltype(m);
  auto n(int) -> decltype(m);
  static auto p(int, char) -> decltype(m);
  auto p(int) -> decltype(m);
  auto p(long) -> decltype(m);
  static auto q(int) -> decltype(m);
  auto q(long) -> decltype(m);
#if __cplusplus >= 202302L
  static auto operator()(int) -> decltype(m);
#endif
};
auto X::a() -> decltype(m) { return 1; }
auto X::b() -> decltype(X::m) { return 2; }
auto X::d() noexcept(noexcept(m)) -> decltype(sizeof(m)) { return sizeof(m); }
auto X::e(int) -> decltype(m) { return 3; }
auto X::e(long) -> decltype(m + 1L) { return 4; }
template <class U> auto X::f(U) -> decltype(m + U()) { return 5; }
auto X::g() -> decltype(this->m) { return 6; } // expected-error {{'this' cannot be used in a static member function declaration}}
auto X::h() -> decltype(ok()) { return 7; } // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
auto X::i() -> decltype(m) { return m; }
// A name that is a static and a non-static member function: the definition is
// told to be one of them by its parameters (the same parameter-type-list is not
// both), and a function template by the template-head.
auto X::j(int) -> decltype(m) { return 8; }
auto X::j(long) -> decltype(m) { return m; }
auto X::k(int) -> decltype(m) { return 10; }
template <class U> auto X::k(U) -> decltype(m) { return m; }
template <class U> auto X::l(U) -> decltype(m) { return 11; }
auto X::l(int) -> decltype(m) { return m; }
auto X::n(...) -> decltype(m) { return 12; }
auto X::n(int) -> decltype(m) { return m; }
auto X::p(int, char) -> decltype(m) { return 13; }
auto X::p(int) -> decltype(m) { return m; }
auto X::p(long) -> decltype(this->m) { return m; }
auto X::q(int) -> decltype(this->m) { return 14; } // expected-error {{'this' cannot be used in a static member function declaration}}
auto X::q(long) -> decltype(this->m) { return m; }
#if __cplusplus >= 202302L
auto X::operator()(int) -> decltype(m) { return 9; }
#endif
static_assert(Same<decltype(X::a()), int>::value, "");
static_assert(Same<decltype(X::b()), int>::value, "");
static_assert(Same<decltype(X::d()), decltype(sizeof(0))>::value, "");
static_assert(Same<decltype(X::e(1L)), long>::value, "");
static_assert(Same<decltype(X::f(1L)), long>::value, "");

// A different return type is still a different declaration.
struct Y {
  int m;
  static auto a() -> decltype(m);
};
auto Y::a() -> decltype(m + 1L) { return 1; } // expected-error {{return type of out-of-line definition of 'OutOfLine::Y::a' differs from that in the declaration}}
                                              // expected-note@-3 {{previous declaration is here}}

template <class T> struct A {
  T m;
  static auto a() -> decltype(m);
  static auto b() -> decltype(A::m);
  static auto c() -> decltype(A<T>::m);
  static auto d() noexcept(noexcept(m)) -> decltype(sizeof(m));
  auto e() -> decltype(m);
};
template <class T> auto A<T>::a() -> decltype(m) { return T(); }
template <class T> auto A<T>::b() -> decltype(A::m) { return T(); }
template <class T> auto A<T>::c() -> decltype(A<T>::m) { return T(); }
template <class T> auto A<T>::d() noexcept(noexcept(m)) -> decltype(sizeof(m)) { return sizeof(m); }
template <class T> auto A<T>::e() -> decltype(m) { return m; }
static_assert(Same<decltype(A<char>::a()), char>::value, "");
static_assert(Same<decltype(A<char>::b()), char>::value, "");
static_assert(Same<decltype(A<char>::c()), char>::value, "");
void use() {
  (void)A<int>::a();
  (void)A<int>::b();
  (void)A<int>::c();
  (void)A<int>::d();
}

// An overload set of static and non-static member functions of a template.
template <class T> struct Overloads {
  T m;
  static auto f(int) -> decltype(m);
  auto f(long) -> decltype(m);
  static auto g(int) -> decltype(m);
  template <class U> auto g(U) -> decltype(m);
};
template <class T> auto Overloads<T>::f(int) -> decltype(m) { return T(); }
template <class T> auto Overloads<T>::f(long) -> decltype(m) { return m; }
template <class T> auto Overloads<T>::g(int) -> decltype(m) { return T(); }
template <class T> template <class U> auto Overloads<T>::g(U) -> decltype(m) { return m; }
static_assert(Same<decltype(Overloads<char>::f(1)), char>::value, "");
static_assert(Same<decltype(Overloads<char>::g(1)), char>::value, "");

// 'this' is still diagnosed in the declaration of a static member function of
// a template, and in its definition outside of the class.
template <class T> struct Bad {
  T m;
  static auto f() -> decltype(this->m); // expected-error {{'this' cannot be used in a static member function declaration}}
};
template <class T> auto Bad<T>::f() -> decltype(this->m) { return T(); } // expected-error {{'this' cannot be used in a static member function declaration}}
} // namespace OutOfLine

//===----------------------------------------------------------------------===//
// The definition of a member that has a static and a non-static overload,
// where the overloads are templates (written as one or deduced from 'auto'),
// the definition is the specialization that a template-id names, or the class
// is a template whose parameter types are dependent: the declarator tells which
// of them it is by what it names and by its parameters, as for the others.
//===----------------------------------------------------------------------===//
namespace TemplateOverloads {
struct M {
  int m;
  template <class U> static auto h(U) -> decltype(m);
  template <class U> static auto i(U) -> decltype(m);
  auto i(long) -> decltype(m);
  template <class U> static auto j(U, U) -> decltype(m);
  template <class U> auto j(U) -> decltype(m);
  template <class U> static auto k(U) -> decltype(m);
};
// A specialization is named by a template-id: its parameters are the ones of
// the specialization, not the ones of the template (or of the overloads that are
// not templates).
template <> auto M::h<char>(char) -> decltype(m) { return 1; }
template <> auto M::i<char>(char) -> decltype(m) { return 2; }
template <> auto M::j<char>(char, char) -> decltype(m) { return 3; }
template <> auto M::k<char>(char) -> decltype(this->m) { return 4; } // expected-error {{'this' cannot be used in a static member function declaration}}
template <class U> auto M::i(U) -> decltype(m) { return 5; }
auto M::i(long) -> decltype(this->m) { return m; }
template <class U> auto M::j(U) -> decltype(this->m) { return m; }
static_assert(Same<decltype(M::h<char>('a')), int>::value, "");
static_assert(Same<decltype(M::i<char>('a')), int>::value, "");
static_assert(Same<decltype(M{}.i(1L)), int>::value, "");
static_assert(Same<decltype(M::j<char>('a', 'b')), int>::value, "");

template <class T> struct C {
  T m;
  // The parameter of the static function depends on the template parameter,
  // the one of the other does not: they are not the same function.
  static auto i(T) -> decltype(m);
  auto i(long) -> decltype(m);
  static auto j(T *) -> T;
  auto j(int) -> decltype(m);
  static auto k(T) -> decltype(m);
  auto k(T, int) -> decltype(m);
};
template <class T> auto C<T>::i(T) -> decltype(m) { return T(); }
template <class T> auto C<T>::i(long) -> decltype(m) { return m; }
template <class T> auto C<T>::j(T *) -> T { return T(); }
template <class T> auto C<T>::j(int) -> decltype(m) { return m; }
template <class T> auto C<T>::k(T) -> decltype(m) { return T(); }
template <class T> auto C<T>::k(T, int) -> decltype(m) { return m; }
static_assert(Same<decltype(C<char>::i('a')), char>::value, "");
static_assert(Same<decltype(C<char>{}.i(1L)), char>::value, "");
static_assert(Same<decltype(C<char>::k(1)), char>::value, "");
static_assert(Same<decltype(C<char>{}.k(1, 2)), char>::value, "");

#if __cplusplus >= 202002L
struct A {
  int m;
  static auto f(auto) -> decltype(m);
  auto f(long) -> decltype(m);
  static auto g(auto *) -> decltype(m);
  auto g(long) -> decltype(m);
  static auto h(const auto &) -> decltype(m);
  auto h(long) -> decltype(m);
  static auto i(auto &&) -> decltype(m);
  auto i(long) -> decltype(m);
  static auto j(auto (*)(int)) -> decltype(m);
  auto j(long) -> decltype(m);
  static auto k(auto[3]) -> decltype(m);
  auto k(long) -> decltype(m);
  static auto l(auto *) -> decltype(m);
  auto l(long) -> decltype(m);
};
template <class T> concept Pointer = __is_pointer(T);
struct B {
  int m;
  static auto f(Pointer auto) -> decltype(m);
  auto f(long) -> decltype(m);
  static auto g(Pointer auto *) -> decltype(m);
  auto g(long) -> decltype(m);
};
auto A::f(auto) -> decltype(m) { return 1; }
auto A::f(long) -> decltype(this->m) { return m; }
auto A::g(auto *) -> decltype(m) { return 1; }
auto A::g(long) -> decltype(this->m) { return m; }
auto A::h(const auto &) -> decltype(m) { return 1; }
auto A::h(long) -> decltype(this->m) { return m; }
auto A::i(auto &&) -> decltype(m) { return 1; }
auto A::i(long) -> decltype(this->m) { return m; }
auto A::j(auto (*)(int)) -> decltype(m) { return 1; }
auto A::j(long) -> decltype(this->m) { return m; }
auto A::k(auto[3]) -> decltype(m) { return 1; }
auto A::k(long) -> decltype(this->m) { return m; }
auto A::l(auto *) -> decltype(this->m) { return 1; } // expected-error {{'this' cannot be used in a static member function declaration}}
auto A::l(long) -> decltype(this->m) { return m; }
auto B::f(Pointer auto) -> decltype(m) { return 1; }
auto B::f(long) -> decltype(this->m) { return m; }
auto B::g(Pointer auto *) -> decltype(m) { return 1; }
auto B::g(long) -> decltype(this->m) { return m; }
static_assert(Same<decltype(A::f(1)), int>::value, "");
static_assert(Same<decltype(A{}.f(1L)), int>::value, "");
static_assert(Same<decltype(A::h(1)), int>::value, "");
static_assert(Same<decltype(B::f(static_cast<int *>(nullptr))), int>::value, "");
#endif
} // namespace TemplateOverloads
