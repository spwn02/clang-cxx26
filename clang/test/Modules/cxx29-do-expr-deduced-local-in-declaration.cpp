// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -fmodule-file=m=%t/m.pcm -fsyntax-only -verify %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -x c++-header -emit-pch %t/h.h -o %t/h.pch
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -include-pch %t/h.pch -fsyntax-only -verify %t/pch.cpp
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -x c++-header -emit-pch %t/h2.h -o %t/h2.pch
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -include-pch %t/h2.pch -I %t -fsyntax-only -verify %t/pch2.cpp
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -emit-module-interface %t/a.cppm -I %t -o %t/a.pcm
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -emit-module-interface %t/b.cppm -I %t -o %t/b.pcm
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -fmodule-file=a=%t/a.pcm -fmodule-file=b=%t/b.pcm -fsyntax-only -verify %t/ab.cpp
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -x c++-header -emit-pch %t/c1.h -o %t/c1.pch
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -x c++-header -include-pch %t/c1.pch -emit-pch %t/c2.h -o %t/c2.pch
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -include-pch %t/c2.pch -fsyntax-only -verify %t/chain.cpp

// A do-expression in a declaration that is read from a module or from a
// precompiled header: in the default argument, the requires-clause, the
// contract assertion, the attribute and the template argument of a function,
// and in the type of one (cxx29-do-expr-deduced-local-in-signature.cpp has
// the simple cases of the last). A variable with a deduced type in the body
// has its type read after the declaration that has it, and the types that have
// the expression need it before: the variable can be a closure, the address of
// another function (that names the first one in its own signature), a
// reference to the object of a member function, and a do-expression has
// another one in its body. The functions are one function in every file that
// declares them: the header of two modules, the declaration of a file that
// includes a precompiled header, a chain of precompiled headers.

//--- decls.inc
template <int N> struct A { static constexpr int v = N; };

template <class T> int d(T, int a = do { auto x = 1; do_return x; }) { return a; }

template <class T>
  requires (do { auto x = 1; do_return x == 1; })
int r(T) { return 1; }

template <class T> int c(T) pre(do { auto x = 1; do_return x == 1; }) { return 1; }

template <class T>
int e(T) __attribute__((diagnose_if(do { auto x = 1; do_return x == 2; }, "never", "warning"))) { return 1; }

template <class T> auto t(T) -> A<do { auto x = 1; do_return x; }> { return {}; }

// The same with a variable that is a closure.
template <class T> int dl(T, int a = do { auto l = [] { return 1; }; do_return l(); }) { return a; }

template <class T>
  requires (do { auto l = [] { return 1; }; do_return l() == 1; })
int rl(T) { return 1; }

template <class T> int cl(T) pre(do { auto l = [] { return 1; }; do_return l() == 1; }) { return 1; }

template <class T>
int el(T) __attribute__((diagnose_if(do { auto l = [] { return 1; }; do_return l() == 2; }, "never", "warning"))) { return 1; }

template <class T> auto tl(T) -> A<do { auto l = [] { return 1; }; do_return l(); }> { return {}; }

// Variables whose types name other functions, and the do-expression of a
// do-expression.
template <class T> T id(T x) { return x; }
template <class T> auto f1(T) -> decltype(do { auto x = 1; do_return x; }) { return 1; }
template <class T> auto f2(T) -> decltype(do { auto p = &f1<T>; do_return p(T{}); }) { return 1; }
template <class T> auto f3(T) -> decltype(do { auto q = &f2<T>; do_return q(T{}); }) { return 1; }
template <class T> auto f4(T) -> decltype(do { auto p = &id<T>; do_return p(T{}); }) { return 1; }
template <class T> auto f5(T) -> decltype(do { auto a = do { auto b = 1; do_return b; }; do_return a; }) { return 1; }
template <class T> auto f6(T) -> decltype(do { struct L { decltype(do { auto y = 1; do_return y; }) m; }; do_return 1; }) { return 1; }

// Two functions that name each other: the signature of the second names the
// first, and the body of the first calls the second.
template <class T> auto ma(T t) -> decltype(do { auto x = 1; do_return t; });
template <class T> auto mb(T t) -> decltype(do { auto p = &ma<T>; do_return t; }) { return t; }
template <class T> auto ma(T t) -> decltype(do { auto x = 1; do_return t; }) { return mb(t); }

struct S {
  template <class T> auto m(T) -> decltype(do { decltype(auto) r = (*this); do_return 1; }) { return 1; }
};

template <class T> auto g(T) -> decltype(do { T q{}; auto l = [q] { return q; }; do_return l(); }) { return 1; }

//--- m.cppm
module;
export module m;
#define EXPORT_BEGIN export {
#define EXPORT_END }
EXPORT_BEGIN
#include "decls.inc"
EXPORT_END

//--- use.cpp
// expected-no-diagnostics
import m;

static_assert(__is_same(decltype(f1(1)), int));
static_assert(__is_same(decltype(f2(1)), int));
static_assert(__is_same(decltype(f3(1)), int));
static_assert(__is_same(decltype(f4(1)), int));
static_assert(__is_same(decltype(f5(1)), int));
static_assert(__is_same(decltype(f6(1)), int));
static_assert(__is_same(decltype(g(1)), int));
static_assert(__is_same(decltype(ma(1)), int));
static_assert(__is_same(decltype(mb(1)), int));
static_assert(decltype(t(1))::v == 1);
static_assert(decltype(tl(1))::v == 1);

int main() {
  S s;
  return d(1) + r(1) + c(1) + e(1) + f1(1) + f2(1) + f3(1) + f4(1) + f5(1) + f6(1) +
         g(1) + t(1).v + s.m(1) + ma(1) + mb(1) + dl(1) + rl(1) + cl(1) + el(1) + tl(1).v - 20;
}

//--- h.h
#include "decls.inc"

//--- pch.cpp
// expected-no-diagnostics
static_assert(__is_same(decltype(f1(1)), int));
static_assert(__is_same(decltype(f2(1)), int));
static_assert(__is_same(decltype(f3(1)), int));
static_assert(__is_same(decltype(f4(1)), int));
static_assert(__is_same(decltype(f5(1)), int));
static_assert(__is_same(decltype(f6(1)), int));
static_assert(__is_same(decltype(g(1)), int));
static_assert(__is_same(decltype(ma(1)), int));
static_assert(__is_same(decltype(mb(1)), int));
static_assert(decltype(t(1))::v == 1);
static_assert(decltype(tl(1))::v == 1);

int main() {
  S s;
  return d(1) + r(1) + c(1) + e(1) + f1(1) + f2(1) + f3(1) + f4(1) + f5(1) + f6(1) +
         g(1) + t(1).v + s.m(1) + ma(1) + mb(1) + dl(1) + rl(1) + cl(1) + el(1) + tl(1).v - 20;
}

// The declaration of the importing file of a function that the header has: it
// is the function of the header (a redeclaration, one entity) when its
// do-expression declares the same variables, and another function when a
// variable has another type.
//--- h2.h
template <class T> auto same(T t) -> decltype(do { auto x = 1; do_return t; });
template <class T> auto other(T t) -> decltype(do { auto x = 1; do_return t; });

//--- pch2.cpp
template <class T> auto same(T t) -> decltype(do { auto x = 1; do_return t; }) { return t; }
template <class T> auto other(T t) -> decltype(do { auto x = 1.0; do_return t; }) { return t; } // expected-note {{candidate function [with T = int]}}

int main() {
  same(0);
  other(0); // expected-error {{call to 'other' is ambiguous}}
}
// expected-note@h2.h:2 {{candidate function [with T = int]}}

// The same header in two modules is one declaration in the file that imports
// both, and a chain of precompiled headers has the function of the first in
// the second.
//--- shared.h
template <class T> auto sh(T t) -> decltype(do { auto x = 1; do_return t; }) { return t; }

//--- a.cppm
module;
#include "shared.h"
export module a;
export using ::sh;
export int fa() { return sh(1); }

//--- b.cppm
module;
#include "shared.h"
export module b;
export using ::sh;
export int fb() { return sh(1); }

//--- ab.cpp
// expected-no-diagnostics
import a;
import b;
int main() { return sh(1) + fa() + fb() - 3; }

//--- c1.h
template <class T> auto c1(T t) -> decltype(do { auto x = 1; do_return t; }) { return t; }

//--- c2.h
template <class T> auto c2(T t) -> decltype(do { auto p = &c1<T>; do_return p(t); }) { return t; }

//--- chain.cpp
// expected-no-diagnostics
static_assert(__is_same(decltype(c1(1)), int));
static_assert(__is_same(decltype(c2(1)), int));
int main() { return c1(1) + c2(1) - 2; }
