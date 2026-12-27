// RUN: %clangxx -std=c++23 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++23 -O2 %s -o %t
// RUN: %t

// The scope of 'this' of the declaration of a static member function (see
// SemaCXX/static-member-declaration-data-member.cpp): the members of a local
// class that the declaration holds are not in it, the declaration of an
// instantiation is the one of the template, and the definition outside of the
// class does not repeat 'static'. Code was generated for a static member of a
// local class that had the 'this' of the class around it, and asserted.

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

//===----------------------------------------------------------------------===//
// The members of a local class of a lambda in a default member initializer:
// static ones have no 'this', the others have their own.
//===----------------------------------------------------------------------===//
struct Init {
  int x = 3;
  int d = [] {
    struct L {
      int y;
      int b() { return y; }
      static int c(int a) { return a * 2; }
      static auto s() -> decltype(y) { return 7; }
      static int z() noexcept(noexcept(y)) { return int(sizeof(y)); }
      int t(int a = sizeof(y)) { return a; }
    };
    // 5 + 8 + 7 + sizeof(int) + sizeof(int)
    return L{5}.b() + L::c(4) + L::s() + L::z() + L{0}.t();
  }();
  int e = [this] { return x; }();
};

//===----------------------------------------------------------------------===//
// The same in the declaration of a static member function: the lambda is in a
// declaration with no 'this', and its local class has members of its own.
//===----------------------------------------------------------------------===//
struct Decl {
  int v = 1;
  static auto a() -> decltype([] {
    struct L {
      int y = 9;
      auto g() -> decltype(y) { return y; }
      int h(int z = sizeof(y)) noexcept(noexcept(y)) { return z + y; }
      static int k() { return 3; }
    };
    return L{}.g() + L::k();
  }()) {
    return 5;
  }
  static int b() noexcept(noexcept([] {
    struct L {
      int y = 9;
      auto g() -> decltype(y) { return y; }
    };
    return L{}.g();
  }())) {
    return 6;
  }
};
static_assert(Same<decltype(Decl::a()), int>::value);
// The call of a lambda is not noexcept.
static_assert(!noexcept(Decl::b()));

//===----------------------------------------------------------------------===//
// A data member of a base class that is a template parameter, in the
// declaration of a static member function of the template.
//===----------------------------------------------------------------------===//
struct B {
  int v;
  char c[2];
};

template <class T> struct Derived : T {
  static auto a() -> decltype(T::v) { return 1; }
  static auto sz() -> decltype(sizeof(T::c)) { return sizeof(T::c); }
  static int n() noexcept(noexcept(T::v)) { return 3; }
  template <class U> static auto e(U u) -> decltype(T::v + u) { return 4 + u; }
};
static_assert(Same<decltype(Derived<B>::a()), int>::value);
static_assert(Same<decltype(Derived<B>::sz()), decltype(sizeof(0))>::value);
static_assert(Same<decltype(Derived<B>::e(1L)), long>::value);
static_assert(noexcept(Derived<B>::n()));

template <class T> struct UsingBase : T {
  using T::v;
  static auto a() -> decltype(v) { return 6; }
  static auto b() -> decltype(v + 1L) { return 7; }
};
static_assert(Same<decltype(UsingBase<B>::a()), int>::value);
static_assert(Same<decltype(UsingBase<B>::b()), long>::value);

//===----------------------------------------------------------------------===//
// The definition of a static member function outside of its class.
//===----------------------------------------------------------------------===//
struct X {
  int m;
  char c[3];

  static auto s() -> decltype(m);
  static auto q() -> decltype(X::m);
  static auto o(int) -> decltype(m);
  static auto o(long) -> decltype(m + 1L);
  auto u() -> decltype(m);
  template <class U> static auto w(U) -> decltype(m + U());
};
auto X::s() -> decltype(m) { return 1; }
auto X::q() -> decltype(X::m) { return 2; }
auto X::o(int) -> decltype(m) { return 3; }
auto X::o(long) -> decltype(m + 1L) { return 4; }
auto X::u() -> decltype(m) { return m; }
template <class U> auto X::w(U) -> decltype(m + U()) { return 5; }
static_assert(Same<decltype(X::s()), int>::value);
static_assert(Same<decltype(X::o(1L)), long>::value);
static_assert(Same<decltype(X::w(1L)), long>::value);

template <class T> struct A {
  T m;
  static auto q() -> decltype(m);
  auto n() -> decltype(m);
};
template <class T> auto A<T>::q() -> decltype(m) { return T(6); }
template <class T> auto A<T>::n() -> decltype(m) { return m; }
static_assert(Same<decltype(A<char>::q()), char>::value);

//===----------------------------------------------------------------------===//
// The definition outside of the class of a member function whose name is an
// overload set of static and non-static member functions: it is told by its
// parameters (and by the template-head) which of them it defines, and a name
// of a data member in its declaration has the 'this' of that one: a static
// member function has none, the others have it, and '(m)' is a member of the
// object ('const' in a member function that is).
//===----------------------------------------------------------------------===//
struct Ov {
  int m;
  static auto j(int) -> decltype(m);
  auto j(long) -> decltype((m));
  auto c(char) const -> decltype((m));
  static auto k(int) -> decltype((m));
  template <class U> auto k(U) -> decltype((m));
  template <class U> static auto l(U) -> decltype((m));
  auto l(int) -> decltype(m);
};
auto Ov::j(int) -> decltype(m) { return 1; }
auto Ov::j(long) -> decltype((m)) { return m; }
auto Ov::c(char) const -> decltype((m)) { return m; }
auto Ov::k(int) -> decltype((m)) { static int s = 3; return s; }
template <class U> auto Ov::k(U) -> decltype((m)) { return m; }
template <class U> auto Ov::l(U) -> decltype((m)) { static int s = 5; return s; }
auto Ov::l(int) -> decltype(m) { return m; }
static_assert(Same<decltype(Ov::j(1)), int>::value);
static_assert(Same<decltype(Ov{}.j(1L)), int &>::value);
static_assert(Same<decltype(Ov{}.c('c')), const int &>::value);
static_assert(Same<decltype(Ov::k(1)), int &>::value);
static_assert(Same<decltype(Ov{}.k(1L)), int &>::value);
static_assert(Same<decltype(Ov::l(1L)), int &>::value);

template <class T> struct OvT {
  T m;
  static auto j(int) -> decltype(m);
  auto j(long) -> decltype((m));
};
template <class T> auto OvT<T>::j(int) -> decltype(m) { return T(7); }
template <class T> auto OvT<T>::j(long) -> decltype((m)) { return m; }
static_assert(Same<decltype(OvT<char>::j(1)), char>::value);
static_assert(Same<decltype(OvT<char>{}.j(1L)), char &>::value);

// The overloads are templates (written, deduced from 'auto'), the definition is
// the specialization that a template-id names, or the parameter types of the
// class are dependent.
struct Tpl {
  int m;
  template <class U> static auto h(U) -> decltype((m));
  template <class U> static auto i(U) -> decltype((m));
  auto i(long) -> decltype((m));
  static auto f(auto) -> decltype((m));
  auto f(long) -> decltype((m));
  static auto g(auto *) -> decltype((m));
  auto g(long) -> decltype((m));
  static auto r(auto &&) -> decltype((m));
  auto r(long) -> decltype((m));
};
template <> auto Tpl::h<char>(char) -> decltype((m)) { static int s = 21; return s; }
template <> auto Tpl::i<char>(char) -> decltype((m)) { static int s = 22; return s; }
template <class U> auto Tpl::i(U) -> decltype((m)) { static int s = 23; return s; }
auto Tpl::i(long) -> decltype((m)) { return m; }
auto Tpl::f(auto) -> decltype((m)) { static int s = 24; return s; }
auto Tpl::f(long) -> decltype((m)) { return m; }
auto Tpl::g(auto *) -> decltype((m)) { static int s = 25; return s; }
auto Tpl::g(long) -> decltype((m)) { return m; }
auto Tpl::r(auto &&) -> decltype((m)) { static int s = 26; return s; }
auto Tpl::r(long) -> decltype((m)) { return m; }
static_assert(Same<decltype(Tpl::h<char>('a')), int &>::value);
static_assert(Same<decltype(Tpl::f(1)), int &>::value);
static_assert(Same<decltype(Tpl{}.f(1L)), int &>::value);

template <class T> struct Dep {
  T m;
  static auto i(T) -> decltype((m));
  auto i(long) -> decltype((m));
  static auto j(T *) -> T;
  auto j(int) -> decltype(m);
};
template <class T> auto Dep<T>::i(T) -> decltype((m)) { static T s = T(31); return s; }
template <class T> auto Dep<T>::i(long) -> decltype((m)) { return m; }
template <class T> auto Dep<T>::j(T *) -> T { return T(32); }
template <class T> auto Dep<T>::j(int) -> decltype(m) { return m; }
static_assert(Same<decltype(Dep<char>::i('a')), char &>::value);
static_assert(Same<decltype(Dep<char>{}.i(1L)), char &>::value);

int main() {
  Init i;
  if (i.d != 20 + 2 * int(sizeof(int)))
    return 1;
  if (i.e != 3)
    return 2;
  if (Decl::a() != 5 || Decl::b() != 6)
    return 3;
  if (Derived<B>::a() != 1 || Derived<B>::sz() != 2 || Derived<B>::n() != 3 ||
      Derived<B>::e(10L) != 14)
    return 4;
  if (UsingBase<B>::a() != 6 || UsingBase<B>::b() != 7)
    return 5;
  if (X::s() != 1 || X::q() != 2 || X::o(1) != 3 || X::o(1L) != 4 ||
      X{8, {}}.u() != 8 || X::w(1L) != 5)
    return 6;
  if (A<char>::q() != 6 || A<short>{9}.n() != 9)
    return 7;
  Ov o{4};
  if (Ov::j(1) != 1 || o.j(1L) != 4 || o.c('c') != 4 || Ov::k(1) != 3 ||
      o.k(1L) != 4 || Ov::l(1L) != 5 || o.l(1) != 4)
    return 8;
  OvT<char> ot{9};
  if (OvT<char>::j(1) != 7 || ot.j(1L) != 9)
    return 9;
  Tpl t{4};
  int *ip = nullptr;
  if (Tpl::h<char>('a') != 21 || Tpl::i<char>('a') != 22 || Tpl::i<int>(1) != 23 ||
      t.i(1L) != 4)
    return 10;
  if (Tpl::f(1) != 24 || t.f(1L) != 4 || Tpl::g(ip) != 25 || t.g(1L) != 4 ||
      Tpl::r(1) != 26 || t.r(1L) != 4)
    return 11;
  Dep<int> d{6};
  if (Dep<int>::i(1) != 31 || d.i(1L) != 6 || Dep<int>::j(ip) != 32 || d.j(1) != 6)
    return 12;
  return 0;
}
