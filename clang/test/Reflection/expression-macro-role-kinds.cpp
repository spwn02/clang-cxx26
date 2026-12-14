// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role -Xclang -verify=kind29 -DKIND29 %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// The role kinds 23 to 28 (string, keyword, number, regexp, decorator, event)
// are accepted; the first value past them is not.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

#define ROLE_MACRO(NAME, KIND)                                                 \
  __macro NAME(token_sequence ts) {                                            \
    (void)mx::__role(ts[0], mx::__semantic_token_kind::KIND);                  \
    return ^^{ 0 };                                                            \
  }

ROLE_MACRO(k_string, string)
ROLE_MACRO(k_keyword, keyword)
ROLE_MACRO(k_number, number)
ROLE_MACRO(k_regexp, regexp)
ROLE_MACRO(k_decorator, decorator)
ROLE_MACRO(k_event, event)

__macro k29(token_sequence ts) {
  (void)mx::__role(ts[0], static_cast<mx::__semantic_token_kind>(29));
  return ^^{ 0 };
}

#ifndef KIND29
// expected-no-diagnostics
int a = k_string!(t1);
int b = k_keyword!(t2);
int c = k_number!(t3);
int d = k_regexp!(t4);
int e = k_decorator!(t5);
int f = k_event!(t6);
// CHECK: expression-macro-role-kinds.cpp:[[# @LINE - 6]]:19: remark: macro role kind=23 modifiers=0
// CHECK: expression-macro-role-kinds.cpp:[[# @LINE - 6]]:20: remark: macro role kind=24 modifiers=0
// CHECK: expression-macro-role-kinds.cpp:[[# @LINE - 6]]:19: remark: macro role kind=25 modifiers=0
// CHECK: expression-macro-role-kinds.cpp:[[# @LINE - 6]]:19: remark: macro role kind=26 modifiers=0
// CHECK: expression-macro-role-kinds.cpp:[[# @LINE - 6]]:22: remark: macro role kind=27 modifiers=0
// CHECK: expression-macro-role-kinds.cpp:[[# @LINE - 6]]:18: remark: macro role kind=28 modifiers=0
#else
int g = k29!(t7); // kind29-error {{expression macro 'k29' did not produce a token sequence}}
// kind29-note@* {{subexpression not valid in a constant expression}}
// kind29-note@27 {{in call to '__role(^^(token-sequence), 29, 0)'}}
// kind29-note@26 {{in call to 'k29({^^(token-sequence)})'}}
#endif
