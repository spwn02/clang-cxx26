// A module that imports another and defines (redeclares, without the
// function-contract-specifier-seq) a function that the other declares with
// lambdas in its specifier: the definition has the specifier made again with a
// closure type of its own, numbered 0 as the one of the first declaration is. A
// module that is built on the other does not share a closure type with it
// (PCH/contract-lambda-redeclaration-in-chained-pch.cpp); two modules that are
// not, and both declare the function, do ('common.h' below, included by both).

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++26 -fmodules -fimplicit-module-maps -fmodules-cache-path=%t/cache -I %t -fsyntax-only -verify %t/use.cpp
// RUN: %clang_cc1 -std=c++29 -fmodules -fimplicit-module-maps -fmodules-cache-path=%t/cache29 -I %t -fsyntax-only -verify %t/use.cpp
// RUN: %clang_cc1 -std=c++29 -fmodules -fimplicit-module-maps -fmodules-cache-path=%t/cache29 -I %t -fsyntax-only -verify %t/use_siblings.cpp

//--- module.modulemap
module a { header "a.h" export * }
module b { header "b.h" export * }
module common { header "common.h" export * }
module sa { header "sa.h" export * }
module sb { header "sb.h" export * }

//--- a.h
#pragma once
struct S {
  int m(int x) pre([](int a) { return a > 0; }(x));
};
template <class T> struct TS {
  int m(T x) pre([](int a) { return a > 0; }(x));
};
int f(int x) pre([](int a) { return a > 0; }(x));

//--- b.h
#pragma once
#include "a.h"
inline int S::m(int x) { return x; }
template <class T> inline int TS<T>::m(T x) { return x; }
inline int f(int x) { return x; }

//--- use.cpp
// expected-no-diagnostics
#include "b.h"
int use(S &s, TS<int> &t) { return s.m(1) + t.m(1) + f(1); }

//--- common.h
#pragma once
struct C {
  int m(int x) pre([](int a) { return a > 0; }(x));
};

//--- sa.h
#pragma once
#include "common.h"
inline int sa(C &c) { return c.m(1); }

//--- sb.h
#pragma once
#include "common.h"
inline int sb(C &c) { return c.m(2); }

//--- use_siblings.cpp
// expected-no-diagnostics
#include "sa.h"
#include "sb.h"
int use(C &c) { return sa(c) + sb(c); }
