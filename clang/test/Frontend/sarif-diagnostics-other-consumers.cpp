// The SARIF printer is not the only consumer of the diagnostics, or not one at
// all, when the invocation or the tool has others.

// RUN: rm -rf %t && mkdir -p %t
// RUN: not %clang -fsyntax-only -fdiagnostics-format=sarif --serialize-diagnostics %t/a.dia %s 2>&1 | FileCheck %s
// RUN: c-index-test -read-diagnostics %t/a.dia 2>&1 | FileCheck --check-prefix=DIA %s
// RUN: not %clang_cc1 -fsyntax-only -fdiagnostics-format sarif -diagnostic-log-file %t/log %s 2>&1 | FileCheck %s
// RUN: FileCheck --check-prefix=LOG --input-file=%t/log %s
// RUN: %clang_cc1 -fsyntax-only -fdiagnostics-format sarif -verify %s
// RUN: not clang-extdef-mapping %s -- -fdiagnostics-format=sarif 2>&1 | FileCheck %s

// The diagnostics of a file that is read from a precompiled one, and of two
// files.
// RUN: %clang_cc1 -emit-pch -DVALID -o %t/a.ast %s
// RUN: %clang_cc1 -fsyntax-only -fdiagnostics-format sarif %t/a.ast 2>&1 | FileCheck --check-prefix=EMPTY %s
// RUN: echo bad > %t/bad.ast
// RUN: not %clang_cc1 -fsyntax-only -fdiagnostics-format sarif %t/bad.ast 2>&1 | FileCheck --allow-empty --check-prefix=BAD %s
// RUN: not %clang_cc1 -fsyntax-only -fdiagnostics-format sarif %s %s 2>&1 | FileCheck --check-prefixes=CHECK,SECOND %s

#ifndef VALID
int n = missing; // expected-error {{use of undeclared identifier 'missing'}}
#endif

// CHECK: "text":"use of undeclared identifier 'missing'"
// CHECK-SAME: "version":"2.1.0"
// SECOND: "text":"use of undeclared identifier 'missing'"
// SECOND-SAME: "version":"2.1.0"
// DIA: error: use of undeclared identifier 'missing'
// LOG: use of undeclared identifier &apos;missing&apos;
// EMPTY: "results":[]
// BAD-NOT: Assertion
