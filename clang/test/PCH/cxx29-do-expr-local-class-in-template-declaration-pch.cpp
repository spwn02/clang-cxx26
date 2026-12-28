// RUN: %clang_cc1 -std=c++29 -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++29 -include-pch %t -fsyntax-only -verify %s

// RUN: %clang_cc1 -std=c++29 -emit-pch -fpch-instantiate-templates -o %t %s
// RUN: %clang_cc1 -std=c++29 -include-pch %t -fsyntax-only -verify %s

// The local class of a do-expression in the declaration of a template, from a
// precompiled header: instantiated in the header, and in the file that includes
// it.

#ifndef HEADER
#define HEADER

template <int I> struct Sz { char c[I]; };

template <class T> using Alias = Sz<(do {
  struct M { T t; constexpr int g() const { return sizeof(T) * 10 + 1; } };
  do_return M{}.g();
})>;
template <class T> concept Three = (do { enum { v = sizeof(T) }; do_return v; }) == 3;
template <class T> struct X {
  template <class U> int f() noexcept((do {
    struct M { constexpr int g() const requires(sizeof(U) == 3) { return sizeof(T); } constexpr int g() const { return 0; } };
    do_return M{}.g();
  }) == 2);
};

Alias<Sz<5>> in_header;
static_assert(!Three<Sz<5>>);
static_assert(noexcept(((X<Sz<2>> *)nullptr)->f<Sz<3>>()));

#else
// expected-no-diagnostics

static_assert(sizeof(in_header) == 51);
static_assert(sizeof(Alias<Sz<5>>) == 51 && sizeof(Alias<Sz<6>>) == 61);
static_assert(Three<Sz<3>> && !Three<Sz<5>>);
static_assert(noexcept(((X<Sz<2>> *)nullptr)->f<Sz<3>>()));
static_assert(!noexcept(((X<Sz<2>> *)nullptr)->f<Sz<4>>()));

#endif
