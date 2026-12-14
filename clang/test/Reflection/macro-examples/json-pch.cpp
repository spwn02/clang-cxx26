// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -x c++-header -o %t.pch %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -DMAIN -include-pch %t.pch -fsyntax-only -Wmacro-located-diagnostics -Xclang -verify %s

// json! across a precompiled header: the header part defines config() with a
// json! invocation; the main part, compiled against the PCH, invokes json!
// again (the macro itself comes from the PCH) and uses config().

#ifndef MAIN

#include <json.h>

inline auto config() { return json!({"port": 8080}); }

#else

#ifdef NOPCH
#include <json.h>
#endif

auto dup = json!({"a": 1, "a": prot}); // expected-error {{duplicate key "a"}} expected-note {{first defined here}} expected-error {{use of undeclared identifier 'prot'}} expected-note {{in expansion of expression macro 'json'}}

#ifndef NOPCH
int port() { return config().port; }
#endif

#endif

// The roles of the failed invocation are the same with the PCH and without it
// (json.h included straight): the two keys are fields, the numbers numbers,
// and the undeclared C++ value has none. --implicit-check-not proves nothing
// else is delivered.
// ROLE: json-pch.cpp:20:27: error: duplicate key "a"
// ROLE: json-pch.cpp:20:19: remark: macro role kind=6 modifiers=1
// ROLE: json-pch.cpp:20:24: remark: macro role kind=25 modifiers=0
// ROLE: json-pch.cpp:20:27: remark: macro role kind=6 modifiers=1
// ROLE: json-pch.cpp:20:32: error: use of undeclared identifier 'prot'

// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -DMAIN -include-pch %t.pch -fsyntax-only -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -DMAIN -DNOPCH -fsyntax-only -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
