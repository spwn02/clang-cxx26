// The contract specifier of a function that is made again for its definition
// holds lambdas with result names of their own (PCH/contract-lambda-rebuilt-
// contracts.cpp): they are written to a module interface and read back, the
// reference to the call operator of a lambda written with the kind of its name
// (an operator), also when the call operator is named in the contract
// (".operator()") and when the function is a template.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++26 -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=m=%t/m.pcm -fsyntax-only -verify %t/u.cpp
// RUN: %clang_cc1 -std=c++29 -emit-module-interface %t/m.cppm -o %t/m29.pcm
// RUN: %clang_cc1 -std=c++29 -fmodule-file=m=%t/m29.pcm -fsyntax-only -verify %t/u.cpp
// RUN: %clang_cc1 -std=c++26 -emit-reduced-module-interface %t/m.cppm -o %t/mr.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=m=%t/mr.pcm -fsyntax-only -verify %t/u.cpp

//--- m.cppm
export module m;
export constexpr int f(int x) pre([](const int a) post(r: r > 10) { return a; }(x) > 0);
constexpr int f(int x) { return x; }
export constexpr int gen(int v) { return [](int a) post(r: r > 0) { return a; }(v); }
export constexpr int explicit_call(int x) pre([](int a) post(r: r > 5) { return a; }.operator()(x) > 0);
constexpr int explicit_call(int x) { return x; }
export template <class T> constexpr T tf(T x) pre([](T a) post(r: r > 3) { return a; }(x) > 0) { return x; }

//--- u.cpp
import m;
// expected-error@* 4 {{contract failed during execution of constexpr function}}
// expected-note@* 8 {{in call to}}
static_assert(f(11) == 11);
static_assert(gen(1) == 1);
static_assert(explicit_call(6) == 6);
static_assert(tf(4) == 4);
constexpr int b1 = f(5); // expected-error {{must be initialized by a constant expression}}
constexpr int b2 = gen(-1); // expected-error {{must be initialized by a constant expression}}
constexpr int b3 = explicit_call(2); // expected-error {{must be initialized by a constant expression}}
constexpr int b4 = tf(1); // expected-error {{must be initialized by a constant expression}}
