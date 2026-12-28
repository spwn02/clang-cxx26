// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// expected-no-diagnostics

// A using-declaration that names what another one in the scope names: the
// target was looked at as a function, and a concept is a template that has no
// declaration (a null pointer).

namespace a {
template <class T> concept C = sizeof(T) == 4;
template <class T> struct Class {};
template <class T> using Alias = T;
template <class T> inline constexpr T variable = 1;
template <class T> T function(T t) { return t; }
} // namespace a
namespace b {
using a::C;
}

using a::C;
using a::C;
using b::C;
using a::Class;
using a::Class;
using a::Alias;
using a::Alias;
using a::variable;
using a::variable;
using a::function;
using a::function;

template <C T> T f(T t) { return function(t); }

int g() {
  using a::C;
  using b::C;
  static_assert(C<int> && !C<char>);
  return f(Alias<int>(variable<int>));
}
