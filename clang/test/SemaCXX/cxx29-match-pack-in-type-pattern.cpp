// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A pack that is named only in the type of `{T: P}`, or in a type pattern
// without a name, is expanded by the expansion that holds the match.

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;
  consteval alternative_info(decltype(^^int) info = {}, bool empty = false) : info(info), empty(empty) {}
};
}
template <class... T> struct Var { int which; long value; };
template <class T> struct Box { T v; };
template <class... T> struct std::alternative_traits<Var<T...>> {
  static constexpr alternative_info alternatives[] = {^^T...};
  static constexpr bool has_residual_states = false;
  static constexpr decltype(sizeof(0)) index(const Var<T...> &v) noexcept { return v.which; }
  template <decltype(sizeof(0)) I> static constexpr auto get(const Var<T...> &v) { return static_cast<T...[I]>(v.value); }
};
using V = Var<int, char, long>;
constexpr int sum(auto... a) { return (0 + ... + a); }
template <class T> struct Base { int n; };
template <class... T> struct Bases : Base<T>... {
  constexpr Bases(const Var<T...> &v) : Base<T>{match (v) -> int { case {T: _} => 1; case _ => 0; }}... {}
};

template <class... T> constexpr int a(const Var<T...> &v) { return (0 + ... + match (v) -> int { case {T: auto x} => int(x); case _ => 100; }); }
template <class... T> constexpr int b(const Var<T...> &v) { return sum(match (v) -> int { case {T: 7} => 1; case _ => 0; }...); }
template <class... T> constexpr int c(const Var<T...> &v) { return (0 + ... + match (v) -> int { case {T} => 1; case _ => 10; }); }
template <class... T> constexpr int d(const Var<T...> &v) { return (0 + ... + int(match (v, case {T: _}))); }
template <class... T> constexpr int e(const Var<T...> &v) { return (0 + ... + match (v) -> int { case ({T: 5} or {T: 7}) => 1; case _ => 10; }); }
template <class... T> constexpr int f(const Var<T...> &v) { int r = 0; ([&] { if (case {T: auto x} = v) r += int(x); else r += 100; }(), ...); return r; }
template <class... T> constexpr int g(const Var<T...> &v) { return (0 + ... + do { do_return match (v) -> int { case {T: auto x} => int(x); case _ => 100; }; }); }
template <class... T> constexpr int h(const Var<T...> &v) { return [&](auto z) { return (z + ... + match (v) -> int { case {T: auto x} => int(x); case _ => 100; }); }(0); }
template <class... T> constexpr int i(auto x, T...) { return (0 + ... + match (x) -> int { case T => 1; case _ => 10; }); }
template <class... T> constexpr int k(const Var<Box<T>...> &v) { return (0 + ... + match (v) -> int { case {Box<T>: _} => 1; case _ => 10; }); }
template <class> struct Outer;
template <class... T> struct Outer<Var<T...>> {
  template <class... U> static constexpr int l(const Var<T...> &v, const Var<U...> &w) {
    return (0 + ... + match (v, w) -> int { case [{T: _}, {U: _}] => 1; case _ => 10; });
  }
};

constexpr V i5{0, 5}, c7{1, 7}, l7{2, 7};
static_assert(a(i5) == 205 && a(c7) == 207 && a(l7) == 207);
static_assert(b(i5) == 0 && b(c7) == 1 && b(l7) == 1);
static_assert(c(i5) == 21 && d(i5) == 1 && d(l7) == 1 && e(i5) == 21 && e(V{0, 6}) == 30);
static_assert(f(i5) == 205 && g(c7) == 207 && h(l7) == 207);
static_assert(i(1, 1, 'a', 2L) == 21 && i(1.0, 1, 'a') == 20 && i(1) == 0);
static_assert(Outer<V>::l(i5, i5) == 21 && Outer<V>::l(i5, c7) == 30);
static_assert(Bases(c7).Base<char>::n == 1 && Bases(c7).Base<int>::n == 0);
// A type that is an alternative twice, and no alternative at all.
static_assert(d(Var<int, int>{1, 5}) == 2);

// Nothing expands these.
template <class... T> int bad1(const Var<T...> &v) { return match (v) -> int { case {T: auto x} => 1; case _ => 0; }; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> void bad2(const Var<T...> &v) { match (v) { case {T: auto x} => void(); case _ => void(); } } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> int bad3(int v, T...) { return match (v) -> int { case T => 1; case _ => 0; }; } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> bool bad4(const Var<T...> &v) { return match (v, case {T: _}); } // expected-error {{unexpanded parameter pack 'T'}}
template <class... T> void bad5(const Var<T...> &v) { if (case {T: _} = v) {} } // expected-error {{unexpanded parameter pack 'T'}}
