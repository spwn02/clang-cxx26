// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -x c++-header -Xclang -emit-pch %S/Inputs/macro-records.h -o %t.pch
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -include-pch %t.pch -fsyntax-only -Rmacro-record -DCASE_INVOCATION %s 2>&1 | FileCheck %s --check-prefix=INVOCATION --implicit-check-not='remark: macro'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -include-pch %t.pch -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_REFERENCE %s 2>&1 | FileCheck %s --check-prefix=REFERENCE --implicit-check-not='remark: macro'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -include-pch %t.pch -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_NOTE %s 2>&1 | FileCheck %s --check-prefix=NOTE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -include-pch %t.pch -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_HOVER %s 2>&1 | FileCheck %s --check-prefix=HOVER --implicit-check-not='remark: macro'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -include-pch %t.pch -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_LINK %s 2>&1 | FileCheck %s --check-prefix=LINK --implicit-check-not='remark: macro'

// The macro records of an invocation of a macro read back from a PCH. The
// header evaluates nothing; each case has its own RUN and holds exactly one
// invocation, so every case is expansion 1.

#ifdef CASE_INVOCATION
int r = rec!(t);
// INVOCATION: macro-records.cpp:[[# @LINE - 1]]:9: remark: macro invocation status=0 expansion=1 truncated=0
#endif

#ifdef CASE_REFERENCE
int r = refer!(thing);
// REFERENCE: macro-records.cpp:[[# @LINE - 1]]:16:{[[# @LINE - 1]]:16-[[# @LINE - 1]]:21}: remark: macro reference entity='hdr::thing' rename=1 expansion=1
// REFERENCE: macro-records.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:22}: remark: macro invocation status=0 expansion=1 truncated=0
#endif

#ifdef CASE_NOTE
// The note at the header's declaration follows the located warning of its
// body.
int r = annotate!(thing);
// NOTE: macro-records.cpp:[[# @LINE - 1]]:19:{{.*}} warning: annotated
// NOTE: macro-records.h:[[#]]:28: note: thing declared here
#endif

#ifdef CASE_HOVER
int r = hint!(thing);
// HOVER: macro-records.cpp:[[# @LINE - 1]]:15:{[[# @LINE - 1]]:15-[[# @LINE - 1]]:20}: remark: macro hover text=from the header expansion=1
// HOVER: macro-records.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:21}: remark: macro invocation status=0 expansion=1 truncated=0
#endif

#ifdef CASE_LINK
int r = linked!(a a);
// LINK: macro-records.cpp:[[# @LINE - 1]]:19:{[[# @LINE - 1]]:19-[[# @LINE - 1]]:20}{[[# @LINE - 1]]:17-[[# @LINE - 1]]:18}: remark: macro link expansion=1
// LINK: macro-records.cpp:[[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:21}: remark: macro invocation status=0 expansion=1 truncated=0
#endif
