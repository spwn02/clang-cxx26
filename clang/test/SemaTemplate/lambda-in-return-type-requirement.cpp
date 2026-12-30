// RUN: %clang_cc1 -std=c++20 -emit-llvm-only -verify %s
// RUN: %clang_cc1 -std=c++26 -emit-llvm-only -verify %s
// expected-no-diagnostics

// A generic lambda in the return-type-requirement of a compound requirement does
// not depend on the type of the expression: the requirement is checked when the
// template is instantiated.

template <class T, class U> concept Same = __is_same(T, U);
template <class T, int N> concept Size = sizeof(T) == N;
template <class T> constexpr bool a = requires(T t) { { t } -> Same<decltype([](auto x) -> T & { static T r; return r; }(T{}))>; };
template <class T> constexpr bool b = requires(T t) { { t } -> Same<decltype([](auto x) { return x; }(T{}))>; };
template <class T> constexpr bool c = requires(T t) { { t + 1 } -> Same<decltype([](auto x) { return x; }(1))>; };
template <class T> constexpr bool d = requires(T t) { { t } -> Size<[](auto x) { return sizeof(x); }(T{})>; };
template <class T> constexpr bool e = requires(T t) { { t + 1 } -> Size<[](auto x) { return sizeof(x); }(T{})>; };
template <class T> constexpr bool f() { return [](auto y) { return requires { { y + 0 } -> Same<decltype([](auto x) { return x; }(T{}))>; }; }(1); }

static_assert(!b<int> && c<int> && d<char> && d<int> && e<int> && !e<char>);
static_assert(f<int>() && !f<char>());
int main() { return !(a<int> && c<char> && !c<double>); }
