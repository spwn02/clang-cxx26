// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -x c++-header -Xclang -emit-pch %S/Inputs/macro-records.h -o %t.pch
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -include-pch %t.pch -fsyntax-only -Rmacro-record -DCASE_INVOCATION %s 2>&1 | FileCheck %s --check-prefix=INVOCATION --implicit-check-not='remark: macro'

// The macro records of an invocation of a macro read back from a PCH. The
// header evaluates nothing; each case has its own RUN and holds exactly one
// invocation, so every case is expansion 1.

#ifdef CASE_INVOCATION
int r = rec!(t);
// INVOCATION: macro-records.cpp:[[# @LINE - 1]]:9: remark: macro invocation status=0 expansion=1 truncated=0
#endif
