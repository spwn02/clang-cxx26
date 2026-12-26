// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -ferror-limit=0 -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=greeting_text %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_FIRST -Rmacro-role -Xclang -code-completion-at=%s:86:28 %s -o - 2>&1 | FileCheck %s --check-prefix=FIRST --implicit-check-not='label=items' --implicit-check-not='label=hello' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_NEXT -Rmacro-role -Xclang -code-completion-at=%s:90:32 %s -o - 2>&1 | FileCheck %s --check-prefix=NEXT --implicit-check-not='label=hello' --implicit-check-not='label=greeting' --implicit-check-not='label=cart' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_ARG -Rmacro-role -Xclang -code-completion-at=%s:95:52 %s -o - 2>&1 | FileCheck %s --check-prefix=ARG --implicit-check-not='macro completion' --implicit-check-not='error:'
// RUN: %python %S/Inputs/gen_large.py tr 300 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// tr! (cxx26/examples/macros/include/tr.h): a message key looked up in a
// catalog at compile time, its {name} placeholders filled from named
// arguments. Diagnostics and their fix-its, token roles, the shape of the
// expansion, completion of key segments and in an argument, and a large input.

#include <tr.h>

#include <string>

inline constexpr i18n::catalog messages = {
    {"greeting.hello", "Hello, {name}!"},
    {"cart.items", "{count} items in your cart"},
    {"cart.empty", "Your cart is empty"},
    {"cart.twice", "{n} and {n}"},
    {"cart.pair", "{a} then {b}"},
};

inline constexpr i18n::catalog broken = {
    {"bad.open", "a { b"},
    {"bad.close", "a } b"},
    {"bad.empty", "{}"},
    {"bad.space", "{a b}"},
    {"bad.index", "{0}"},
    {"ok.braces", "{{literal}} {x}"},
};

#if defined(CASE_DIAG)

auto unknown = tr!<messages>(greeting.helo); // expected-error {{unknown message key 'greeting.helo'; did you mean 'greeting.hello'?}}
auto missing = tr!<messages>(greeting.hello); // expected-error {{missing argument 'name' for 'greeting.hello'}}
auto unused = tr!<messages>(cart.empty, extra = 1); // expected-warning {{argument 'extra' is not used by 'cart.empty'}}
auto twice = tr!<messages>(cart.items, count = 1, count = 2); // expected-error {{argument 'count' given twice}} expected-note {{first given here}}
auto empty = tr!<messages>(); // expected-error {{expression macro 'tr<messages>' reported an error}} expected-note@*:* {{constexpr message with tag 'tr': tr! expects a message key}} expected-note@*:* 2 {{in call to}}

#elif defined(CASE_DIAG_MORE)

auto far = tr!<messages>(zzz.qqq); // expected-error {{unknown message key 'zzz.qqq'}}
auto prefix_only = tr!<messages>(cart); // expected-error {{unknown message key 'cart'}}
auto two_missing = tr!<messages>(cart.pair); // expected-error {{missing argument 'a' for 'cart.pair'}} expected-error {{missing argument 'b' for 'cart.pair'}}
auto one_given = tr!<messages>(cart.pair, b = 2); // expected-error {{missing argument 'a' for 'cart.pair'}}
auto keyword_segment = tr!<messages>(cart.new); // expected-error {{unknown message key 'cart.new'}}
auto not_a_name = tr!<messages>(1); // expected-error {{expected a key segment}}
auto digit_segment = tr!<messages>(cart.404); // expected-error {{expected a key segment}}
auto trailing_dot = tr!<messages>(cart.); // expected-error {{expected a key segment}}
auto leading_dot = tr!<messages>(.cart); // expected-error {{expected a key segment}}
auto after_key = tr!<messages>(cart.empty 1); // expected-error {{expected '.' or ',' after a message key}}
auto not_named = tr!<messages>(cart.empty, 1); // expected-error {{expected an argument written 'name = expression'}}
auto no_value = tr!<messages>(cart.items, count =); // expected-error {{expected an expression after '='}}
auto empty_argument = tr!<messages>(cart.items, , count = 1); // expected-error {{expected an argument before ','}}
auto open = tr!<broken>(bad.open); // expected-error {{malformed placeholder in message 'bad.open'}}
auto close = tr!<broken>(bad.close); // expected-error {{malformed placeholder in message 'bad.close'}}
auto bare = tr!<broken>(bad.empty); // expected-error {{malformed placeholder in message 'bad.empty'}}
auto spaced = tr!<broken>(bad.space); // expected-error {{malformed placeholder in message 'bad.space'}}
auto numbered = tr!<broken>(bad.index); // expected-error {{malformed placeholder in message 'bad.index'}}
auto braces_ok = tr!<broken>(ok.braces, x = 1);
auto many_unused = tr!<messages>(cart.empty, a = 1, b = 2); // expected-warning {{argument 'a' is not used by 'cart.empty'}} expected-warning {{argument 'b' is not used by 'cart.empty'}}
auto repeated_ok = tr!<messages>(cart.twice, n = 1);

#elif defined(CASE_VALID)

std::string greeting_text() { return tr!<messages>(greeting.hello, name = std::string("Ann")); }
std::string items_text(int n) { return tr!<messages>(cart.items, count = n); }
#define ID(x) (x)
std::string wrapped() { return ID(tr!<messages>(cart.items, count = 1)); }

#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = tr!<messages>(greeting.helo, name = 1);
auto missing = tr!<messages>(greeting.hello);
#elif defined(CASE_COMPLETE_FIRST)

auto first = tr!<messages>();

#elif defined(CASE_COMPLETE_NEXT)

auto next = tr!<messages>(cart.);

#elif defined(CASE_COMPLETE_ARG)

int counter = 0;
auto in_arg = tr!<messages>(cart.items, count = cou);

#endif

// Where the diagnostics are: an error about a key at its range (first segment
// to last); an unused argument at the argument's name, with the range of its
// fix-it; a duplicate at the second name.
// WHERE: tr.cpp:42:30:{42:30-42:43}: error: unknown message key 'greeting.helo'; did you mean 'greeting.hello'?
// WHERE: tr.cpp:43:30:{43:30-43:44}: error: missing argument 'name' for 'greeting.hello'
// WHERE: tr.cpp:44:41: warning: argument 'extra' is not used by 'cart.empty'
// WHERE: tr.cpp:45:51: error: argument 'count' given twice
// WHERE: tr.cpp:45:40: note: first given here

// The fix-its: a near key is replaced (the whole key range), a missing
// argument is inserted after the key, an unused argument is removed with the
// comma before it; a duplicate has none.
// FIXIT: tr.cpp:42:30: error: unknown message key 'greeting.helo'; did you mean 'greeting.hello'?
// FIXIT: fix-it:"{{.*}}tr.cpp":{42:30-42:43}:"greeting.hello"
// FIXIT: tr.cpp:43:30: error: missing argument 'name' for 'greeting.hello'
// FIXIT: fix-it:"{{.*}}tr.cpp":{43:44-43:44}:", name = "
// FIXIT: tr.cpp:44:41: warning: argument 'extra' is not used by 'cart.empty'
// FIXIT: fix-it:"{{.*}}tr.cpp":{44:39-44:50}:""
// FIXIT: tr.cpp:45:51: error: argument 'count' given twice
// FIXIT: tr.cpp:45:40: note: first given here

// Each key segment is an enum constant (11), each argument name a parameter
// (2), with no modifiers; the dots get no role.
// ROLE: tr.cpp:74:52: remark: macro role kind=11 modifiers=0
// ROLE: tr.cpp:74:61: remark: macro role kind=11 modifiers=0
// ROLE: tr.cpp:74:68: remark: macro role kind=2 modifiers=0
// ROLE: tr.cpp:75:54: remark: macro role kind=11 modifiers=0
// ROLE: tr.cpp:75:59: remark: macro role kind=11 modifiers=0
// ROLE: tr.cpp:75:66: remark: macro role kind=2 modifiers=0
// ROLE: tr.cpp:77:49: remark: macro role kind=11 modifiers=0
// ROLE: tr.cpp:77:54: remark: macro role kind=11 modifiers=0
// ROLE: tr.cpp:77:61: remark: macro role kind=2 modifiers=0

// The expansion of the first function's tr!: one std::format call, the text
// with each placeholder renumbered, then each argument once, in parentheses,
// at the user's tokens.
// AST: CXXMacroInvocationExpr {{.*}} 'string':'std::string'
// AST: CallExpr {{.*}} 'string':'std::string'
// AST: DeclRefExpr {{.*}} 'format'
// AST: NestedNameSpecifier Namespace {{.*}} 'std'
// AST: StringLiteral {{.*}} "Hello, {0}!"
// AST: CXXFunctionalCastExpr {{.*}} 'std::string' functional cast to std::string

// The macro reports an error: the roles it had set on the key are still
// reported, after the error (the key is a key even when it is unknown).
// FAILROLE: tr.cpp:82:29: error: unknown message key 'greeting.helo'; did you mean 'greeting.hello'?
// FAILROLE: tr.cpp:82:29: remark: macro role kind=11 modifiers=0 expansion=
// FAILROLE: tr.cpp:82:38: remark: macro role kind=11 modifiers=0 expansion=
// FAILROLE: tr.cpp:82:44: remark: macro role kind=2 modifiers=0 expansion=
// FAILROLE: tr.cpp:83:30: error: missing argument 'name' for 'greeting.hello'
// FAILROLE: tr.cpp:83:30: remark: macro role kind=11 modifiers=0 expansion=
// FAILROLE: tr.cpp:83:39: remark: macro role kind=11 modifiers=0 expansion=

// Completing at the first segment: the first segments of the catalog, as
// values; no later segment and no error.
// FIRST: remark: macro completion kind=7 label=greeting insert=greeting detail=message group
// FIRST: remark: macro completion kind=7 label=cart insert=cart detail=message group

// Completing after `cart.`: the segments under cart, with the text of a
// final one as its documentation; never one under greeting.
// NEXT: remark: macro completion kind=7 label=items insert=items detail=message documentation={count} items in your cart
// NEXT: remark: macro completion kind=7 label=empty insert=empty detail=message documentation=Your cart is empty

// Completing in an argument's expression: the user's tokens are injected, so
// ordinary C++ completion offers the variable; the macro offers no candidate
// of its own.
// ARG: COMPLETION: counter : [#int#]counter
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=HOVER --implicit-check-not='remark: macro hover'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=FAILHOVER --implicit-check-not='remark: macro hover'

// Hover text (K9): a known key, from its first segment to its last, shows its
// message text as written in the catalog, also inside a preprocessor macro
// argument.
// HOVER: tr.cpp:74:52:{74:52-74:66}: remark: macro hover text=Hello, {name}! expansion=
// HOVER: tr.cpp:75:54:{75:54-75:64}: remark: macro hover text={count} items in your cart expansion=
// HOVER: tr.cpp:77:49:{77:49-77:59}: remark: macro hover text={count} items in your cart expansion=

// An unknown key has no text; a known key keeps its text when the invocation
// reports an error after the lookup (a missing argument: status 1).
// FAILHOVER: tr.cpp:82:15:{82:15-82:53}: remark: macro invocation status=1
// FAILHOVER: tr.cpp:83:30:{83:30-83:44}: error: missing argument 'name' for 'greeting.hello'
// FAILHOVER: tr.cpp:83:30:{83:30-83:44}: remark: macro hover text=Hello, {name}! expansion=[[#M:]] [-Rmacro-record]
// FAILHOVER: tr.cpp:83:16:{83:16-83:45}: remark: macro invocation status=1 expansion=[[#M]]
