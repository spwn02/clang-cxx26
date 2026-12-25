// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-name=MacroRecords -x c++-module --precompile %s -o %t.pcm
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fmodule-file=MacroRecords=%t.pcm -fsyntax-only -Rmacro-record -DCASE_INVOCATION %S/Inputs/macro-records-use.cpp 2>&1 | FileCheck %S/Inputs/macro-records-use.cpp --check-prefix=INVOCATION --implicit-check-not='remark: macro'

// The macro records of an invocation of a macro imported from a module. The
// interface evaluates nothing; each case of the use file has its own RUN and
// holds exactly one invocation, so every case is expansion 1.
module;
#include <__meta/token_locations.h>
export module MacroRecords;

using std::meta::token_sequence;
namespace mx = std::meta::__x;

export __macro rec(token_sequence ts) { return ^^{ 1 }; }
