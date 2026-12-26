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
