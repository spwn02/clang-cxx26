// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [expr.prim.this]: 'this' shall not appear within the declaration of a static
// member function, and the name of a data member in an unevaluated operand is
// not an implicit use of it (SemaCXX/static-member-declaration-data-member.cpp).
// The definition of a member function outside of its class does not repeat
// 'static': what the declarator is a declaration of is told by its name, its
// parameters and its template-head, and that decides whether the names of data
// members in it are uses of 'this'.

template <class T, class U> struct Same { static constexpr bool value = false; };
template <class T> struct Same<T, T> { static constexpr bool value = true; };

//===----------------------------------------------------------------------===//
// A member function template that the parameters 'auto' make (abbreviated): its
// template parameters are known when the requires-clause that follows the
// declarator is parsed, not before it (they are invented from the parameters).
//===----------------------------------------------------------------------===//
struct M {
  int m;
  bool ok();

  static int f(auto) requires (sizeof(m) > 0);
  static int g(auto, auto) requires (sizeof(m) > 0);
  static int h(auto *) requires (sizeof(m) > 0);
  static int i(auto &&) requires (m == 0 || true);
  // Another member function of the name, not a template or not static.
  static int j(auto) requires (sizeof(m) > 0);
  int j(long);
  static int k(auto) requires (sizeof(m) > 0);
  int k(auto, int);
  // A member function that is not static has 'this' in its requires-clause.
  int n(auto) requires (ok());
  int o(auto) requires (this->m == 0 || true);
  // And a static one has not.
  static int p(auto) requires (ok()); // expected-error {{'this' cannot be implicitly used in a static member function declaration}}
};
int M::f(auto) requires (sizeof(m) > 0) { return 1; }
int M::g(auto, auto) requires (sizeof(m) > 0) { return 2; }
int M::h(auto *) requires (sizeof(m) > 0) { return 3; }
int M::i(auto &&) requires (m == 0 || true) { return 4; }
int M::j(auto) requires (sizeof(m) > 0) { return 5; }
int M::j(long) { return m; }
int M::k(auto) requires (sizeof(m) > 0) { return 7; }
int M::k(auto, int) { return m; }
int M::n(auto) requires (ok()) { return m; }
int M::o(auto) requires (this->m == 0 || true) { return m; }

static_assert(Same<decltype(M::f(1)), int>::value);
static_assert(Same<decltype(M::j(1)), int>::value);
static_assert(Same<decltype(M{}.j(1L)), int>::value);

//===----------------------------------------------------------------------===//
// The same in a class template, where the template-head of the declarator is
// that of the class template and the parameter that is 'auto' makes one of its
// own.
//===----------------------------------------------------------------------===//
template <class T> struct C {
  T m;
  static int f(auto) requires (sizeof(m) > 0);
  static int g(auto) requires (sizeof(m) > 0);
  int g(auto, T);
  template <class U> static int h(U, auto) requires (sizeof(m) > 0);
};
template <class T> int C<T>::f(auto) requires (sizeof(m) > 0) { return 1; }
template <class T> int C<T>::g(auto) requires (sizeof(m) > 0) { return 2; }
template <class T> int C<T>::g(auto, T) { return m; }
template <class T> template <class U> int C<T>::h(U, auto) requires (sizeof(m) > 0) { return 3; }
static_assert(Same<decltype(C<char>::f(1)), int>::value);
static_assert(Same<decltype(C<char>::h(1, 2)), int>::value);

//===----------------------------------------------------------------------===//
// Parameter types that depend on a template parameter: a static member function
// and a non-static one of the name that have such types are not the same
// function ('T *' is not 'const T &'), and neither is one that has a type that
// does not depend on one.
//===----------------------------------------------------------------------===//
template <class T> struct D {
  int m;
  static auto j(T *) -> decltype(m);
  auto j(const T &) -> decltype(this->m);
  static auto k(T) -> decltype(m);
  auto k(long) -> decltype(this->m);
  static auto l(T &&) -> decltype(m);
  auto l(T &) -> decltype(this->m);
  static auto n(T[3]) -> decltype(m);               // 'T *'
  auto n(T (*)[3]) -> decltype(this->m);
  static auto o(const T) -> decltype(m);            // 'T'
  auto o(T *) -> decltype(this->m);
  static auto p(void (*)(T)) -> decltype(m);
  auto p(void (*)(T *)) -> decltype(this->m);
};
template <class T> auto D<T>::j(T *) -> decltype(m) { return 1; }
template <class T> auto D<T>::j(const T &) -> decltype(this->m) { return m; }
template <class T> auto D<T>::k(T) -> decltype(m) { return 2; }
template <class T> auto D<T>::k(long) -> decltype(this->m) { return m; }
template <class T> auto D<T>::l(T &&) -> decltype(m) { return 3; }
template <class T> auto D<T>::l(T &) -> decltype(this->m) { return m; }
template <class T> auto D<T>::n(T *) -> decltype(m) { return 4; }
template <class T> auto D<T>::n(T (*)[3]) -> decltype(this->m) { return m; }
template <class T> auto D<T>::o(T) -> decltype(m) { return 5; }
template <class T> auto D<T>::o(T *) -> decltype(this->m) { return m; }
template <class T> auto D<T>::p(void (*)(T)) -> decltype(m) { return 6; }
template <class T> auto D<T>::p(void (*)(T *)) -> decltype(this->m) { return m; }
static_assert(Same<decltype(D<char>::j((char *)0)), int>::value);
static_assert(Same<decltype(D<char>{}.j('a')), int>::value);

// The spellings of a type that is the same one: a member type, a member class,
// the class itself, and a decltype.
template <class T> struct E {
  using X = T *;
  struct N {};
  int m;
  static auto a(X) -> decltype(sizeof(m));
  auto a(const T &) -> decltype(this->m);
  static auto b(N) -> decltype(sizeof(m));
  auto b(const T &) -> decltype(this->m);
  static auto c(E) -> decltype(sizeof(m));
  auto c(const T &) -> decltype(this->m);
  static auto d(decltype(T())) -> decltype(sizeof(m));
  auto d(const T &) -> decltype(this->m);
};
template <class T> auto E<T>::a(typename E<T>::X) -> decltype(sizeof(m)) { return 1; }
template <class T> auto E<T>::a(const T &) -> decltype(this->m) { return m; }
template <class T> auto E<T>::b(typename E<T>::N) -> decltype(sizeof(m)) { return 1; }
template <class T> auto E<T>::b(const T &) -> decltype(this->m) { return m; }
template <class T> auto E<T>::c(E<T>) -> decltype(sizeof(m)) { return 1; }
template <class T> auto E<T>::c(const T &) -> decltype(this->m) { return m; }
template <class T> auto E<T>::d(decltype(T())) -> decltype(sizeof(m)) { return 1; }
template <class T> auto E<T>::d(const T &) -> decltype(this->m) { return m; }

// A partial specialization, and a member template of a class template.
template <class T> struct F { static auto f(T) -> int; };
template <class T> struct F<T *> {
  int m;
  static auto f(T *) -> decltype(m);
  auto f(const T &) -> decltype(this->m);
  template <class U> static auto g(U, T *) -> decltype(m);
  template <class U> auto g(U, const T &) -> decltype(this->m);
};
template <class T> auto F<T *>::f(T *) -> decltype(m) { return 1; }
template <class T> auto F<T *>::f(const T &) -> decltype(this->m) { return m; }
template <class T> template <class U> auto F<T *>::g(U, T *) -> decltype(m) { return 1; }
template <class T> template <class U> auto F<T *>::g(U, const T &) -> decltype(this->m) { return m; }

// A pack is any number of parameters, and what follows it is no exception.
template <class T> struct G {
  int m;
  template <class... U> static auto f(U..., int) -> decltype(m);
  template <class... U> auto g(U..., T *) -> decltype(this->m);
};
template <class T> template <class... U> auto G<T>::f(U..., int) -> decltype(m) { return 1; }
template <class T> template <class... U> auto G<T>::g(U..., T *) -> decltype(this->m) { return m; }

//===----------------------------------------------------------------------===//
// The types that are the same ones are spelled in other ways out of the class:
// a member type of a base, a template-id of the class, a member class, a pointer
// to member, a member of a class template of a class template, and a member of a
// partial specialization that has template parameters of its own.
//===----------------------------------------------------------------------===//
template <class T> struct Base { using Y = T *; };
template <class T, int N> struct Arr { T v[N]; };
template <class T, class U = T> struct S1 {
  using X = typename Base<T>::Y;
  int m;
  static auto a(X) -> decltype(sizeof(m));
  auto a(const T &) -> decltype(this->m);
  static auto b(typename T::type) -> decltype(sizeof(m));
  auto b(const T &) -> decltype(this->m);
  static auto c(Arr<T, 3>) -> decltype(sizeof(m));
  auto c(const T &) -> decltype(this->m);
  static auto d(U) -> decltype(sizeof(m));
  auto d(const T &, int) -> decltype(this->m);
  static auto e(void (T::*)(int)) -> decltype(sizeof(m));
  auto e(const T &) -> decltype(this->m);
  static auto f(S1 *) -> decltype(sizeof(m));
  auto f(const T &) -> decltype(this->m);
  static auto g(typename S1<T, U>::X) -> decltype(sizeof(m));
  auto g(const T &) -> decltype(this->m);
  static auto h(decltype(m)) -> decltype(sizeof(m));
  auto h(const T &) -> decltype(this->m);
  static auto i(const T *const) -> decltype(sizeof(m));
  auto i(const T &) -> decltype(this->m);
  static auto j(T (&)[3]) -> decltype(sizeof(m));
  auto j(const T &) -> decltype(this->m);
  static auto k(T &&, U &&) -> decltype(sizeof(m));
  auto k(const T &, int) -> decltype(this->m);
};
template <class T, class U> auto S1<T, U>::a(typename Base<T>::Y) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::a(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::b(typename T::type) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::b(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::c(Arr<T, 3>) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::c(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::d(U) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::d(const T &, int) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::e(void (T::*)(int)) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::e(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::f(S1<T, U> *) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::f(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::g(X) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::g(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::h(decltype(m)) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::h(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::i(const T *) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::i(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::j(T (&)[3]) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::j(const T &) -> decltype(this->m) { return m; }
template <class T, class U> auto S1<T, U>::k(T &&, U &&) -> decltype(sizeof(m)) { return 1; }
template <class T, class U> auto S1<T, U>::k(const T &, int) -> decltype(this->m) { return m; }

// A member of a class template of a class template, and of a partial
// specialization with other template parameters.
template <class T> struct O {
  template <class U> struct I {
    int m;
    static auto f(U, T) -> decltype(sizeof(m));
    auto f(const U &, T) -> decltype(this->m);
  };
};
template <class T> template <class U> auto O<T>::I<U>::f(U, T) -> decltype(sizeof(m)) { return 1; }
template <class T> template <class U> auto O<T>::I<U>::f(const U &, T) -> decltype(this->m) { return m; }
template <class T, class U> struct P {};
template <class V> struct P<V, V *> {
  int m;
  static auto f(V *) -> decltype(sizeof(m));
  auto f(const V &) -> decltype(this->m);
};
template <class W> auto P<W, W *>::f(W *) -> decltype(sizeof(m)) { return 1; }
template <class W> auto P<W, W *>::f(const W &) -> decltype(this->m) { return m; }

// What an out-of-line declaration spells differently from the declaration in
// the class does not change which declaration it is the definition of: a
// parameter of a type that is cv-qualified (by value), an array or a function
// (adjusted to a pointer), a partial specialization, a pack that is not the
// last parameter.
template <class T> struct DecaySpellings {
  int m;
  static int a(const T) requires (sizeof(T) > 0);
  static int b(T *) requires (sizeof(T) > 0);
  static int c(T (*)(T)) requires (sizeof(T) > 0);
  static int d(const T *const) requires (sizeof(T) > 0);
  static int e(T (&)[2]) requires (sizeof(T) > 0);
  int f2(T *) requires (sizeof(m) > 0);   // non-static overload of the same name
  static int f2(const T) requires (sizeof(T) > 0);
};
template <class T> int DecaySpellings<T>::a(T) requires (sizeof(T) > 0) { return 1; }
template <class T> int DecaySpellings<T>::b(T a[3]) requires (sizeof(T) > 0) { return 2; }
template <class T> int DecaySpellings<T>::c(T f(T)) requires (sizeof(T) > 0) { return 3; }
template <class T> int DecaySpellings<T>::d(const T *p) requires (sizeof(T) > 0) { return 4; }
template <class T> int DecaySpellings<T>::e(T (&x)[2]) requires (sizeof(T) > 0) { return 5; }
template <class T> int DecaySpellings<T>::f2(const T) requires (sizeof(T) > 0) { return 6; }
template <class T> int DecaySpellings<T>::f2(T *) requires (sizeof(m) > 0) { return 7; }
template <class T, class U> struct PDecay { static int h(T, U *); };
template <class T> struct PDecay<T, int> { static int h(T, int *) requires (sizeof(T) > 0); };
template <class T> int PDecay<T, int>::h(T, int *) requires (sizeof(T) > 0) { return 8; }
template <class... Ts> struct QDecay { static int k(Ts..., int) requires (sizeof...(Ts) > 0); };
template <class... Ts> int QDecay<Ts...>::k(Ts..., int) requires (sizeof...(Ts) > 0) { return 9; }
