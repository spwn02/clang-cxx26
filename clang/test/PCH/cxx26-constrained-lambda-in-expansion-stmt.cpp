// RUN: %clang_cc1 -std=c++26 -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++26 -include-pch %t -fsyntax-only -verify %s

// RUN: %clang_cc1 -std=c++26 -emit-pch -fpch-instantiate-templates -o %t %s
// RUN: %clang_cc1 -std=c++26 -include-pch %t -fsyntax-only -verify %s

// The constraint of a lambda in an expansion statement names what the body
// declares for the element that the lambda was made for, also where the
// statement was expanded in a precompiled header.

#ifndef HEADER
#define HEADER

template <class T> concept Int = sizeof(T) == 4;

template <int J> constexpr auto returned() {
  template for (constexpr int u : {1, 2}) {
    if constexpr (u == J)
      return [](auto z) requires (u == 2 && Int<decltype(z)>) { return u; };
  }
}
inline auto first = returned<1>();
inline auto second = returned<2>();

constexpr auto not_a_template() {
  template for (constexpr int u : {2}) {
    return [](auto z) requires (u == 2 && Int<decltype(z)>) { return u; };
  }
}

#else
// expected-no-diagnostics

template <class L, class A> concept Callable = requires (L l, A a) { l(a); };

static_assert(!Callable<decltype(first), int>);
static_assert(Callable<decltype(second), int>);
static_assert(!Callable<decltype(second), char>);
static_assert(!Callable<decltype(returned<1>()), int>);
static_assert(returned<2>()(0) == 2);
static_assert(!Callable<decltype(returned<2>()), char>);
static_assert(not_a_template()(0) == 2);
static_assert(!Callable<decltype(not_a_template()), char>);

#endif
