// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A fold expression in a requires-clause is a constraint of its own kind since
// C++26 (a fold expanded constraint). The number of elements of a fold over a
// pack of function parameters was asked for before the parameters were
// instantiated, and no such constraint was satisfied.

template <class T, class U> inline constexpr bool same = false;
template <class T> inline constexpr bool same<T, T> = true;
template <class T> concept Int = same<T, int>;
template <class T, class U> concept Same = same<T, U>;
template <class T> concept Small = sizeof(T) <= 4;

template <class... T> constexpr int all(T... x) requires ((sizeof(x) == 4) && ...) { return 1; } // #all
template <class... T> constexpr int any(T... x) requires ((sizeof(x) == 4) || ...) { return 1; }
template <class... A> concept All = requires (A... a) { all(a...); };
template <class... A> concept Any = requires (A... a) { any(a...); };
static_assert(All<int, int> && All<int> && All<> && !All<int, long long> && !All<long long> && !All<char, int>);
static_assert(Any<int, long long> && Any<char, int> && Any<int> && !Any<> && !Any<char, long long>);

template <class... T> constexpr int decl(T... x) requires (Int<decltype(x)> && ...) { return 1; }
template <class... A> concept Decl = requires (A... a) { decl(a...); };
static_assert(Decl<int, int> && !Decl<int, long> && Decl<>);

template <class... T> constexpr int both(T... x) requires (Same<T, decltype(x)> && ...) { return 1; }
static_assert(both(1, 2L, 'c') == 1 && both() == 1);

template <class... T> constexpr int req(T... x) requires (requires { x.a; } && ...) { return 1; }
struct A { int a; }; struct B { int b; };
template <class... X> concept Req = requires (X... a) { req(a...); };
static_assert(Req<A, A> && !Req<A, B> && !Req<int> && Req<>);

// fixed parameters around the pack
template <class F, class... T> constexpr int fixed(F f, T... x) requires (Same<decltype(f), decltype(x)> && ...) { return 1; }
template <class... X> concept Fixed = requires (X... a) { fixed(a...); };
static_assert(Fixed<int, int, int> && !Fixed<int, int, long> && Fixed<long> && Fixed<long, long>);

// two packs of parameters of one template pack
template <class... T> struct Pack {};
template <class... T, class... U> constexpr int two(Pack<T...>, U... u) requires (Same<T, decltype(u)> && ...) { return 1; }
static_assert(two(Pack<int, long>{}, 1, 2L) == 1);
template <class P, class... X> concept Two = requires (P p, X... a) { two(p, a...); };
static_assert(!Two<Pack<int, long>, int, int> && Two<Pack<>>);

// references and cv
template <class... T> constexpr int fwd(T&&... x) requires (Same<decltype(x), T&&> && ...) { return 1; }
static_assert(fwd(1, 2) == 1);
template <class... T> constexpr int ptr(T*... x) requires ((sizeof(*x) == 4) && ...) { return 1; }
template <class... X> concept Ptr = requires (X... a) { ptr(&a...); };
static_assert(Ptr<int, float> && !Ptr<int, char>);

// abbreviated
constexpr int abbr(auto... x) requires (Int<decltype(x)> && ...) { return 1; }
template <class... X> concept Abbr = requires (X... a) { abbr(a...); };
static_assert(Abbr<int, int> && !Abbr<int, char>);

// a type of a parameter that names an earlier parameter
template <class... T> constexpr int dep(T... x, decltype(sizeof(0)) n = 0) requires ((sizeof(x) == 4) && ...) { return 1; }
static_assert(dep() == 1);
template <class... T> constexpr int dep2(Pack<T...>, T... x) requires ((sizeof(x) <= 4) && ...) { return 1; }
static_assert(dep2(Pack<int, char>{}, 1, 'c') == 1);

// subsumption and overloads
template <class... T> constexpr int ovl(T... x) { return 0; }
template <class... T> constexpr int ovl(T... x) requires (Small<decltype(x)> && ...) { return 1; }
static_assert(ovl(1, 'c') == 1 && ovl(1, 2LL) == 0);
template <class... T> constexpr int sz(T... x) requires ((sizeof(x) == 4) && ...) { return 4; }
template <class... T> constexpr int sz(T... x) requires ((sizeof(x) == 8) && ...) { return 8; }
static_assert(sz(1, 2) == 4 && sz(1LL, 2LL) == 8);

// members
template <class K> struct M {
  template <class... T> constexpr int m(T... x) requires ((sizeof(x) == sizeof(K)) && ...) { return 1; }
  template <class... T> constexpr M(T... x) requires ((sizeof(x) == sizeof(K)) && ...) {}
  constexpr int n(auto... x) requires (Same<decltype(x), K> && ...) { return 1; }
  template <class... T> friend constexpr int fr(M, T... x) requires (Same<decltype(x), K> && ...) { return 1; }
  template <class... T> static constexpr int s(T... x) requires (Same<decltype(x), K> && ...) { return 1; }
};
template <class K, class... X> concept Mm = requires (M<K> k, X... a) { k.m(a...); };
template <class K, class... X> concept Mn = requires (M<K> k, X... a) { k.n(a...); };
template <class K, class... X> concept Mf = requires (M<K> k, X... a) { fr(k, a...); };
template <class K, class... X> concept Ms = requires (M<K> k, X... a) { M<K>::s(a...); };
static_assert(Mm<int, int, float> && !Mm<int, char> && Mn<int, int> && !Mn<int, int, long> && Mf<int, int> && !Mf<int, char> && Ms<int> && !Ms<int, long>);
static_assert(__is_constructible(M<int>, int, float) && !__is_constructible(M<int>, int, char));

// nested folds and folds of two operands
template <class... T> constexpr int left(T... x) requires (... && (sizeof(x) == 4)) { return 1; }
template <class... T> constexpr int bin(T... x) requires (true && ... && (sizeof(x) == 4)) { return 1; }
template <class... X> concept Left = requires (X... a) { left(a...); };
template <class... X> concept Bin = requires (X... a) { bin(a...); };
static_assert(Left<int, int> && !Left<int, char> && Bin<int> && !Bin<char> && Bin<>);
template <class... T> constexpr int conj(T... x) requires (((sizeof(x) == 4) && ...) && (Int<T> || ...)) { return 1; }
template <class... X> concept Conj = requires (X... a) { conj(a...); };
static_assert(Conj<int, float> && !Conj<float> && !Conj<int, char>);
template <class... T> constexpr int inner(T... x) requires (((sizeof(x) == 4) && Int<T>) && ...) { return 1; }
template <class... X> concept Inner = requires (X... a) { inner(a...); };
static_assert(Inner<int, int> && !Inner<int, float>);

// lambdas
constexpr auto lam = [](auto... x) requires ((sizeof(x) == 4) && ...) { return 1; };
template <class... X> concept Lam = requires (X... a) { lam(a...); };
static_assert(Lam<int, int> && !Lam<int, char> && Lam<>);
template <class... T> constexpr int body(T... x) {
  auto l = [&](auto y) requires (Same<decltype(x), decltype(y)> && ...) { return 1; };
  return l(0);
}
static_assert(body(1, 2) == 1);

// explicit arguments
static_assert(all<int, int>(1, 2) == 1 && all<int>(1, 2) == 1);
template <class... T> constexpr int partial(T... x) requires (Same<T, decltype(x)> && ...) { return sizeof...(T); }
static_assert(partial<int>(1, 2L, 'c') == 3);
// the address and an explicit instantiation
constexpr int (*p)(int, int) = all;
static_assert(p(1, 2) == 1);
template int all(int, float);
template <> constexpr int all(int, int, int) { return 7; }
static_assert(all(1, 2, 3) == 7);

// a deduction guide
template <class... T> struct Tup { constexpr Tup(T... x) requires ((sizeof(x) == 4) && ...) {} };
Tup t(1, 2);
template <class... X> concept Ctad = requires (X... a) { Tup(a...); };
static_assert(Ctad<int, float> && !Ctad<int, char>);

// What is told of a call that does not satisfy one.
int not_satisfied = all(1, 'c'); // expected-error {{no matching function for call to 'all'}}
// expected-note@#all {{candidate template ignored: constraints not satisfied [with T = <int, char>]}}
// expected-note@#all {{(1 == 4) evaluated to false}}
