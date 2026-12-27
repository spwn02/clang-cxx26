// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface %t/m1.cppm -o %t/m1.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface %t/m2.cppm -o %t/m2.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DPLAIN_HANDLER=2 %t/m2.cppm -o %t/m2-plain-handler.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_HANDLER=2 %t/m2.cppm -o %t/m2-expanded-handler.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_PATTERN=2 %t/m2.cppm -o %t/m2-expanded-pattern.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2.pcm -fsyntax-only -verify=same %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-plain-handler.pcm -fsyntax-only -verify=plain %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded-handler.pcm -fsyntax-only -verify=same %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded-pattern.pcm -fsyntax-only -verify=pattern %t/use.cpp

// Two modules that include the same header, with an inline function that has a
// case condition (C++29, P2688), are not an ODR violation when both are
// imported (same-*: no diagnostic). What the check compares is the hash of
// the function body (the ODR hash).
//
// A case condition whose pattern selects between alternatives (an or-pattern)
// is expanded into one candidate for each alternative, and the statement holds
// the case condition and an empty compound statement where the handler was
// written; the candidates (the handler and the rest of the condition) are not
// part of the ODR hash, which keeps the value it had before they were visible to
// the tools that walk the statement. So:
//  - a handler that differs in a single pattern (plain-*) is an ODR violation;
//  - a pattern that differs in an or-pattern (pattern-*) is an ODR violation;
//  - a handler that differs in an or-pattern is not diagnosed (same-*): the
//    hash does not tell the two functions apart. It is what the check has
//    always done for the statement, and a limitation of it.

//--- odr.h
#ifndef PLAIN_HANDLER
#define PLAIN_HANDLER 1
#endif
#ifndef EXPANDED_HANDLER
#define EXPANDED_HANDLER 1
#endif
#ifndef EXPANDED_PATTERN
#define EXPANDED_PATTERN 0
#endif
struct P { int a, b; };
inline int plain_handler(P p) {
  if (case [0, int a] = p) {
    return PLAIN_HANDLER;
  }
  return 0;
}
inline int expanded_handler(P p) {
  if (case [0, int a] or [int a, 0] = p) {
    return EXPANDED_HANDLER;
  }
  return 0;
}
inline int expanded_pattern(P p) {
  if (case [EXPANDED_PATTERN, int a] or [int a, 0] = p) {
    return 1;
  }
  return 0;
}

//--- m1.cppm
module;
#include "odr.h"
export module m1;
export constexpr bool r1 = true;

//--- m2.cppm
module;
#include "odr.h"
export module m2;
export constexpr bool r2 = true;

//--- use.cpp
// same-no-diagnostics
#include "odr.h"
import m1;
import m2;
static_assert(r1 && r2);
int use(P p) { return plain_handler(p) + expanded_handler(p) + expanded_pattern(p); }
// plain-error@*:* {{'plain_handler' has different definitions in different modules}}
// plain-note@*:* {{but in '' found a different body}}
// pattern-error@*:* {{'expanded_pattern' has different definitions in different modules}}
// pattern-note@*:* {{but in '' found a different body}}
