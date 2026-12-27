// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -std=c++2d -fexceptions -fcxx-exceptions -fmodule-file=m=%t/m.pcm -fsyntax-only -verify %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -x c++-header -emit-pch %t/h.h -o %t/h.pch
// RUN: %clang_cc1 -std=c++2d -include-pch %t/h.pch -fsyntax-only -verify %t/pch.cpp

// A do-expression in the trailing return type of a function template, with a
// variable that has a deduced type in its body: the type of the variable is
// read after the declaration that has it (it can refer back to the variable).
// The type of the function has the decltype of the do-expression, which is made
// when the expression is read, and has the type of each variable in its profile
// (two do-expressions are the same type when their code is). The type of the
// variable has to be there when the expression is read.

//--- m.cppm
module;
struct P { int a, b; };
export module m;

// A variable of a plain deduced type.
export template <class T>
auto f(T) -> decltype(do { auto x = 1; do_return x; }) { return 1; }

// A variable that has a lambda-expression, which captures another variable.
export template <class T>
auto g(T) -> decltype(do { P q{0, 1}; auto l = [q] { return q.a; }; do_return l(); }) { return 1; }

// A variable of a deduced type that depends on the parameter, and a variable of
// type decltype(auto).
export template <class T>
auto h(T) -> decltype(do { decltype(auto) y = 1; auto z = T{}; do_return z; }) { return T{}; }

export int one() { return f(1) + g(1) + h(1); }

//--- use.cpp
// expected-no-diagnostics
import m;

static_assert(__is_same(decltype(f(2)), int));
static_assert(__is_same(decltype(g(2)), int));
static_assert(__is_same(decltype(h(2)), int));
static_assert(__is_same(decltype(h(2.0)), double));

int main() { return one() - 3 + f('a') - 1 + g(2u) - 1 + h(3) - 3; }

//--- h.h
template <class T>
auto f(T) -> decltype(do { auto x = 1; do_return x; }) { return 1; }
template <class T>
auto g(T) -> decltype(do { auto l = [] { return 1; }; do_return l(); }) { return 1; }
inline int one() { return f(1) + g(1); }

//--- pch.cpp
// expected-no-diagnostics
static_assert(__is_same(decltype(f(2)), int));
static_assert(__is_same(decltype(g(2)), int));

int main() { return one() - 2 + f('a') - 1 + g(2u) - 1; }
