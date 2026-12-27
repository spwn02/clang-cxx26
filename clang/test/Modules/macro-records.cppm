// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-name=MacroRecords -x c++-module --precompile %s -o %t.pcm
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-file=MacroRecords=%t.pcm -fsyntax-only -Rmacro-record -DCASE_INVOCATION %S/Inputs/macro-records-use.cpp 2>&1 | FileCheck %S/Inputs/macro-records-use.cpp --check-prefix=INVOCATION --implicit-check-not='remark: macro'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-file=MacroRecords=%t.pcm -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_REFERENCE %S/Inputs/macro-records-use.cpp 2>&1 | FileCheck %S/Inputs/macro-records-use.cpp --check-prefix=REFERENCE --implicit-check-not='remark: macro'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-file=MacroRecords=%t.pcm -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_HOVER %S/Inputs/macro-records-use.cpp 2>&1 | FileCheck %S/Inputs/macro-records-use.cpp --check-prefix=HOVER --implicit-check-not='remark: macro'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-file=MacroRecords=%t.pcm -fsyntax-only -Rmacro-record -fdiagnostics-print-source-range-info -DCASE_LINK %S/Inputs/macro-records-use.cpp 2>&1 | FileCheck %S/Inputs/macro-records-use.cpp --check-prefix=LINK --implicit-check-not='remark: macro'

// The macro records of an invocation of a macro imported from a module. The
// interface evaluates nothing; each case of the use file has its own RUN and
// holds exactly one invocation, so every case is expansion 1.
module;
#include <__meta/token_locations.h>
export module MacroRecords;

using std::meta::token_sequence;
namespace mx = std::meta::__x;

export __macro rec(token_sequence ts) { return ^^{ 1 }; }

export namespace hdr { inline int thing = 0; }
export __macro refer(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^hdr::thing, true); return ^^{ 1 }; }
export __macro hint(token_sequence ts) { (void)mx::__hover(ts[0], "from the header"); return ^^{ 1 }; }
export __macro linked(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 1 }; }
