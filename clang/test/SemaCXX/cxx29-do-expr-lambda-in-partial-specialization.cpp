// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A lambda in a do-expression in an argument of a partial specialization was
// taken for a dependent one when the argument is substituted: the partial
// specialization never matched, or an assertion failed.
namespace n0 {
template <class T, int N> struct Z { static constexpr int m = 0; }; template <class T> struct Z<T, [](auto x) { return x + (int)sizeof(T); }(3)> { static constexpr int m = 1; };
static_assert(Z<char, 4>::m == 1);
}
namespace n1 {
template <class T, int N> struct Z { static constexpr int m = 0; }; template <class T> struct Z<T, do { int s = 0; for (int i = 0; i < 2; ++i) { s += (int)sizeof(T); } do_return s; }> { static constexpr int m = 1; };
static_assert(Z<char, 2>::m == 1);
}
namespace n2 {
template <class T, int N> struct Z { static constexpr int m = 0; }; template <class T> struct Z<T, do { int s = 0; s += (int)sizeof(T); do_return s; }> { static constexpr int m = 1; };
static_assert(Z<char, 1>::m == 1);
}
namespace n3 {
template <class T, int N> struct Z { static constexpr int m = 0; }; template <class T> struct Z<T, do { const int s = (int)sizeof(T); do_return [s] { return s; }(); }> { static constexpr int m = 1; };
static_assert(Z<char, 1>::m == 1);
}
namespace n4 {
template <class T, int N> struct X { static constexpr int v = 0; }; template <class T> struct X<T, do { int s = 0; for (int i = 0; i < 3; ++i) { s += [&] { return s + i + (int)sizeof(T); }(); } do_return s; }> { static constexpr int v = 1; };
static_assert(X<char, 11>::v == 1);
}
