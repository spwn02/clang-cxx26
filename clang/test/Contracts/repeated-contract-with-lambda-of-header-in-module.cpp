// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++26 %t/A.cppm -emit-module-interface -o %t/A.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=A=%t/A.pcm -fsyntax-only -verify %t/before.cpp
// RUN: %clang_cc1 -std=c++26 -fmodule-file=A=%t/A.pcm -fsyntax-only -verify %t/after.cpp

// A header is part of the global module fragment of a module and is included
// too: the closure type of a lambda outside of the contract that the contract
// names is told by where the lambda is in the text.

//--- h.h
#pragma once
inline auto pred = [](int x) { return x > 0; };
inline auto other = [](int x) { return x > 1; };
template <class F> bool call(F f, int x) { return f(x); }
template <class F = decltype([](int x) { return x > 0; })>
bool byDefault(int x, F f = {}) {
  return f(x);
}
template <class F> constexpr bool Empty = sizeof(F) == 1;
int f(const int q) pre(call(pred, q));
int g(const int q) pre(byDefault(q));
int h(const int q) pre(Empty<decltype(pred)>);
int k(const int q) pre(call([](int x) { return x > 0; }, q));

//--- A.cppm
module;
#include "h.h"
export module A;
export using ::f;
export using ::g;
export using ::h;
export using ::k;

//--- before.cpp
// expected-no-diagnostics
import A;
#include "h.h"
int use() { return f(1) + g(1) + h(1) + k(1); }

//--- after.cpp
#include "h.h"
import A;
int use() { return f(1) + g(1) + h(1) + k(1); }
int h(const int q) pre(Empty<decltype(other)>); // expected-error {{function redeclaration differs in contract specifier sequence}} expected-note {{in contract specified here}}
// expected-note@h.h:* {{contract previously specified with a non-equivalent condition}}
