// The lambda in the function-contract-specifier-seq of a function that is
// declared in one precompiled header, and defined (redeclared, without the
// specifier) in the next one of a chain: the definition has the specifier of
// the first declaration made again, with a closure type of its own, numbered
// 0 as the closure type of the first declaration is, in its declaration. The
// reader took them for one entity, which the function that is read first
// declares, and found the other with a call operator it did not have in
// common with it ("'S::m(int)::(lambda)::operator()' from module '' is not
// present in definition of '(lambda ...)' provided earlier"). Two files of
// which one is built on the other do not share a closure type; two that are
// not (Modules/contract-lambda-redeclaration-in-importing-module.cpp, and the
// two translation units of one program) have one entity each declares.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++26 -x c++-header -emit-pch -o %t/h1.pch %t/h1.h
// RUN: %clang_cc1 -std=c++26 -x c++-header -include-pch %t/h1.pch -emit-pch -o %t/h2.pch %t/h2.h
// RUN: %clang_cc1 -std=c++26 -include-pch %t/h2.pch -fsyntax-only -verify %t/u.cpp
// RUN: %clang_cc1 -std=c++29 -x c++-header -emit-pch -o %t/h1-29.pch %t/h1.h
// RUN: %clang_cc1 -std=c++29 -x c++-header -include-pch %t/h1-29.pch -emit-pch -o %t/h2-29.pch %t/h2.h
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h2-29.pch -fsyntax-only -verify %t/u.cpp
// The same with the second header read lazily, and with templates instantiated
// while the headers are built.
// RUN: %clang_cc1 -std=c++29 -fpch-instantiate-templates -x c++-header -emit-pch -o %t/h1-i.pch %t/h1.h
// RUN: %clang_cc1 -std=c++29 -fpch-instantiate-templates -x c++-header -include-pch %t/h1-i.pch -emit-pch -o %t/h2-i.pch %t/h2.h
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h2-i.pch -fsyntax-only -verify %t/u.cpp
// A third header in the chain, and a use in the second.
// RUN: %clang_cc1 -std=c++29 -x c++-header -include-pch %t/h2-29.pch -emit-pch -o %t/h3.pch %t/h3.h
// RUN: %clang_cc1 -std=c++29 -include-pch %t/h3.pch -fsyntax-only -verify %t/u3.cpp

//--- h1.h
struct S {
  int m(int x) pre([](int a) { return a > 0; }(x));
#if __cplusplus >= 202900L
  int n(int x) pre(do { int k = x; do_return k > 0; });
#endif
};
template <class T> struct TS {
  int m(T x) pre([](int a) { return a > 0; }(x));
};
int f(int x) pre([](int a) { return a > 0; }(x));

//--- h2.h
inline int S::m(int x) { return x; }
#if __cplusplus >= 202900L
inline int S::n(int x) { return x; }
#endif
template <class T> inline int TS<T>::m(T x) { return x; }
inline int f(int x) { return x; }

//--- h3.h
inline int g(int x) pre([](int a) { return a < 5; }(x)) { return x; }
inline int use_in_h3(S &s) { return s.m(1) + f(1); }

//--- u.cpp
// expected-no-diagnostics
int use(S &s, TS<int> &t) { return s.m(1) + t.m(1) + f(1); }
#if __cplusplus >= 202900L
int use_n(S &s) { return s.n(1); }
#endif

//--- u3.cpp
// expected-no-diagnostics
int use3(S &s, TS<int> &t) { return s.m(1) + t.m(1) + f(1) + g(1) + use_in_h3(s); }
#if __cplusplus >= 202900L
int use3_n(S &s) { return s.n(1); }
#endif
