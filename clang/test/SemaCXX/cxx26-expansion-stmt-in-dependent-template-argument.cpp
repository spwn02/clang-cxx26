// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The arguments that are substituted into a default template argument, an alias
// template or, for the partial ordering, the arguments of a partial
// specialization can depend on the parameters of another template. The parameter
// of the expansion statement took the place of one of those, and a variable of
// the code was not found ("declaration not instantiated in this scope").
namespace default_argument {
template <class T, int N = [] { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } return s; }()> struct Z { static constexpr int m = N; }; template <class U> struct W { static constexpr int v = Z<U>::m; };
static_assert(W<char>::v == 5);
}
namespace alias {
template <int N> struct I { static constexpr int m = N; }; template <class T> using Z = I<[] { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } return s; }()>; template <class U> struct W { static constexpr int v = Z<U>::m; };
static_assert(W<char>::v == 5);
}
namespace class_partial_specialization {
template <class T, int N> struct Z { static constexpr int m = 0; }; template <class T> struct Z<T, [] { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } return s; }()> { static constexpr int m = 1; };
static_assert(Z<char, 5>::m == 1);
}
namespace not_dependent {
template <class T, int N> struct X { static constexpr int v = 0; }; template <class T> struct X<T, [] { int s = 0; template for (constexpr int i : {1, 2}) { s += i; } return s; }()> { static constexpr int v = 1; };
static_assert(X<char, 3>::v == 1);
}

#if __cplusplus > 202702L
namespace do_default_argument {
template <class T, int N = do { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } do_return s; }> struct Z { static constexpr int m = N; }; template <class U> struct W { static constexpr int v = Z<U>::m; };
static_assert(W<char>::v == 5);
}
namespace do_alias {
template <int N> struct I { static constexpr int m = N; }; template <class T> using Z = I<do { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } do_return s; }>; template <class U> struct W { static constexpr int v = Z<U>::m; };
static_assert(W<char>::v == 5);
}
namespace do_class_partial_specialization {
template <class T, int N> struct Z { static constexpr int m = 0; }; template <class T> struct Z<T, do { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } do_return s; }> { static constexpr int m = 1; };
static_assert(Z<char, 5>::m == 1);
}
namespace do_variable_partial_specialization {
template <class T, int N> constexpr int Z = 0; template <class T> constexpr int Z<T, do { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } do_return s; }> = 1;
static_assert(Z<char, 5> == 1);
}
namespace do_constraint {
template <class T> struct Z { static constexpr int m = 0; }; template <class T> requires (do { int s = 0; template for (constexpr int i : {1, 2}) { s += i + (int)sizeof(T); } do_return s; } == 5) struct Z<T *> { static constexpr int m = 1; }; template <class U> struct W { static constexpr int v = Z<U *>::m; };
static_assert(W<char>::v == 1);
}
namespace do_not_dependent {
template <class T, int N> struct X { static constexpr int v = 0; }; template <class T> struct X<T, do { int s = 0; template for (constexpr int i : {1, 2}) { s += i; } do_return s; }> { static constexpr int v = 1; };
static_assert(X<char, 3>::v == 1);
}
#endif
