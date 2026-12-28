// The files of diagnostics are outputs of the build, not of the scan.

// RUN: rm -rf %t && mkdir -p %t
// RUN: clang-scan-deps -format=p1689 -- %clangxx -std=c++20 -c %s -o %t/a.o --serialize-diagnostics %t/a.dia -Xclang -diagnostic-log-file -Xclang %t/a.log | FileCheck %s
// RUN: not ls %t/a.dia
// RUN: not ls %t/a.log

export module M;

// CHECK: "logical-name": "M"
