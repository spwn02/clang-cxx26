// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not="fix-it:"
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not="remark: macro role"
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=calc::factor %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_LEADING -Rmacro-role -Xclang -code-completion-at=%s:66:14 -o - %s 2>&1 | FileCheck %s --check-prefix=LEADING --implicit-check-not="label=expr" --implicit-check-not="error:"
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_LATER -Rmacro-role -Xclang -code-completion-at=%s:74:28 -o - %s 2>&1 | FileCheck %s --check-prefix=LATER --implicit-check-not="error:"
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_NULLABLE -Rmacro-role -Xclang -code-completion-at=%s:78:35 -o - %s 2>&1 | FileCheck %s --check-prefix=NULLABLE --implicit-check-not="label=start" --implicit-check-not="error:"
// RUN: %python %S/Inputs/gen_large.py grammar 60 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// grammar! (cxx26/examples/macros/include/grammar.h): diagnostics and their
// fix-its, token roles, the shape of the expansion, completion, and a large
// input.

#include <grammar.h>

#if defined(CASE_DIAG)

// An undefined rule, with the nearest rule as the fix; and one with none near.
grammar!(undefined { expr = trem; term = "x"; }); // expected-error {{undefined rule 'trem'; did you mean 'term'?}}
grammar!(far { expr = qqqqqq; }); // expected-error {{undefined rule 'qqqqqq'}}
grammar!(twice { a = "x"; a = "y"; }); // expected-error {{duplicate rule 'a'}} expected-note {{first defined here}}
grammar!(mutual { a = b "x"; b = a "y"; }); // expected-error {{left recursion: 'a' can reach itself without consuming input}} expected-note {{through 'b'}}
grammar!(unused_rule { s = "x"; unused = "y"; }); // expected-warning {{rule 'unused' is never used}}
grammar!(no_equals { a "x"; }); // expected-error {{expected '=' after rule name}}
grammar!(no_rules {}); // expected-error {{grammar! needs at least one rule}}
grammar!(); // expected-error {{expression macro 'grammar' reported an error}} expected-note@*:* {{constexpr message with tag 'grammar': grammar! expects a name and a braced list of rules}} expected-note@*:* 2 {{in call to}}

// Left recursion: a rule that refers to itself; through a part that may be
// empty; through two rules (one note for each, the cycle reported once).
grammar!(direct { a = a "x"; }); // expected-error {{left recursion: 'a' can reach itself without consuming input}}
grammar!(hidden { a = b? c; b = "x"?; c = a "y"; }); // expected-error {{left recursion: 'a' can reach itself without consuming input}} expected-note {{through 'c'}}
grammar!(ring { a = b "x"; b = c "y"; c = a "z"; }); // expected-error {{left recursion: 'a' can reach itself without consuming input}} expected-note {{through 'b'}} expected-note {{through 'c'}}
// Recursion after input is consumed is not left recursion, and every rule
// here is used.
grammar!(consumed { a = "(" a ")" / b; b = "x" a?; });

// A malformed rule.
grammar!(no_body { a = ; }); // expected-error {{expected a rule body}}
grammar!(bad_class { a = ["x"]; }); // expected-error {{expected a character literal}}
grammar!(empty_group { a = ( ) "x"; }); // expected-error {{expected a rule name, a string, a character class or '('}}

#elif defined(CASE_VALID)

grammar!(calc {
  expr   = term (("+" / "-") term)*;
  term   = factor (("*" / "/") factor)*;
  factor = number / "(" expr ")";
  number = ['0'-'9']+;
});

// The rule structs and the parse functions are the namespace's own.
calc::term sum;
auto parsed = calc::parse_expr("1+2");

#elif defined(CASE_FAIL)
// The macro reports an error: after it read the rule bodies (an undefined
// rule), and before (a duplicate rule, found while the rules are sliced).
grammar!(undefined { expr = trem; term = "x"; });
grammar!(dup { expr = "x" ['a'-'z']; expr = "y"; });
#elif defined(CASE_COMPLETE_LEADING)

grammar!(calc {
  expr   = te;
  term   = factor (("*" / "/") factor)*;
  factor = number / "(" expr ")";
  number = ['0'-'9']+;
});

#elif defined(CASE_COMPLETE_LATER)

grammar!(later { a = "x" te; b = "y"; });

#elif defined(CASE_COMPLETE_NULLABLE)

grammar!(nullable { start = mid te; mid = "x"?; other = "y"; });

#endif

#if defined(CASE_DIAG)

// An invocation that reports an error recovers what it would define from the
// rules defined in it: a struct and a parse function for each, a use of an
// undefined rule a std::monostate member. The code after it sees them, and
// nothing more is reported.
grammar!(calc { expr = trem; term = "x"; }); // expected-error {{undefined rule 'trem'; did you mean 'term'?}}
calc::term t;
auto r = calc::parse_term("x");
static_assert(std::is_same_v<decltype(r), std::optional<calc::term>>);
static_assert(std::is_same_v<decltype(calc::expr::value), std::monostate>);
grammar!(seq { s = "a" missing "b"; }); // expected-error {{undefined rule 'missing'}}
static_assert(std::is_same_v<decltype(seq::s::value), std::tuple<std::string_view, std::monostate, std::string_view>>);
// A duplicate rule keeps its first definition (its expression is still read).
grammar!(kept { a = "x" "y"; a = "z"; }); // expected-error {{duplicate rule 'a'}} expected-note {{first defined here}}
static_assert(std::is_same_v<decltype(kept::a::value), std::tuple<std::string_view, std::string_view>>);
// A rule whose expression does not parse has a std::monostate value. Left
// recursion is no error of the C++ code: the rules are as for a valid grammar.
static_assert(std::is_same_v<decltype(bad_class::a::value), std::monostate>);
static_assert(std::is_same_v<decltype(ring::c::value), std::tuple<std::unique_ptr<ring::a>, std::string_view>>);

#endif

// Where each is reported: at the token at fault.
// WHERE: grammar.cpp:22:29: error: undefined rule 'trem'; did you mean 'term'?
// WHERE: grammar.cpp:23:23: error: undefined rule 'qqqqqq'
// WHERE: grammar.cpp:24:27: error: duplicate rule 'a'
// WHERE: grammar.cpp:24:18: note: first defined here
// The use of 'a' in 'b', and 'b' where it is defined.
// WHERE: grammar.cpp:25:34: error: left recursion: 'a' can reach itself without consuming input
// WHERE: grammar.cpp:25:30: note: through 'b'
// WHERE: grammar.cpp:26:33: warning: rule 'unused' is never used
// WHERE: grammar.cpp:27:22: error: expected '=' after rule name
// WHERE: grammar.cpp:28:10: error: grammar! needs at least one rule
// WHERE: grammar.cpp:29:9: error: expression macro 'grammar' reported an error
// WHERE: grammar.cpp:33:23: error: left recursion: 'a' can reach itself without consuming input
// WHERE: grammar.cpp:34:43: error: left recursion: 'a' can reach itself without consuming input
// WHERE: grammar.cpp:34:39: note: through 'c'
// WHERE: grammar.cpp:35:43: error: left recursion: 'a' can reach itself without consuming input
// WHERE: grammar.cpp:35:28: note: through 'b'
// WHERE: grammar.cpp:35:39: note: through 'c'
// WHERE: grammar.cpp:41:22: error: expected a rule body
// WHERE: grammar.cpp:42:27: error: expected a character literal
// WHERE: grammar.cpp:43:30: error: expected a rule name, a string, a character class or '('

// The fix-its, and no other (--implicit-check-not): replace the undefined rule
// with the nearest one; insert " =" after the rule name.
// FIXIT: grammar.cpp:22:29: error: undefined rule 'trem'; did you mean 'term'?
// FIXIT: fix-it:"{{.*}}grammar.cpp":{22:29-22:33}:"term"
// FIXIT: grammar.cpp:27:22: error: expected '=' after rule name
// FIXIT: fix-it:"{{.*}}grammar.cpp":{27:23-27:23}:" ="
// FIXIT: grammar.cpp:88:24: error: undefined rule 'trem'; did you mean 'term'?
// FIXIT: fix-it:"{{.*}}grammar.cpp":{88:24-88:28}:"term"

// Each rule name is a class (8) at its definition, a declaration (1); each
// "literal" is a string (23), and each character class a regexp (26), one role
// on each of its tokens from '[' through ']'; nothing else is given a role
// (--implicit-check-not).
// ROLE: grammar.cpp:48:3: remark: macro role kind=8 modifiers=1
// ROLE: grammar.cpp:49:3: remark: macro role kind=8 modifiers=1
// ROLE: grammar.cpp:50:3: remark: macro role kind=8 modifiers=1
// ROLE: grammar.cpp:51:3: remark: macro role kind=8 modifiers=1
// ROLE: grammar.cpp:48:19: remark: macro role kind=23 modifiers=0
// ROLE: grammar.cpp:48:25: remark: macro role kind=23 modifiers=0
// ROLE: grammar.cpp:49:21: remark: macro role kind=23 modifiers=0
// ROLE: grammar.cpp:49:27: remark: macro role kind=23 modifiers=0
// ROLE: grammar.cpp:50:21: remark: macro role kind=23 modifiers=0
// ROLE: grammar.cpp:50:30: remark: macro role kind=23 modifiers=0
// ROLE: grammar.cpp:51:12: remark: macro role kind=26 modifiers=0
// ROLE: grammar.cpp:51:13: remark: macro role kind=26 modifiers=0
// ROLE: grammar.cpp:51:16: remark: macro role kind=26 modifiers=0
// ROLE: grammar.cpp:51:17: remark: macro role kind=26 modifiers=0
// ROLE: grammar.cpp:51:20: remark: macro role kind=26 modifiers=0

// The expansion (a declaration macro's invocation is a ConstevalBlockDecl; its
// expansion is the declarations that follow): the rule struct, declared
// before and defined at the user's rule name, its value
// and text, one member function template for each node of the rule (a choice,
// a literal, a reference, a sequence, a repetition and a class), the rule's
// parse_at, and the parse function as a friend.
// AST: CXXRecordDecl {{.*}}grammar.cpp:50:3> col:3 {{.*}}struct factor
// AST: CXXRecordDecl {{.*}}prev {{.*}}grammar.cpp:50:3 struct factor definition
// AST: FieldDecl {{.*}} value 'std::variant<number, std::tuple<std::string_view, std::unique_ptr<expr>, std::string_view>>'
// AST: FieldDecl {{.*}} text 'std::string_view'
// AST: FunctionTemplateDecl {{.*}} parse_node_0
// AST: FunctionTemplateDecl {{.*}} parse_node_1
// AST: FunctionTemplateDecl {{.*}} parse_node_2
// AST: FunctionTemplateDecl {{.*}} parse_node_3
// AST: FunctionTemplateDecl {{.*}} parse_node_4
// AST: FunctionTemplateDecl {{.*}} parse_node_5
// AST: CXXMethodDecl {{.*}} parse_at 'bool (std::string_view, std::size_t &)'
// AST: FriendDecl

// The macro reports an error: the roles it set are still reported, after the
// error. The declarations come from its recovery, which reads the rule bodies
// read() did not reach (after a duplicate rule), and these set their roles:
// the literal is a string (23) and the class a regexp (26), each token of it.
// FAILROLE: grammar.cpp:61:29: error: undefined rule 'trem'; did you mean 'term'?
// FAILROLE: grammar.cpp:61:22: remark: macro role kind=8 modifiers=1 expansion=
// FAILROLE: grammar.cpp:61:35: remark: macro role kind=8 modifiers=1 expansion=
// FAILROLE: grammar.cpp:61:42: remark: macro role kind=23 modifiers=0 expansion=
// FAILROLE: grammar.cpp:62:38: error: duplicate rule 'expr'
// FAILROLE: grammar.cpp:62:16: remark: macro role kind=8 modifiers=1 expansion=
// FAILROLE: grammar.cpp:62:23: remark: macro role kind=23 modifiers=0 expansion=
// FAILROLE: grammar.cpp:62:27: remark: macro role kind=26 modifiers=0 expansion=
// FAILROLE: grammar.cpp:62:28: remark: macro role kind=26 modifiers=0 expansion=
// FAILROLE: grammar.cpp:62:31: remark: macro role kind=26 modifiers=0 expansion=
// FAILROLE: grammar.cpp:62:32: remark: macro role kind=26 modifiers=0 expansion=
// FAILROLE: grammar.cpp:62:35: remark: macro role kind=26 modifiers=0 expansion=

// Completing 'expr = te': the rules that would not make this use left
// recursive. 'expr' itself is not offered, and the macro reports no error: 'te'
// is no rule yet.
// LEADING: grammar.cpp:66:12: remark: macro completion kind=3 label=term
// LEADING: grammar.cpp:66:12: remark: macro completion kind=3 label=factor
// LEADING: grammar.cpp:66:12: remark: macro completion kind=3 label=number

// Not at the start of the rule's expression, every rule is offered, the rule
// itself too.
// LATER: grammar.cpp:74:26: remark: macro completion kind=3 label=a
// LATER: grammar.cpp:74:26: remark: macro completion kind=3 label=b

// After a part that may be empty the use is still at the start: 'start' would
// be left recursive, 'mid' and 'other' are not.
// NULLABLE: grammar.cpp:78:33: remark: macro completion kind=3 label=mid
// NULLABLE: grammar.cpp:78:33: remark: macro completion kind=3 label=other
