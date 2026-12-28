// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++20 %t/M.cppm -emit-module-interface -o %t/M.pcm
// RUN: %clang_cc1 -std=c++20 %t/include-first.cpp -fprebuilt-module-path=%t -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++20 %t/import-only.cpp -fprebuilt-module-path=%t -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++20 %t/M.cppm -emit-reduced-module-interface -o %t/M.pcm
// RUN: %clang_cc1 -std=c++20 %t/include-first.cpp -fprebuilt-module-path=%t -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++20 %t/import-only.cpp -fprebuilt-module-path=%t -fsyntax-only -verify

// A linkage-specification attaches what it declares to the global module, and
// it did not attach the closure type of a lambda-expression in the initializer
// of a variable, only its call operator: "Couldn't find our call operator!".

//--- header.h
#ifndef HEADER_H
#define HEADER_H
inline auto plain = [](int x) { return x; };
inline constexpr auto generic = [](auto x) { return x; };
inline auto outer = [](auto x) { return [](auto y) { return y; }(x); };
template <class T> inline auto ofType = [](T x) { return x; };
template <class F> struct Wrap {
  F f;
};
inline auto wrapped = Wrap{[](auto x) { return x; }};
struct Member {
  static inline auto l = [](int x) { return x; };
  int m = [] { return 1; }();
};
inline int use() {
  return plain(1) + generic(1) + outer(1) + ofType<int>(1) + wrapped.f(1) +
         Member::l(1) + Member{}.m;
}
#endif

//--- M.cppm
export module M;
export extern "C++" {
#include "header.h"
}
extern "C++" inline auto one = [](int x) { return x; };
extern "C" {
inline auto inC = [](int x) { return x; };
}
export int all() { return use() + one(1) + inC(1); }

//--- include-first.cpp
// expected-no-diagnostics
#include "header.h"
import M;
static_assert(generic(2) == 2);
int f() { return use() + all() + plain(1) + ofType<int>(1) + ofType<long>(1); }

//--- import-only.cpp
// expected-no-diagnostics
import M;
static_assert(generic(2) == 2);
int f() { return use() + all() + outer(1) + ofType<long>(1) + Member{}.m; }
