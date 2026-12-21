// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=FLAG

// The invocation record of an expression macro (-Rmacro-record). The flag
// exists; the record itself is not emitted yet.
// XFAIL: *

// FLAG-NOT: unknown remark option
// FLAG: remark: macro invocation status=0
