// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-module-interface %t/M.cppm -o %t/M.pcm
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-reduced-module-interface %t/M.cppm -o %t/M.reduced.pcm
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -x c++-header -emit-pch %t/header.h -o %t/header.pch
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm %t/M.cppm -o - | grep -o '_ZW1M1[a-f]I[A-Za-z0-9_]*' | sort -u > %t/M.names
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -fmodule-file=M=%t/M.pcm -emit-llvm %t/use.cpp -o - | grep -o '_ZW1M1[a-f]I[A-Za-z0-9_]*' | sort -u > %t/use.names
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -fmodule-file=M=%t/M.reduced.pcm -emit-llvm %t/use.cpp -o - | grep -o '_ZW1M1[a-f]I[A-Za-z0-9_]*' | sort -u > %t/reduced.names
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include %t/header.h -emit-llvm %t/text.cpp -o - | grep -o '_Z1[a-f]I[A-Za-z0-9_]*' | sort -u > %t/text.names
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t/header.pch -emit-llvm %t/text.cpp -o - | grep -o '_Z1[a-f]I[A-Za-z0-9_]*' | sort -u > %t/pch.names
// RUN: count 6 < %t/M.names
// RUN: diff %t/M.names %t/use.names
// RUN: diff %t/M.names %t/reduced.names
// RUN: count 6 < %t/text.names
// RUN: diff %t/text.names %t/pch.names

// The name of a function template whose signature holds a match or a
// do-expression is the same in the module (or the header) that it is declared
// in and where it is imported. The parameter of a requires-expression was
// hashed by its name or by its position, by what the declaration contexts of
// it are, which are not the same once the declaration is read from a file; and
// the variable of an expansion statement had no type yet when the type of the
// function was read (an assertion).

//--- header.h
#ifndef EXPORT
#define EXPORT
#endif
#include "outer.h"
struct Two { int a, b; };
EXPORT template <class T> int a(T t) requires (match (t) -> bool { case _ => requires (T q) { q + q; }; }) { return 1; }
EXPORT template <class T> int b(T t) requires (do { do_return requires (T q, int r) { q + r; }; }) { return 1; }
EXPORT template <class T> auto c(T t) -> decltype(do { int s = 0; template for (auto x : {1, 2}) { s += x; } do_return s + t; }) { return 1; }
EXPORT template <class T> auto d(T t) -> decltype(do { int s = 0; template for (auto x : Two{1, 2}) { s += x; } do_return s + t; }) { return 1; }
EXPORT template <class T> auto e(T t) -> decltype(match (t) { case auto x => [x] { using namespace Outer; return Value{x}.v; }(); }) { return 1; }
EXPORT template <class T> auto f(T t) -> decltype(match (t) -> int { case _ => [] { int local(T); return sizeof(local(1)); }(); }) { return 1; }

//--- outer.h
#pragma once
namespace Outer { struct Value { int v; }; }

//--- M.cppm
module;
#include "outer.h"
export module M;
#define EXPORT export
#include "header.h"
int instantiate() { return a(1) + b(1) + c(1) + d(1) + e(1) + f(1); }

//--- use.cpp
import M;
int use() { return a(1) + b(1) + c(1) + d(1) + e(1) + f(1); }

//--- text.cpp
int local(int);
int use() { return a(1) + b(1) + c(1) + d(1) + e(1) + f(1); }
