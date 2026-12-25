// RUN: not --crash %clang_cc1 -fsyntax-only %s 2>&1 | FileCheck %s
// REQUIRES: crash-recovery

// Stack traces also require back traces.
// REQUIRES: backtrace

// When the parser faults, the stack trace prints its current token. A crash in
// the middle of the lexer leaves that token with a location no file entry of
// the source manager covers, and printing it asserted from inside the crash
// handler, which buried the original fault under an unrelated assertion
// (https://github.com/spwn02/clang-cxx26/issues/615). The debug pragma puts the
// parser's current token at such a location and then crashes the parser.

#pragma clang __debug parser_crash_bad_location

// CHECK-NOT: Assertion
// CHECK: Stack dump:
// CHECK-NEXT: 0. Program arguments: {{.*}}clang
// CHECK-NEXT: 1. <invalid location> parser at a location outside the source manager
