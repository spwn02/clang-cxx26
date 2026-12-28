// RUN: %clang_cc1 -std=c++26 -fsyntax-only -Wno-unused-value -verify %s

// The pack and the index of a pack indexing expression were not a part of its
// profile: expressions that differ in them only were one expression, and
// overloads redefinitions.

template <int N> struct A {};

template <int I, int... V, class... T>
auto packs(T... t) -> decltype(V...[I]) { return 1; }
template <int I, int... V, class... T>
auto packs(T... t) -> decltype(t...[I]) { return 2; }

template <int... V> struct M {
  template <int I, int J>
  static constexpr int index(A<I>, A<J>, A<V...[I]>) { return 1; }
  template <int I, int J>
  static constexpr int index(A<I>, A<J>, A<V...[J]>) { return 2; }

  template <int I>
  static constexpr int sum(A<I>, A<V...[I]>) { return 1; }
  template <int I>
  static constexpr int sum(A<I>, A<V...[I + 1]>) { return 2; }

  template <int... W>
  static constexpr int pack(A<W>..., A<V...[0]>) { return 1; }
  template <int... W>
  static constexpr int pack(A<W>..., A<W...[0]>) { return 2; }

  template <int I>
  static constexpr int again(A<I>, A<V...[I]>); // expected-note {{previous declaration is here}}
  template <int I>
  static constexpr int again(A<I>, A<V...[I]>); // expected-error {{class member cannot be redeclared}}
};
static_assert(M<7, 8, 9>::index(A<0>{}, A<1>{}, A<7>{}) == 1);
static_assert(M<7, 8, 9>::index(A<0>{}, A<1>{}, A<8>{}) == 2);
static_assert(M<7, 8, 9>::sum(A<1>{}, A<8>{}) == 1);
static_assert(M<7, 8, 9>::sum(A<1>{}, A<9>{}) == 2);
static_assert(M<7>::pack<8>(A<8>{}, A<7>{}) == 1);
static_assert(M<7>::pack<8>(A<8>{}, A<8>{}) == 2);

// The names of the parameters do not matter.
template <int I, class... T> constexpr auto one(T... t) -> decltype(t...[I]);
template <int I, class... U> constexpr auto one(U... u) -> decltype(u...[I]) { return u...[I]; }
static_assert(one<1>(3, 4L) == 4L);

template <int I, int... V> requires (V...[I] == 1) constexpr int constrained() { return 1; }
template <int I, int... V> requires (V...[I] == 2) constexpr int constrained() { return 2; }
static_assert(constrained<0, 1>() == 1 && constrained<1, 1, 2>() == 2);
