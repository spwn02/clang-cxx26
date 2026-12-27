// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface %t/m1.cppm -o %t/m1.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface %t/m2.cppm -o %t/m2.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2.pcm -fsyntax-only -verify=same %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DPLAIN_HANDLER=2 %t/m2.cppm -o %t/m2-plain_handler.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-plain_handler.pcm -fsyntax-only -verify=plain_handler %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_HANDLER=2 %t/m2.cppm -o %t/m2-expanded_handler.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_handler.pcm -fsyntax-only -verify=expanded_handler %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_PATTERN=2 %t/m2.cppm -o %t/m2-expanded_pattern.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_pattern.pcm -fsyntax-only -verify=expanded_pattern %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_REST=2 %t/m2.cppm -o %t/m2-expanded_rest.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_rest.pcm -fsyntax-only -verify=expanded_rest %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_ELSE=2 %t/m2.cppm -o %t/m2-expanded_else.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_else.pcm -fsyntax-only -verify=expanded_else %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_WHILE=2 %t/m2.cppm -o %t/m2-expanded_while.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_while.pcm -fsyntax-only -verify=expanded_while %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_FOR=2 %t/m2.cppm -o %t/m2-expanded_for.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_for.pcm -fsyntax-only -verify=expanded_for %t/use.cpp
// RUN: %clang_cc1 -std=c++2d -I %t -emit-module-interface -DEXPANDED_SECOND=2 %t/m2.cppm -o %t/m2-expanded_second.pcm
// RUN: %clang_cc1 -std=c++2d -I %t -fmodule-file=m1=%t/m1.pcm -fmodule-file=m2=%t/m2-expanded_second.pcm -fsyntax-only -verify=expanded_second %t/use.cpp

// Two modules that include the same header, with an inline function that has a
// case condition (C++29, P2688), are not an ODR violation when both are
// imported (same-*: no diagnostic). What the check compares is the hash of the
// function body (the ODR hash).
//
// A case condition whose pattern selects between alternatives (an or-pattern)
// is expanded into one candidate for each alternative, and an if statement
// holds the case condition and an empty compound statement where the handler
// was written: the handler of each candidate is in the case condition, not in
// the statement. The ODR hash covers the candidates (the rest of the condition
// after its `and`, the handler, the increment of a for statement), so a
// function that differs in the handler of an or-pattern (expanded_handler) is a
// different definition, as one that differs in the handler of a pattern with a
// single alternative (plain_handler) is. The other functions are the control:
// what they differ in (the pattern, the rest of the condition, the else
// statement, the body of a loop, the increment, a second case condition) was
// told apart before.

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
#ifndef EXPANDED_REST
#define EXPANDED_REST 0
#endif
#ifndef EXPANDED_ELSE
#define EXPANDED_ELSE 1
#endif
#ifndef EXPANDED_WHILE
#define EXPANDED_WHILE 1
#endif
#ifndef EXPANDED_FOR
#define EXPANDED_FOR 1
#endif
#ifndef EXPANDED_SECOND
#define EXPANDED_SECOND 1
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
inline int expanded_rest(P p, bool b) {
  if (case [0, int a] or [int a, 0] = p and (b or p.a == EXPANDED_REST)) {
    return 1;
  }
  return 0;
}
inline int expanded_else(P p) {
  if (case [0, int a] or [int a, 0] = p) {
    return 1;
  } else {
    return EXPANDED_ELSE;
  }
}
inline int expanded_while(P p) {
  while (case [0, int a] or [int a, 0] = p) {
    return EXPANDED_WHILE;
  }
  return 0;
}
inline int expanded_for(P p) {
  for (int i = 0; case [0, int a] or [int a, 0] = p; i += EXPANDED_FOR) {
    return i;
  }
  return 0;
}
inline int expanded_second(P p) {
  if (case [0, int a] or [int a, 0] = p) {
    return 1;
  } else if (case [1, int a] or [int a, 1] = p) {
    return EXPANDED_SECOND;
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
int use(P p, bool b) {
  return plain_handler(p) + expanded_handler(p) + expanded_pattern(p) +
         expanded_rest(p, b) + expanded_else(p) + expanded_while(p) +
         expanded_for(p) + expanded_second(p);
}
// plain_handler-error@*:* {{'plain_handler' has different definitions in different modules}}
// plain_handler-note@*:* {{but in '' found a different body}}
// expanded_handler-error@*:* {{'expanded_handler' has different definitions in different modules}}
// expanded_handler-note@*:* {{but in '' found a different body}}
// expanded_pattern-error@*:* {{'expanded_pattern' has different definitions in different modules}}
// expanded_pattern-note@*:* {{but in '' found a different body}}
// expanded_rest-error@*:* {{'expanded_rest' has different definitions in different modules}}
// expanded_rest-note@*:* {{but in '' found a different body}}
// expanded_else-error@*:* {{'expanded_else' has different definitions in different modules}}
// expanded_else-note@*:* {{but in '' found a different body}}
// expanded_while-error@*:* {{'expanded_while' has different definitions in different modules}}
// expanded_while-note@*:* {{but in '' found a different body}}
// expanded_for-error@*:* {{'expanded_for' has different definitions in different modules}}
// expanded_for-note@*:* {{but in '' found a different body}}
// expanded_second-error@*:* {{'expanded_second' has different definitions in different modules}}
// expanded_second-note@*:* {{but in '' found a different body}}
