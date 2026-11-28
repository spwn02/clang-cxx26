// RUN: not %clang_cc1 -std=c++20 -fsyntax-only -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s
// RUN: cp %s %t.cpp
// RUN: not %clang_cc1 -std=c++20 -fixit %t.cpp
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -Werror %t.cpp
// RUN: FileCheck --check-prefix=FIXED %s < %t.cpp

template <class T> concept C = true;

C code = 1;
// CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:2-[[@LINE-1]]:2}:" auto"
// FIXED: C auto code = 1;

void f(C x, C& y);
// CHECK: fix-it:"{{.*}}":{[[@LINE-1]]:9-[[@LINE-1]]:9}:" auto"
// CHECK: fix-it:"{{.*}}":{[[@LINE-2]]:14-[[@LINE-2]]:14}:" auto"
// FIXED: void f(C auto x, C auto& y);
