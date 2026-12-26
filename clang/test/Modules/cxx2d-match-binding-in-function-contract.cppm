// A match whose pattern variable is used in the predicate of a function
// contract specifier, in a module: the variable is in the hidden function
// context that the match has where the specifier of a function declarator is
// parsed (there is no function yet), the predicate is written to the module
// and read again, and it is the one that is evaluated where the function is
// called (for the function template, where it is instantiated). It asserted
// when the module was made.

// RUN: rm -rf %t && mkdir %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-module-interface %t/m.cppm -o %t/M.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu %t/M.pcm -emit-llvm -o - | FileCheck %s --check-prefix=MODULE
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=M=%t/M.pcm -emit-llvm -o - %t/u.cpp | FileCheck %s --check-prefix=USER
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-reduced-module-interface %t/m.cppm -o %t/R.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -fmodule-file=M=%t/R.pcm -emit-llvm -o - %t/u.cpp | FileCheck %s --check-prefix=USER

// MODULE-LABEL: define dso_local noundef i32 @_ZW1M6detaili(
// MODULE: store i32 %{{.*}}, ptr %w
// MODULE: icmp sgt i32 %{{.*}}, 0
// MODULE: label %contract.violation.handler
// MODULE-LABEL: define dso_local noundef i32 @_ZW1M3posi(
// MODULE: store i32 %{{.*}}, ptr %w
// MODULE: icmp sgt i32 %{{.*}}, 0
// MODULE: label %contract.violation.handler
// MODULE-LABEL: define dso_local noundef i32 @_ZW1M3resi(
// MODULE: store i32 %{{.*}}, ptr %w
// MODULE: label %contract.violation.handler
// MODULE-LABEL: define dso_local noundef i32 @_ZNW1M1S1mEi(
// MODULE: store i32 %{{.*}}, ptr %w
// MODULE: icmp sgt i32 %{{.*}}, 0
// MODULE: label %contract.violation.handler

// USER-LABEL: define dso_local noundef i32 @_Z3usev(
// USER-LABEL: define linkonce_odr noundef i32 @_ZW1M1tIiEiT_(
// USER: store i32 %{{.*}}, ptr %w
// USER: icmp sgt i32 %{{.*}}, 0
// USER: label %contract.violation.handler

//--- m.cppm
export module M;
// A function that is not exported has the namespace for its context where the
// specifier is parsed; the exported ones have the export declaration (the
// check of the boundary of the assertion did not look at a variable there).
int detail(const int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
export int call(int q) { return detail(q); }
export int pos(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
export int res(const int q) post(r : match (r) { case int w => w == q; }) { return q; }
export struct S {
  int m(int q) pre(match (q) { case 0 => false; case int w => w > 0; }) { return q; }
};
export template <class T> int t(T q) pre(match (q) { case 0 => false; case auto w => w > 0; }) { return q; }
//--- u.cpp
import M;
int use() { S s; return call(1) + pos(1) + res(2) + s.m(3) + t(4); }
