// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// A generic lambda in the declaration of a parameter of a generic lambda (its
// type, or its default argument): the template parameters of the inner one are
// of the depth after those of the outer one, also when only a later parameter
// of the outer one is declared with 'auto'.

int f0() { return [](auto k, decltype([](auto k) { return k; }(1)) z) { return k; }(1, 1); }

constexpr auto a = [](auto k, decltype([](auto j) { return j; }(1)) z) { return k + z; };
static_assert(a(1, 2) == 3);
constexpr auto b = [](auto k, decltype([](auto j) { return j; }(k)) z) { return k + z; };
static_assert(b(1, 2) == 3 && sizeof(b(1, 2LL)) == 4);
constexpr auto c = [](auto k, int z = [](auto j) { return j * 2; }(4)) { return k + z; };
static_assert(c(1) == 9);
constexpr auto d = [](auto k, auto l, decltype([](auto j, auto i) { return j + i; }(k, l)) z) { return k + l + z; };
static_assert(d(1, 2, 3) == 6);
constexpr auto e = []<class K>(K k, auto l, decltype([](auto j, auto i) { return j + i; }(k, l)) z) { return k + l + z; };
static_assert(e(1, 2, 3) == 6);
constexpr auto g = [](auto k, decltype([](auto j) { return [](auto i, decltype([](auto h) { return h; }(i)) q) { return i + q; }(j, 1); }(1)) z) { return k + z; };
static_assert(g(1, 2) == 3);
template <class T> constexpr int h(T t) {
  auto l = [](auto k, decltype([](auto j) { return j; }(T{})) z) { return k + z; };
  return l(t, 2);
}
static_assert(h(1) == 3 && h(1L) == 3);
template <class T> struct X { template <class U> static constexpr int m(U u) { return [](auto k, decltype([](auto j, T t) { return j + t; }(U{}, T{})) z) { return k + z; }(u, 2); } };
static_assert(X<int>::m(3L) == 5);
constexpr int q(auto x, decltype([](auto k, decltype([](auto j) { return j; }(k)) z) { return z; }(x, 1)) y) { return x + y; }
static_assert(q(1, 2) == 3);
constexpr auto cc = [](auto k, auto z) requires (sizeof([](auto j) { return j; }(k)) == 4) { return k + z; };
template <class T> concept CC = requires (T t) { cc(t, 2); };
static_assert(cc(1, 2) == 3 && CC<int> && !CC<long>);
