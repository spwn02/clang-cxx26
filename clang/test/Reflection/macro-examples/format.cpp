// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=greeting %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_ARG -Rmacro-role -Xclang -code-completion-at=%s:80:33 %s -o - 2>&1 | FileCheck %s --check-prefix=ARG
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_STRING -Rmacro-role -Xclang -code-completion-at=%s:84:31 %s -o - 2>&1 | FileCheck %s --check-prefix=STRING --allow-empty
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_NAMED -Rmacro-role -Xclang -code-completion-at=%s:88:42 %s -o - 2>&1 | FileCheck %s --check-prefix=NAMED
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_FALLBACK -Rmacro-role -Xclang -code-completion-at=%s:92:39 %s -o - 2>&1 | FileCheck %s --check-prefix=FALLBACK
// RUN: %python %S/Inputs/gen_large.py format 100 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// format! and println! (cxx26/examples/macros/include/format.h): diagnostics
// and their fix-its, token roles, the shape of the expansion, completion in
// an argument and in the string, and a large input.

#include <format.h>

#include <string>

std::string name = "Ann";
int count = 3;
int a = 1, b = 2;

#if defined(CASE_DIAG)

auto open_brace = format!("a { b"); // expected-error {{unmatched '{' in format string}}
auto close_brace = format!("a } b"); // expected-error {{unmatched '}' in format string}}
auto bad_name = format!("{1x}"); // expected-error {{invalid argument name '1x' in format string}}
auto out_of_range = format!("{2}", a, b); // expected-error {{positional argument {2} is out of range (2 arguments given)}}
auto unused_named = format!("{a}", a = 1, b = 2); // expected-warning {{named argument 'b' is never used}}
auto unused_positional = format!("x", 1); // expected-warning {{positional argument is never used}}
auto not_a_string = format!(name); // expected-error {{format! expects a string literal first}}
auto raw_open = format!(R"(a { b)"); // expected-error {{unmatched '{' in format string}}
auto escaped_close = format!("tab\t} b"); // expected-error {{unmatched '}' in format string}}
auto empty = format!(); // expected-error {{expression macro 'format' reported an error}} expected-note@*:* {{constexpr message with tag 'format': format! expects a format string}} expected-note@*:* 2 {{in call to}}

#elif defined(CASE_DIAG_MORE)

auto both = format!("} {"); // expected-error {{unmatched '}' in format string}} expected-error {{unmatched '{' in format string}}
auto name_and_brace = format!("{a b} }", 1); // expected-error {{invalid argument name 'a b' in format string}} expected-error {{unmatched '}' in format string}}
auto unmatched_no_unused = format!("{", 1); // expected-error {{unmatched '{' in format string}}
auto auto_out = format!("{} {}", 1); // expected-error {{positional argument {1} is out of range (1 arguments given)}}
auto none_given = format!("{}"); // expected-error {{positional argument {0} is out of range (0 arguments given)}}
auto nested_out = format!("{:{}}", 1); // expected-error {{positional argument {1} is out of range (1 arguments given)}}
auto nested_open = format!("{0:{", 1); // expected-error {{unmatched '{' in format string}}
auto dup_named = format!("{a}", a = 1, a = 2); // expected-error {{named argument 'a' is given twice}}
auto member_of_named = format!("{u.v}", u = 1); // expected-error {{'u.v' selects a member of the named argument 'u'; write the member in the argument}}
auto bad_path = format!("{a..b}"); // expected-error {{invalid argument name 'a..b' in format string}}
auto bad_space = format!("{a b}"); // expected-error {{invalid argument name 'a b' in format string}}
auto bad_index = format!("{99999999999999}", 1); // expected-error {{invalid argument name '99999999999999' in format string}}
auto missing_value = format!("{a}", a =); // expected-error {{expected an expression after '='}}
auto missing_arg = format!("{}", 1, , 2); // expected-error {{expected an argument before ','}}
auto prefixed = format!(u8"{}", 1); // expected-error {{format! expects a string literal first}}
auto comma_first = format!(, 1); // expected-error {{format! expects a string literal first}}
auto only_string_and_arg = format!("x" 1); // expected-error {{format! expects a string literal first}}
auto unused_many = format!("{}", 1, 2, x = 3); // expected-warning {{positional argument is never used}} expected-warning {{named argument 'x' is never used}}
auto trailing_comma_ok = format!("{}", 1,);
auto brace_pair_ok = format!("{{}} {{{a}}}");

#elif defined(CASE_VALID)

std::string greeting() {
  return format!("Hello {name}, you owe {count:>{w}} items", w = 5);
}
std::string positional() { return format!("{0} + {0} = {1}", a, 2 * b); }
#define ID(x) (x)
std::string wrapped() { return ID(format!("{n}", n = 1)); }
void printed() { println!("{name} has {count} new {kind}", kind = "mails"); }

#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = format!("a { b", n = 1);

#elif defined(CASE_COMPLETE_ARG)

auto in_arg = format!("{} ", cou);

#elif defined(CASE_COMPLETE_STRING)

auto in_string = format!("{cou} {n}", n = count);

#elif defined(CASE_COMPLETE_NAMED)

auto in_named = format!("{n} {}", n = cou, a);

#elif defined(CASE_COMPLETE_FALLBACK)

auto unfinished = format!("{} {}", cou);

#endif

// Where the diagnostics are: an error about the string at the string token; a
// warning about an argument at the argument (its first token), with the range
// of its fix-it.
// WHERE: format.cpp:29:27: error: unmatched '{' in format string
// WHERE: format.cpp:31:25: error: invalid argument name '1x' in format string
// WHERE: format.cpp:32:29: error: positional argument {2} is out of range (2 arguments given)
// WHERE: format.cpp:33:43: warning: named argument 'b' is never used
// WHERE: format.cpp:34:39: warning: positional argument is never used
// WHERE: format.cpp:35:29: error: format! expects a string literal first

// The fix-its: an unmatched brace doubles it (the whole string is replaced,
// keeping a raw string raw and the escapes of an ordinary one); an unused
// argument is removed with the comma before it. The other errors have none.
// FIXIT: format.cpp:29:27: error: unmatched '{' in format string
// FIXIT: fix-it:"{{.*}}format.cpp":{29:27-29:34}:"\"a {{[{][{]}} b\""
// FIXIT: format.cpp:30:28: error: unmatched '}' in format string
// FIXIT: fix-it:"{{.*}}format.cpp":{30:28-30:35}:"\"a }} b\""
// FIXIT-NOT: fix-it:
// FIXIT: format.cpp:31:25: error: invalid argument name '1x' in format string
// FIXIT-NOT: fix-it:
// FIXIT: format.cpp:32:29: error: positional argument {2} is out of range (2 arguments given)
// FIXIT-NOT: fix-it:
// FIXIT: format.cpp:33:43: warning: named argument 'b' is never used
// FIXIT: fix-it:"{{.*}}format.cpp":{33:41-33:48}:""
// FIXIT: format.cpp:34:39: warning: positional argument is never used
// FIXIT: fix-it:"{{.*}}format.cpp":{34:37-34:40}:""
// FIXIT-NOT: fix-it:
// FIXIT: format.cpp:35:29: error: format! expects a string literal first
// FIXIT-NOT: fix-it:
// FIXIT: format.cpp:36:25: error: unmatched '{' in format string
// FIXIT: fix-it:"{{.*}}format.cpp":{36:25-36:35}:"R\"(a {{[{][{]}} b)\""
// FIXIT: format.cpp:37:30: error: unmatched '}' in format string
// FIXIT: fix-it:"{{.*}}format.cpp":{37:30-37:40}:"\"tab\\t}} b\""
// FIXIT-NOT: fix-it:

// A named argument's name is a parameter (2), as a declaration (modifier 1),
// whether the invocation is in a function, in a preprocessor macro argument,
// or println!.
// ROLE: format.cpp:66:62: remark: macro role kind=2 modifiers=1
// ROLE: format.cpp:70:50: remark: macro role kind=2 modifiers=1
// ROLE: format.cpp:71:60: remark: macro role kind=2 modifiers=1

// The expansion of the first function's format!: one call of std::format
// with the rewritten string (w is argument 0, name 1, count 2, the nested {w}
// in the spec renumbered), then each argument once, in parentheses, at the
// user's tokens.
// AST: CXXMacroInvocationExpr {{.*}} 'string':'std::string'
// AST: CallExpr {{.*}} 'string':'std::string'
// AST: DeclRefExpr {{.*}} 'format'
// AST: NestedNameSpecifier Namespace {{.*}} 'std'
// AST: StringLiteral {{.*}} "Hello {1}, you owe {2:>{0}} items"
// AST: IntegerLiteral {{.*}}format.cpp:66:66> 'int' 5
// AST: DeclRefExpr {{.*}} 'std::string' lvalue Var {{.*}} 'name'
// AST: DeclRefExpr {{.*}} 'int' lvalue Var {{.*}} 'count'

// The macro reports an error: the role it had set on the named argument is
// still reported, after the error.
// FAILROLE: format.cpp:76:23: error: unmatched '{' in format string
// FAILROLE: format.cpp:76:32: remark: macro role kind=2 modifiers=1 expansion=

// Completing in an argument: the user's tokens are injected, so ordinary C++
// completion offers the variable; the macro offers no candidate of its own,
// and the unfinished input is no error (the NOT lines come before the
// COMPLETION line: the diagnostics print before it, so a NOT after it would
// scan nothing).
// ARG-NOT: macro completion
// ARG-NOT: reported an error
// ARG-NOT: error:
// ARG: COMPLETION: count : [#int#]count

// Completing in the string: no candidates (the compiler does not complete in
// a string literal, and does not run the macro for it: K7), and nothing of
// the output is an error or a completion.
// STRING-NOT: macro completion
// STRING-NOT: error:
// STRING-NOT: COMPLETION:

// Completing in an argument of an input that would be an error when finished
// (two placeholders, one argument): the macro reports nothing and still
// injects the argument.
// FALLBACK-NOT: macro completion
// FALLBACK-NOT: reported an error
// FALLBACK-NOT: error:
// FALLBACK: COMPLETION: count : [#int#]count

// Completing in the expression of a named argument, with an argument after it.
// NAMED-NOT: macro completion
// NAMED-NOT: reported an error
// NAMED-NOT: error:
// NAMED: COMPLETION: count : [#int#]count
