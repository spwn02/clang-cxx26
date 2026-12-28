// RUN: rm -rf %t
// RUN: mkdir -p %t
// RUN: split-file %s %t
//
// RUN: %clang_cc1 -std=c++26 %t/m.cppm -emit-reduced-module-interface -o %t/m.pcm
// RUN: %clang_cc1 -std=c++26 %t/use.cpp -fmodule-file=m=%t/m.pcm -fsyntax-only -verify
//
// RUN: %clang_cc1 -std=c++26 %t/m.cppm -emit-module-interface -o %t/m.pcm
// RUN: %clang_cc1 -std=c++26 %t/use.cpp -fmodule-file=m=%t/m.pcm -fsyntax-only -verify

// The constraints of a lambda are checked where the lambda is called, and what
// they name of the enclosing function is looked for among the declarations of
// that function. A reduced module interface did not have them (an assertion
// failed in the importing file).

//--- m.cppm
export module m;

export template <class T> concept Int = sizeof(T) == 4;

export template <int J> constexpr auto variable() {
  constexpr int u = J;
  return [](auto z) requires (u == 2) { return u; };
}
export inline auto variable1 = variable<1>();
export inline auto variable2 = variable<2>();

export template <class T> constexpr auto nested(T t) {
  constexpr int u = sizeof(T);
  return [](auto y) {
    constexpr int w = sizeof(y);
    return [](auto z) requires (u == 1 && w == 4 && Int<decltype(z)>) {
      return u + w;
    };
  };
}
export inline auto nested1 = nested('c');
export inline auto nested1_1 = nested('c')(1);
export inline auto nested1_2 = nested('c')('c');

export template <int J> constexpr auto expansion() {
  template for (constexpr int u : {1, 2}) {
    if constexpr (u == J)
      return [](auto z) requires (u == 2 && Int<decltype(z)>) { return u; };
  }
}
export inline auto expansion1 = expansion<1>();
export inline auto expansion2 = expansion<2>();

//--- use.cpp
// expected-no-diagnostics
import m;

template <class L, class A> concept Callable = requires (L l, A a) { l(a); };

static_assert(!Callable<decltype(variable1), int>);
static_assert(Callable<decltype(variable2), int>);
static_assert(!Callable<decltype(variable<1>()), int>);
static_assert(!Callable<decltype(variable<3>()), int>);
static_assert(variable<2>()(1) == 2);

static_assert(nested('c')(1)(1) == 5);
static_assert(Callable<decltype(nested1_1), int>);
static_assert(!Callable<decltype(nested1_1), char>);
static_assert(!Callable<decltype(nested1_2), int>);
static_assert(Callable<decltype(nested1(1)), int>);
static_assert(!Callable<decltype(nested1('c')), int>);
static_assert(!Callable<decltype(nested(1)(1)), int>);

static_assert(!Callable<decltype(expansion1), int>);
static_assert(Callable<decltype(expansion2), int>);
static_assert(!Callable<decltype(expansion2), char>);
static_assert(expansion<2>()(1) == 2);
