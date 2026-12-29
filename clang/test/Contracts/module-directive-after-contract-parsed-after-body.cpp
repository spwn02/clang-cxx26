// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
//
// The contracts of a function whose return type is deduced are parsed after the
// body, when the token after it has been read already. If that token begins a
// module directive, it does so after the contracts too.
//
// RUN: %clang_cc1 -std=c++26 %t/G.cppm -emit-module-interface -o %t/G.pcm
// RUN: %clang_cc1 -std=c++26 -xc++-user-header -emit-header-unit -Wno-experimental-header-units %t/unit.h -o %t/unit.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=G=%t/G.pcm %t/import.cpp -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 -fcxx-exceptions -fexceptions %t/G.cppm -emit-module-interface -o %t/G-exceptions.pcm
// RUN: %clang_cc1 -std=c++26 -fcxx-exceptions -fexceptions -fmodule-file=G=%t/G-exceptions.pcm %t/try.cpp -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 -fmodule-file=G=%t/G.pcm %t/include.cpp -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 -fmodule-file=%t/unit.pcm %t/header-unit.cpp -I%t -Wno-experimental-header-units -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 -fmodule-file=G=%t/G.pcm %t/M.cppm -emit-module-interface -o %t/M.pcm -verify
// RUN: %clang_cc1 -std=c++26 -fmodule-file=G=%t/G.pcm -fmodule-file=M=%t/M.pcm %t/use.cpp -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 %t/P-part.cppm -emit-module-interface -o %t/P-part.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=P:part=%t/P-part.pcm %t/P.cppm -fsyntax-only -verify
// RUN: %clang_cc1 -std=c++26 %t/identifiers.cpp -fsyntax-only -verify

//--- G.cppm
export module G;
export constexpr int g() { return 4; }

//--- unit.h
constexpr int unit() { return 5; }

//--- import.cpp
// expected-no-diagnostics
constexpr auto f(int x) post(r : r > 0) { return x; }
import G;
static_assert(f(1) + g() == 5);

//--- try.cpp
// expected-no-diagnostics
auto f(int x) try { return x; } catch (...) { return 1; }
auto h(int x) post(r : r > 0) try { return x; } catch (...) { return 1; }
import G;
static_assert(g() == 4);

//--- k.h
constexpr auto f(int x) pre(x > 0) post(r : r > 0) { return x; }
//--- include.cpp
// expected-no-diagnostics
#include "k.h"
import G;
static_assert(f(1) + g() == 5);

//--- header-unit.cpp
// expected-no-diagnostics
constexpr auto f(int x) post(r : r > 0) { return x; }
import "unit.h";
static_assert(f(1) + unit() == 6);

//--- M.cppm
// expected-no-diagnostics
module;
constexpr auto global(int x) post(r : r > 0) { return x; }
export module M;
export import G;
static_assert(global(1) + g() == 5);
export constexpr auto f(int x) post(r : r > 0) { return x; }
module :private;
int hidden = f(1);

//--- use.cpp
import M;
static_assert(f(1) + g() == 5);
constexpr int e = f(0); // expected-error {{constexpr variable 'e' must be initialized by a constant expression}}
// expected-note@-1 {{in call to 'f(0)'}}
// expected-error@M.cppm:7 {{contract failed during execution of constexpr function}}

//--- P-part.cppm
export module P:part;
export constexpr int part() { return 6; }

//--- P.cppm
// An import after another declaration of the module is told, and is one.
export module P;
constexpr auto f(int x) post(r : r > 0) { return x; }
import :part; // expected-error {{imports must immediately follow the module declaration}}

//--- identifiers.cpp
// expected-no-diagnostics
// Neither is a directive: what follows does not make it one.
using import = int;
using module = int;
auto f(int x) post(r : r > 0) { return x; }
import * p = nullptr;
auto h(int x) post(r : r > 0) { return x; }
module * q = p;
