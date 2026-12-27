// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/plain.ll %t/plain.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/optnone.ll %t/optnone.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/pack.ll %t/pack.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/visibility.ll %t/visibility.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/attribute.ll %t/attribute.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/section.ll %t/section.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/all.ll %t/all.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/lambda.ll %t/lambda.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/local.ll %t/local.cpp
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o %t/variable.ll %t/variable.cpp
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/plain.ll | sort -u > %t/plain.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/optnone.ll | sort -u > %t/optnone.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/pack.ll | sort -u > %t/pack.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/visibility.ll | sort -u > %t/visibility.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/attribute.ll | sort -u > %t/attribute.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/section.ll | sort -u > %t/section.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/all.ll | sort -u > %t/all.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/lambda.ll | sort -u > %t/lambda.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/local.ll | sort -u > %t/local.names
// RUN: grep -o '@_Z[A-Za-z0-9_]*match_select[A-Za-z0-9_]*' %t/variable.ll | sort -u > %t/variable.names
// RUN: FileCheck %s --input-file=%t/plain.names
// RUN: diff %t/plain.names %t/optnone.names
// RUN: diff %t/plain.names %t/pack.names
// RUN: diff %t/plain.names %t/visibility.names
// RUN: diff %t/plain.names %t/attribute.names
// RUN: diff %t/plain.names %t/section.names
// RUN: diff %t/plain.names %t/all.names
// RUN: not diff %t/plain.names %t/lambda.names
// RUN: not diff %t/plain.names %t/local.names
// RUN: not diff %t/plain.names %t/variable.names
// RUN: not diff %t/lambda.names %t/local.names
// RUN: not diff %t/lambda.names %t/variable.names
// RUN: not diff %t/local.names %t/variable.names

// The mangled name of a function template whose return type holds a match that
// holds a lambda-expression is made from what the lambda is (see
// match-expression-mangle-lambda-signature.cpp), and that is what the lambda
// says, not what the translation unit that includes the header it is in has
// done to it: a pragma that applies an attribute to the declarations that are
// made while it is in effect ('#pragma clang attribute', 'optimize', 'pack',
// 'GCC visibility', 'clang section') is not part of the code of the lambda, and
// a header that is included under one has the lambda named as it is under none
// (a function template that is the same in two translation units would be two,
// and the linker would keep the one of the translation unit that it likes).
// What the lambda writes is still part of its code: an attribute on the lambda,
// on a local class, on a local variable.

//--- h.h
#pragma once
#ifndef LAMBDA_ATTR
#define LAMBDA_ATTR
#endif
#ifndef LOCAL_ATTR
#define LOCAL_ATTR
#endif
#ifndef VARIABLE_ATTR
#define VARIABLE_ATTR
#endif
template <class T>
auto s(T) -> decltype(match (T{}) {
  case _ => [] () LAMBDA_ATTR {
    struct LOCAL_ATTR L { int a; bool f() { return a > 0; } };
    union U { int a; float b; };
    enum E { A, B };
    static int v = 1;
    int w VARIABLE_ATTR = 2;
    return L{1}.f() && U{1}.a && A == 0 && v && w;
  }();
}) {
  return {};
}
inline void use() { s(1); }

//--- plain.cpp
#include "h.h"
// CHECK: @_Z1sIiEDTu14__match_selectLj{{[0-9]+}}EEET_
void entry() { use(); }

//--- optnone.cpp
#pragma clang optimize off
#include "h.h"
#pragma clang optimize on
void entry() { use(); }

//--- pack.cpp
#pragma pack(push, 1)
#include "h.h"
#pragma pack(pop)
void entry() { use(); }

//--- visibility.cpp
#pragma GCC visibility push(hidden)
#include "h.h"
#pragma GCC visibility pop
void entry() { use(); }

//--- attribute.cpp
#pragma clang attribute push(__attribute__((annotate("x"))), apply_to = any(function, record, enum, variable))
#include "h.h"
#pragma clang attribute pop
void entry() { use(); }

//--- section.cpp
#pragma clang section text = "mytext" bss = "mybss" data = "mydata" rodata = "myrodata"
#include "h.h"
#pragma clang section text = "" bss = "" data = "" rodata = ""
void entry() { use(); }

//--- all.cpp
#pragma pack(push, 2)
#pragma GCC visibility push(hidden)
#pragma clang optimize off
#pragma clang attribute push(__attribute__((annotate("y"))), apply_to = any(function, record, enum, variable))
#pragma clang section text = "mytext"
#include "h.h"
#pragma clang section text = ""
#pragma clang attribute pop
#pragma clang optimize on
#pragma GCC visibility pop
#pragma pack(pop)
void entry() { use(); }

//--- lambda.cpp
#define LAMBDA_ATTR __attribute__((noinline))
#include "h.h"
void entry() { use(); }

//--- local.cpp
#define LOCAL_ATTR __attribute__((aligned(8)))
#include "h.h"
void entry() { use(); }

//--- variable.cpp
#define VARIABLE_ATTR __attribute__((unused))
#include "h.h"
void entry() { use(); }
