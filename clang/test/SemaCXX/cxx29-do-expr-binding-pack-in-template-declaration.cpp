// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A structured binding pack in a do-expression is in a template wherever the
// do-expression is a part of the declaration of one.

struct P { int a, b; };
struct Q { int a, b, c; };
template <class T> auto ret(T t) -> decltype(do { auto [...x] = t; do_return (x + ...); }) { return t.a + t.b; }
template <class T> requires (do { auto [...x] = T{1, 2}; do_return sizeof...(x) == 2; }) constexpr int req(T) { return 1; }
template <class T> requires (do { auto [...x] = T{1, 2}; do_return sizeof...(x) == 3; }) constexpr int req(T) { return 2; }
template <class T, int N = do { auto [...x] = T{1, 2}; do_return (x + ...); }> constexpr int arg = N;
template <class T> void noexc(T) noexcept(do { auto [...x] = T{1, 2}; do_return (x + ...) == 3; });
template <class T> using Array = int[do { auto [...x] = T{1, 2}; do_return (x + ...); }];
template <class T> concept Two = do { auto [...x] = T{}; do_return sizeof...(x) == 2; };
constexpr bool abbreviated(auto t) requires (do { auto [...x] = t; do_return sizeof...(x) > 0; }) { return true; }
constexpr auto lambda = [](auto t) -> decltype(do { auto [...x] = t; do_return (x + ...); }) { return 5; };

static_assert(__is_same(decltype(ret(P{1, 2})), int) && req(P{}) == 1 && req(Q{}) == 2);
static_assert(arg<P> == 3 && arg<Q> == 3 && noexcept(noexc(P{})) && noexcept(noexc(Q{})) && sizeof(Array<P>) == 3 * sizeof(int));
static_assert(Two<P> && !Two<Q> && lambda(P{1, 2}) == 5);

constexpr int bad = do { auto [...x] = P{1, 2}; do_return 1; }; // expected-error {{pack declaration outside of template}}
int f() { return do { auto [...x] = P{1, 2}; do_return 1; }; } // expected-error {{pack declaration outside of template}}
