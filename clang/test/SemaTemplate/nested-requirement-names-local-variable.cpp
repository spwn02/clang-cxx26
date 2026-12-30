// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// A nested requirement that does not depend on a template parameter is checked
// where it is parsed, also if it names a variable of the template.

template <class T, int N> concept Size = sizeof(T) == N;
template <int N> constexpr bool a() { int m = N; return requires { requires sizeof(m) == sizeof(int); }; }
template <int N> constexpr bool b() { char m = 0; return requires { requires sizeof(m) != 1; }; }
template <int N> constexpr bool c() { int m = N; return requires { requires Size<decltype(m), sizeof(int)>; }; }
template <int N> constexpr bool d() { constexpr int m = 3; return requires { requires m == 3; }; }
template <class T> constexpr bool f() { return [](auto x) { int m = 0; return requires { requires sizeof(m) == sizeof(int); requires sizeof(x) == 1; }; }(T()); }
static_assert(a<3>() && !b<1>() && c<1>() && d<1>() && f<char>() && !f<int>());
