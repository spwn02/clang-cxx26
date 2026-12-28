// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// Two declarations of a function template with the same do-expression in the
// signature declare one function template, whatever the body declares: a
// declaration that is not a variable was told by its address, and the call was
// ambiguous. The names of the template parameters and of the parameters of the
// function make no difference ([temp.over.link]).

namespace A { inline constexpr int v = 1; enum E { e }; }
struct Two { int a, b; };

#define DECLARE(T, t, ...)                                                     \
  template <class T> auto f(T t) -> decltype(do { __VA_ARGS__ })
#define REDECLARED(N, ...)                                                     \
  namespace same##N {                                                          \
  DECLARE(T, t, __VA_ARGS__);                                                  \
  DECLARE(T, t, __VA_ARGS__) { return 1; }                                     \
  int call = f(1);                                                             \
  }

REDECLARED(1, using Q = int; do_return Q(1) + t;)
REDECLARED(2, typedef T Q; do_return Q(1) + t;)
REDECLARED(3, using A::v; do_return v + t;)
REDECLARED(4, using namespace A; do_return v + t;)
REDECLARED(5, using enum A::E; do_return e + t;)
REDECLARED(6, namespace N = A; do_return N::v + t;)
REDECLARED(7, static_assert(sizeof(T) > 0, "size"); do_return t;)
REDECLARED(8, goto end; end: do_return t;)
REDECLARED(9, int s = 0; template for (auto x : {1, 2}) { s += x; } do_return s + t;)
REDECLARED(10, int s = 0; template for (auto x : Two{1, 2}) { s += x; } do_return s + t;)
REDECLARED(11, auto [a, b] = Two{1, 2}; do_return a + t;)
REDECLARED(12, alignas(sizeof(T)) static T a = 1; do_return a + t;)

// Other names of the parameters.
namespace renamed {
template <class T> auto f(T t) -> decltype(do { static_assert(sizeof(T) > 0); alignas(T) T a = t; do_return a; });
template <class U> auto f(U u) -> decltype(do { static_assert(sizeof(U) > 0); alignas(U) U a = u; do_return a; }) { return 1; }
int call = f(1);
}

// What is not the same: two function templates.
#define DIFFERENT(N, X, Y)                                                     \
  namespace different##N {                                                     \
  template <class T> auto f(T t) -> decltype(X);                               \
  template <class T> auto f(T t) -> decltype(Y);                               \
  int call = f(1);                                                             \
  }
// expected-error@+2 {{call to 'f' is ambiguous}}
// expected-note@+1 2 {{candidate function}}
DIFFERENT(1, (do { if constexpr (sizeof(T) > 1) do_return 1; else do_return 2; }), (do { if (sizeof(T) > 1) do_return 1; else do_return 2; }))
// expected-error@+2 {{call to 'f' is ambiguous}}
// expected-note@+1 2 {{candidate function}}
DIFFERENT(2, (do { static T a = 1; do_return a; }), (do { T a = 1; do_return a; }))
// expected-error@+2 {{call to 'f' is ambiguous}}
// expected-note@+1 2 {{candidate function}}
DIFFERENT(3, (do { using namespace A; do_return t; }), (do { do_return t; }))
// expected-error@+2 {{call to 'f' is ambiguous}}
// expected-note@+1 2 {{candidate function}}
DIFFERENT(4, (do { static_assert(sizeof(T) > 0); do_return t; }), (do { static_assert(sizeof(T) > 1); do_return t; }))

// Two lambda-expressions are never equivalent.
// expected-error@+2 {{call to 'f' is ambiguous}}
// expected-note@+1 2 {{candidate function}}
DIFFERENT(5, (do { do_return [] { return 1; }() + t; }), (do { do_return [] { return 1; }() + t; }))
