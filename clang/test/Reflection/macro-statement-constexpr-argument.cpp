// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// expected-no-diagnostics

// A statement macro whose expansion is a declaration, invoked with a constexpr
// variable as an argument, left the argument's pending odr-use decision
// behind: the declaration's initializer is parsed in nested evaluation
// contexts that hide it, and nothing at statement level completed it, so
// clang asserted at the end of the function body
// (MaybeODRUseExprs.empty()). The decision is now made when the statement
// macro invocation is complete.

#include <meta>

struct S { int x; };

template <class T> macro sdecl(T &&v) {
  return ^^{ \(std::meta::type_of(v)) copy = \(v); };
}
template <class T> macro sdecl_unused(T &&) {
  return ^^{ int copy = 0; };
}
template <class T> macro sdecl_bound(T &&v) {
  return ^^{ int copy[\(v)]{}; };
}

constexpr int global_k = 3;

void class_type() { constexpr S p{}; sdecl!(p); }
void integer() { constexpr int p = 1; sdecl!(p); }
void const_integer() { const int p = 1; sdecl!(p); }
void static_local() { static constexpr int p = 1; sdecl!(p); }
void global() { sdecl!(global_k); }
void unused_argument() { constexpr int p = 1; sdecl_unused!(p); }
void array_bound() { constexpr int p = 2; sdecl_bound!(p); }
void in_lambda() { constexpr int p = 1; [] { constexpr int q = 2; sdecl!(q); }(); }

// Control: a statement macro that expands to an expression statement.
template <class T> macro sexpr(T &&v) { return ^^{ (void)\(v); }; }
void expression_statement() { constexpr int p = 1; sexpr!(p); }
