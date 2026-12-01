// The ODR hash of a reflection (^^int, ^^Base) must not use the pointers of the
// translation unit: two identical definitions that two modules got through a
// shared header hashed differently, and were reported as different (#557).
// Definitions that reflect different entities are still reported.
//
// RUN: rm -rf %t && split-file %s %t
//
// Identical definitions, in a template parameter's type and in a member:
// RUN: %clang_cc1 -std=c++26 -I%t/a -emit-module-interface %t/m1.cppm -o %t/m1a.pcm
// RUN: %clang_cc1 -std=c++26 -I%t/b -emit-module-interface %t/m2.cppm -o %t/m2b.pcm
// RUN: %clang_cc1 -std=c++26 -fmodule-file=M1=%t/m1a.pcm -fmodule-file=M2=%t/m2b.pcm -fsyntax-only -verify %t/use.cpp
//
// A template parameter of another reflection type is a different definition:
// RUN: %clang_cc1 -std=c++26 -I%t/c -emit-module-interface %t/m2.cppm -o %t/m2c.pcm
// RUN: not %clang_cc1 -std=c++26 -fmodule-file=M1=%t/m1a.pcm -fmodule-file=M2=%t/m2c.pcm -fsyntax-only %t/use.cpp 2>&1 | FileCheck %s --check-prefix=DIFF
//
// A member that reflects another entity is a different definition:
// RUN: %clang_cc1 -std=c++26 -I%t/d -emit-module-interface %t/m2.cppm -o %t/m2d.pcm
// RUN: not %clang_cc1 -std=c++26 -fmodule-file=M1=%t/m1a.pcm -fmodule-file=M2=%t/m2d.pcm -fsyntax-only %t/use.cpp 2>&1 | FileCheck %s --check-prefix=DIFF
//
// DIFF: error: 'S' has different definitions in different modules

//--- a/shared.h
#ifndef SHARED_H
#define SHARED_H
struct Base { int x; };
template <decltype(^^int) R> struct S { int z; static constexpr auto k = ^^Base; };
#endif

//--- b/shared.h
#ifndef SHARED_H
#define SHARED_H
struct Base { int x; };
template <decltype(^^int) R> struct S { int z; static constexpr auto k = ^^Base; };
#endif

//--- c/shared.h
#ifndef SHARED_H
#define SHARED_H
struct Base { int x; };
template <decltype(^^long) R> struct S { int z; static constexpr auto k = ^^Base; };
#endif

//--- d/shared.h
#ifndef SHARED_H
#define SHARED_H
struct Base { int x; };
template <decltype(^^int) R> struct S { int z; static constexpr auto k = ^^int; };
#endif

//--- m1.cppm
module;
#include "shared.h"
export module M1;
export using ::S;
export using ::Base;

//--- m2.cppm
module;
#include "shared.h"
export module M2;
export using ::S;
export using ::Base;

//--- use.cpp
// expected-no-diagnostics
import M1;
import M2;
S<^^Base> s;
