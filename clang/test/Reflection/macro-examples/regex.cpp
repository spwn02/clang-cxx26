// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -ferror-limit=0 -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -ferror-limit=0 -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXMORE --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=first_date %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE -Rmacro-role -Xclang -code-completion-at=%s:87:6 %s -o - 2>&1 | FileCheck %s --check-prefix=MEMBER
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_STRING -Rmacro-role -Xclang -code-completion-at=%s:92:48 %s -o - 2>&1 | FileCheck %s --check-prefix=STRING --allow-empty
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_PLAIN -Rmacro-role -Xclang -code-completion-at=%s:96:46 %s -o - 2>&1 | FileCheck %s --check-prefix=PLAIN --allow-empty
// RUN: %python %S/Inputs/gen_large.py regex 20 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// regex! (cxx26/examples/macros/include/regex.h): diagnostics at the pattern
// string and the one fix-it, token roles (none), the shape of the expansion,
// completion of the result (the string has none: K7), and a large input.

#include <regex.h>

#include <optional>
#include <string_view>

#if defined(CASE_DIAG)

auto unbalanced = regex!("(ab"); // expected-error {{unbalanced '(' in pattern}}
auto nothing = regex!("*a"); // expected-error {{nothing to repeat before '*'}}
auto unknown_escape = regex!(R"(\q)"); // expected-error {{unknown escape '\q'}}
auto duplicate = regex!(R"((?<y>a)(?<y>b))"); // expected-error {{duplicate group name 'y'}}
auto misspelt = regex!(R"((?<year>a)\k<yeer>)"); // expected-error {{unknown group name 'yeer'; did you mean 'year'?}}
auto empty = regex!(); // expected-error {{expression macro 'regex' reported an error}} expected-note@*:* {{constexpr message with tag 'regex': regex! expects a pattern string}} expected-note@*:* 2 {{in call to}}

#elif defined(CASE_DIAG_MORE)

// More shapes of the same errors: each at the string token.
auto close = regex!("a)"); // expected-error {{unbalanced ')' in pattern}}
auto open_nested = regex!("((a)"); // expected-error {{unbalanced '(' in pattern}}
auto plus_first = regex!("+a"); // expected-error {{nothing to repeat before '+'}}
auto after_bar = regex!("a|?"); // expected-error {{nothing to repeat before '?'}}
auto after_open = regex!("(*a)"); // expected-error {{nothing to repeat before '*'}}
auto after_anchor = regex!("^*"); // expected-error {{nothing to repeat before '*'}}
auto brace_first = regex!("{2}a"); // expected-error {{nothing to repeat before '{'}}
auto twice = regex!("a**"); // expected-error {{nothing to repeat before '*'}}
auto lazy = regex!("a*?"); // expected-error {{lazy quantifiers are not supported}}
auto bad_brace = regex!("a{x"); // expected-error {{'{' does not start a repeat; write '\{' for a literal brace}}
auto reversed = regex!("a{3,2}"); // expected-error {{repeat count {3,2} is out of order}}
auto huge = regex!("a{70000}"); // expected-error {{repeat count 70000 is too large}}
auto class_open = regex!("[ab"); // expected-error {{unterminated character class in pattern}}
auto range_order = regex!("[z-a]"); // expected-error {{range 'z-a' is out of order in character class}}
auto class_escape = regex!(R"([\q])"); // expected-error {{unknown escape '\q'}}
auto trailing = regex!(R"(ab\)"); // expected-error {{trailing '\' in pattern}}
auto lookahead = regex!("a(?=b)"); // expected-error {{lookahead and lookbehind are not supported}}
auto lookbehind = regex!("(?<=a)b"); // expected-error {{lookahead and lookbehind are not supported}}
auto bad_group = regex!("(?x)"); // expected-error {{unknown group syntax '(?x'}}
auto name_open = regex!("(?<ab"); // expected-error {{unterminated group name in pattern}}
auto name_bad = regex!("(?<a-b>x)"); // expected-error {{invalid group name 'a-b'}}
auto name_digit = regex!("(?<1a>x)"); // expected-error {{invalid group name '1a'}}
auto name_keyword = regex!("(?<class>x)"); // expected-error {{invalid group name 'class'}}
auto name_whole = regex!("(?<whole>x)"); // expected-error {{group name 'whole' is reserved for the whole match}}
auto k_bare = regex!(R"(\k)"); // expected-error {{expected '<name>' after '\k'}}
auto k_open = regex!(R"((?<a>x)\k<a)"); // expected-error {{expected '<name>' after '\k'}}
auto not_a_string = regex!(abc); // expected-error {{regex! expects a pattern string}}
auto prefixed = regex!(u8"abc"); // expected-error {{regex! expects a pattern string}}
auto two_tokens = regex!("a", 1); // expected-error {{unexpected tokens after the pattern string}}
auto no_close_name = regex!(R"((?<year>a)\k<zzz>)"); // expected-error {{unknown group name 'zzz'}}
auto escaped_string = regex!("(?<year>a)\\k<yeer>"); // expected-error {{unknown group name 'yeer'; did you mean 'year'?}}
auto two_errors = regex!(R"((?<y>a)(?<y>b)\k<q>)"); // expected-error {{duplicate group name 'y'}} expected-error {{unknown group name 'q'; did you mean 'y'?}}
auto valid_ok = regex!(R"((?<a>x)\k<a>)");

#elif defined(CASE_VALID)

auto first_date() {
  return regex!(R"((?<year>\d{4})-(?<month>\d{2})-(?<day>\d{2}))").match("2026-12-13");
}
#define ID(x) (x)
auto wrapped() { return ID(regex!(R"((?<n>\d+))")).search("a1"); }

#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = regex!(R"((?<y>a)(?<y>b))");

#elif defined(CASE_COMPLETE)

void members() {
  auto m = regex!(R"((?<year>\d{4})-(?<month>\d{2})-(?<day>\d{2}))").match("2026-12-13");
  m->
}

#elif defined(CASE_COMPLETE_STRING)

auto in_string = regex!(R"((?<year>\d{4})-(?<mo)");

#elif defined(CASE_COMPLETE_PLAIN)

auto in_plain = regex!("(?<year>\\d{4})-(?<mo");

#endif

// Where the diagnostics are: every one at the string token (the compiler gives
// no position inside a string literal), the empty invocation at the invocation.
// WHERE: regex.cpp:26:26: error: unbalanced '(' in pattern
// WHERE: regex.cpp:27:23: error: nothing to repeat before '*'
// WHERE: regex.cpp:28:30: error: unknown escape '\q'
// WHERE: regex.cpp:29:25: error: duplicate group name 'y'
// WHERE: regex.cpp:30:24: error: unknown group name 'yeer'; did you mean 'year'?
// WHERE: regex.cpp:31:20: error: expression macro 'regex' reported an error

// The one fix-it replaces the whole string with the corrected pattern (the raw
// string stays raw), and no other error has one (the check covers the whole
// output: any other fix-it line fails it).
// FIXIT: regex.cpp:30:24: error: unknown group name 'yeer'; did you mean 'year'?
// FIXIT: fix-it:"{{.*}}regex.cpp":{30:24-30:47}:"R\"((?<year>a)\\k<year>)\""

// The same for an ordinary string (spelled again, with its escapes) and for
// two errors in one pattern: the fix-it, with every correction in it, is on the
// first error that has one.
// FIXMORE: regex.cpp:66:30: error: unknown group name 'yeer'; did you mean 'year'?
// FIXMORE: fix-it:"{{.*}}regex.cpp":{66:30-66:51}:"\"(?<year>a)\\\\k<year>\""
// FIXMORE: regex.cpp:67:26: error: duplicate group name 'y'
// FIXMORE: regex.cpp:67:26: error: unknown group name 'q'; did you mean 'y'?
// FIXMORE: fix-it:"{{.*}}regex.cpp":{67:26-67:50}:"R\"((?<y>a)(?<y>b)\\k<y>)\""

// The pattern string is a regexp (26), the only token with a role; nothing
// else is given one (--implicit-check-not).
// ROLE: regex.cpp:73:17: remark: macro role kind=26 modifiers=0
// ROLE: regex.cpp:76:35: remark: macro role kind=26 modifiers=0

// The expansion of the first function's regex!: a do expression declaring the
// result struct (whole, then a member per named group, in pattern order) and
// the matcher struct (one member function per node that needs one, and the
// result, match and search functions), and giving the matcher.
// AST: FunctionDecl {{.*}} first_date '::std::optional<regex_result> ()'
// AST: CXXMacroInvocationExpr {{.*}} 'regex_matcher'
// AST: DoExpr {{.*}} 'regex_matcher'
// AST: CXXRecordDecl {{.*}} struct regex_result definition
// AST: FieldDecl {{.*}} whole '::std::string_view'
// AST: FieldDecl {{.*}} year '::std::string_view'
// AST: FieldDecl {{.*}} month '::std::string_view'
// AST: FieldDecl {{.*}} day '::std::string_view'
// AST: CXXRecordDecl {{.*}} struct regex_matcher definition
// AST: CXXMethodDecl {{.*}} match '::std::optional<regex_result> (::std::string_view) const'
// AST: CXXMethodDecl {{.*}} search '::std::optional<regex_result> (::std::string_view) const'
// AST: DoReturnStmt
// AST: InitListExpr {{.*}} 'regex_matcher'

// The macro reports an error: the pattern's role is still reported, after the
// error.
// FAILROLE: regex.cpp:81:22: error: duplicate group name 'y'
// FAILROLE: regex.cpp:81:22: remark: macro role kind=26 modifiers=0 expansion=

// Completing after `m->` on the result: ordinary C++ completion of the
// generated struct lists whole and the three groups; the macro offers no
// candidate of its own and reports no error (the NOT lines come before the
// COMPLETION lines: the diagnostics print before them, so a NOT after them
// would scan nothing).
// MEMBER-NOT: macro completion
// MEMBER-NOT: reported an error
// MEMBER-NOT: error:
// MEMBER: COMPLETION: day : [#::std::string_view#]day
// MEMBER: COMPLETION: month : [#::std::string_view#]month
// MEMBER: COMPLETION: whole : [#::std::string_view#]whole
// MEMBER: COMPLETION: year : [#::std::string_view#]year

// Completing inside the string: no candidate (the compiler does not complete in
// a string literal, and the literal is cut short at the cursor: K7), and no
// error for the unfinished pattern, raw or ordinary.
// STRING-NOT: macro completion
// STRING-NOT: error:
// STRING-NOT: COMPLETION:
// PLAIN-NOT: macro completion
// PLAIN-NOT: error:
// PLAIN-NOT: COMPLETION:
