// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match with an or-pattern that declares a variable, when nothing in it
// depends on a template parameter, in the argument of an alias template and in
// the noexcept-specifier of a function template: the expression is evaluated
// where the template is declared (it is not value-dependent), so it is selected
// there. A match that is left to the instantiation is not (it has no case that
// can be evaluated), and the alias and the specifier were not constant
// expressions then.

struct P { int a, b; };
struct NM { static constexpr int k = 3; };
template <int N> struct I { static constexpr int v = N; };

template <class T>
using A = I<(match (P{0, 1}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; })>;
static_assert(A<NM>::v == 1);

template <class T>
using B = I<(match constexpr (P{2, 1}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; })>;
static_assert(B<NM>::v == 4);

template <class T> constexpr int g() noexcept((match constexpr (P{2, 1}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; }) == 4) { return 0; }
static_assert(noexcept(g<NM>()));

// What does depend on the parameter is selected by the instantiation.
template <class T>
using C = I<(match (P{0, T::k}) -> int { case [0, int a] or [int a, 0] => a; case _ => 4; })>;
static_assert(C<NM>::v == 3);
