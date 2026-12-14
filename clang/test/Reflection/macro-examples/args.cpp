// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -Wmacro-located-diagnostics -ferror-limit=0 -DCASE_DIAG -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -Wmacro-located-diagnostics -ferror-limit=0 -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not="fix-it:"
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -Wmacro-located-diagnostics -ferror-limit=0 -DCASE_DIAG %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not="remark: macro role"
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=cli::options %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -DCASE_COMPLETE -Rmacro-role -Xclang -code-completion-at=%s:108:17 -o - %s 2>&1 | FileCheck %s --check-prefix=COMPLETE --implicit-check-not="error:" --implicit-check-not="remark: macro completion"
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -DCASE_COMPLETE_NOHELP -Rmacro-role -Xclang -code-completion-at=%s:116:20 -o - %s 2>&1 | FileCheck %s --check-prefix=NOHELP --implicit-check-not="error:" --implicit-check-not="remark: macro completion"
// RUN: %python %S/Inputs/gen_large.py args 50 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -I %S/Inputs/lyra-stub -fsyntax-only -Wall -Wextra -Werror %t.cpp

// args! (cxx26/examples/macros/include/args.h): diagnostics and their
// fix-its, token roles, the shape of the expansion, completion, and a large
// input. (The run cases are cxx26/examples/macros/test/args_test.cpp, with
// the real Lyra; here a declarations-only stub of it is enough.)

#include <lyra/lyra.hpp>
#include <args.h>
#include <string>
#include <map>
#include <type_traits>
#include <vector>

#if defined(CASE_DIAG)

// A flag given twice, short or long (the same flag in one entry too), with a
// note at the first use; a dashed flag's note is at its first word.
args!(dup_short { -v --verbose "a"; -v --version "b"; }); // expected-error {{duplicate flag '-v'}} expected-note {{first used here}}
args!(dup_long { --count <N: int> "a"; --count <M: long> "b"; }); // expected-error {{duplicate flag '--count'}} expected-note {{first used here}}
args!(dup_dashed { --dry-run "a"; --dry-run "b"; }); // expected-error {{duplicate flag '--dry-run'}} expected-note {{first used here}}
args!(dup_same_entry { --all -a --all "a"; }); // expected-error {{duplicate flag '--all'}} expected-note {{first used here}}

// A flag with no long name has no member.
args!(no_long { -q "quiet"; }); // expected-error {{flag '-q' needs a long name to name its member}}

// A missing help string, with the fix that inserts one: after the '>' of a
// value, after the name of a switch, after a default.
args!(no_help { --x <N: int>; }); // expected-error {{expected a help string}}
args!(no_help_switch { --y; }); // expected-error {{expected a help string}}
args!(no_help_default { --z <N: int> = 3; }); // expected-error {{expected a help string}}

// The type and the default are the user's C++.
args!(unknown_type { --n <N: nosuchtype> "a"; }); // expected-error {{unknown type name 'nosuchtype'}}
args!(bad_default { --n <N: int> = "x" "a"; }); // expected-error {{cannot initialize a member subobject of type 'int' with an lvalue of type 'const char[2]'}}

// A malformed entry.
args!(no_colon { --n <N int> "a"; }); // expected-error {{expected ':' after the name}}
args!(unclosed { --n <N: int "a"; }); // expected-error {{expected '>' to close the type}}
args!(extra { --n <N: int> "a" "b"; }); // expected-error {{unexpected tokens after the help string}}
args!(not_help { --n <N: int> 7; }); // expected-error {{expected a help string}}
args!(no_value { --n <N: int> = "a"; }); // expected-error {{expected a help string}} expected-error {{cannot initialize a member subobject of type 'int' with an lvalue of type 'const char[2]'}}
args!(switch_default { --n = 3 "a"; }); // expected-error {{a switch has no value to give a default}}
args!(bare { "a"; }); // expected-error {{expected a flag or '<name: type>'}}
args!(no_type { --n <N: > "a"; }); // expected-error {{expected a type after ':'}}
args!(lonely_dash { - "a"; }); // expected-error {{expected a flag name after '-'}}
args!(no_name_open { --n < : int> "a"; }); // expected-error {{expected a name after '<'}}
args!(unbalanced { --n <N: int>> "a"; }); // expected-error {{unbalanced '>' in the type}}
args!(empty_entry { ; }); // expected-error {{expected an option}}
args!({ -v --verbose "a"; }); // expected-error {{args! expects a name and a braced list of options}}
args!(); // expected-error {{expression macro 'args' reported an error}} expected-note@*:* {{constexpr message with tag 'args': args! expects a name and a braced list of options}} expected-note@*:* 2 {{in call to}}
args!(no_brace); // expected-error {{args! expects a name and a braced list of options}}
args!(trailing { -v --verbose "a"; } extra); // expected-error {{unexpected tokens after '}'}}

#elif defined(CASE_VALID)

args!(cli {
  -v --verbose             "Print more output";
  -n --count <N: int> = 3  "How many times";
  --dry-run                "Do nothing";
  <input: std::string>     "Input file";
});

// The members are the namespace's own, of the types the entries give.
cli::options o;
static_assert(std::is_same_v<decltype(o.verbose), bool>);
static_assert(std::is_same_v<decltype(o.count), int>);
static_assert(std::is_same_v<decltype(o.dry_run), bool>);
static_assert(std::is_same_v<decltype(o.input), std::string>);
cli::options parsed = cli::parse(0, nullptr);
std::string usage = cli::help();

// A '>=' joins the end of the type with the '='; a nested type ends at '>>'.
args!(joined {
  --level <L: int>= 3 "a";
  --items <v: std::vector<int>> "b";
  --names <n: std::vector<std::string>>= {} "c";
  --map <m: std::map<int, std::vector<int>>> "d";
  --utf-8 <E: int> "A number is a word of a flag's name";
  --level-2-up "so is a number in the middle";
});
static_assert(std::is_same_v<decltype(joined::options::utf_8), int>);
static_assert(std::is_same_v<decltype(joined::options::level_2_up), bool>);
static_assert(std::is_same_v<decltype(joined::options::items), std::vector<int>>);
static_assert(std::is_same_v<decltype(joined::options::names), std::vector<std::string>>);
static_assert(std::is_same_v<decltype(joined::options::map), std::map<int, std::vector<int>>>);

args!(none {});
static_assert(std::is_empty_v<none::options>);

#elif defined(CASE_FAIL)

// The macro reports an error.
args!(dup { -v --verbose "a"; -v --version "b"; });

#elif defined(CASE_COMPLETE)

args!(cli {
  --count <N: in> "How many times";
});

#elif defined(CASE_COMPLETE_NOHELP)

// Nothing is reported for the missing help string, nor for the unfinished
// type; the entry's member is still declared, so the type is completed.
args!(nohelp {
  -n --count <N: in
});

#endif

#if defined(CASE_DIAG)

// An invocation that reports an error recovers what it would define from its
// entries: the code after it sees options, parse and help, and nothing more is
// reported. A duplicate flag keeps its first occurrence (the entry it is
// repeated in keeps its other flags, or is left out with no long flag left);
// an entry with no help string has an empty one; a malformed entry is left out.
// An entry whose default or type names the member of an entry left out is left
// out too, and so on along a chain (a value is never guessed); an entry that
// names none is recovered.
args!(chain { --a = 1 "x"; --b <M: int> = a + 1 "y"; --c <C: decltype(b)> "z"; --d <D: int> = 4 "w"; }); // expected-error {{a switch has no value to give a default}}
static_assert(std::is_same_v<decltype(chain::options{}.d), int>);
static_assert(sizeof(chain::options) == sizeof(int));
args!(positional { <count: > "x"; --n <N: int> = count "y"; --m "z"; }); // expected-error {{expected a type after ':'}}
static_assert(sizeof(positional::options) == sizeof(bool));
void use_recovered() {
  dup_short::options o = dup_short::parse(0, nullptr);
  (void)o.verbose;
  (void)o.version;
  std::string usage = dup_short::help();
  (void)dup_same_entry::options{}.all;
  static_assert(std::is_same_v<decltype(dup_long::options{}.count), int>);
  static_assert(sizeof(dup_dashed::options) == sizeof(bool));
  (void)no_help::options{}.x;
  static_assert(std::is_empty_v<bare::options>);
  (void)trailing::options{}.verbose;
}

#endif

// Where each is reported: at the token at fault. (The C++ errors of the type
// and the default are at the user's own tokens in the injected code.)
// WHERE: args.cpp:28:38: error: duplicate flag '-v'
// WHERE: args.cpp:28:20: note: first used here
// WHERE: args.cpp:29:42: error: duplicate flag '--count'
// WHERE: args.cpp:29:20: note: first used here
// WHERE: args.cpp:30:37: error: duplicate flag '--dry-run'
// WHERE: args.cpp:30:22: note: first used here
// WHERE: args.cpp:31:35: error: duplicate flag '--all'
// WHERE: args.cpp:31:26: note: first used here
// WHERE: args.cpp:34:18: error: flag '-q' needs a long name to name its member
// WHERE: args.cpp:38:29: error: expected a help string
// WHERE: args.cpp:39:27: error: expected a help string
// WHERE: args.cpp:40:41: error: expected a help string
// WHERE: args.cpp:43:30: error: unknown type name 'nosuchtype'
// WHERE: args.cpp:44:36: error: cannot initialize a member subobject of type 'int' with an lvalue of type 'const char[2]'
// WHERE: args.cpp:47:23: error: expected ':' after the name
// WHERE: args.cpp:48:26: error: expected '>' to close the type
// WHERE: args.cpp:49:32: error: unexpected tokens after the help string
// WHERE: args.cpp:50:31: error: expected a help string
// WHERE: args.cpp:51:36: error: expected a help string
// (The recovery declares the member with the default the entry gives, "a":
// the error the entry has once its help string is inserted.)
// WHERE: args.cpp:51:33: error: cannot initialize a member subobject of type 'int' with an lvalue of type 'const char[2]'
// WHERE: args.cpp:52:28: error: a switch has no value to give a default
// WHERE: args.cpp:53:14: error: expected a flag or '<name: type>'
// WHERE: args.cpp:54:25: error: expected a type after ':'
// WHERE: args.cpp:55:21: error: expected a flag name after '-'
// WHERE: args.cpp:56:26: error: expected a name after '<'
// WHERE: args.cpp:57:31: error: unbalanced '>' in the type
// WHERE: args.cpp:58:21: error: expected an option
// WHERE: args.cpp:59:7: error: args! expects a name and a braced list of options
// WHERE: args.cpp:60:6: error: expression macro 'args' reported an error
// WHERE: args.cpp:61:7: error: args! expects a name and a braced list of options
// WHERE: args.cpp:62:38: error: unexpected tokens after '}'

// The fix-its, and no other (--implicit-check-not): a help string inserted
// after the last token of the entry, the ':' after a name, the missing '>'.
// FIXIT: args.cpp:38:29: error: expected a help string
// FIXIT: fix-it:"{{.*}}args.cpp":{38:29-38:29}:" \"\""
// FIXIT: args.cpp:39:27: error: expected a help string
// FIXIT: fix-it:"{{.*}}args.cpp":{39:27-39:27}:" \"\""
// FIXIT: args.cpp:40:41: error: expected a help string
// FIXIT: fix-it:"{{.*}}args.cpp":{40:41-40:41}:" \"\""
// FIXIT: args.cpp:47:23: error: expected ':' after the name
// FIXIT: fix-it:"{{.*}}args.cpp":{47:24-47:24}:":"
// FIXIT: args.cpp:48:26: error: expected '>' to close the type
// FIXIT: fix-it:"{{.*}}args.cpp":{48:29-48:29}:">"
// FIXIT: args.cpp:51:36: error: expected a help string
// FIXIT: fix-it:"{{.*}}args.cpp":{51:36-51:36}:" \"\""

// Each flag is a field (6) over all its tokens: the '-' or '--' and the name
// together ('--dry-run' is four tokens), so a role is reported at each; the
// help strings, the values and the positional name get none
// (--implicit-check-not).
// ROLE: args.cpp:67:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:67:4: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:67:6: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:67:8: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:68:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:68:4: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:68:6: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:68:8: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:69:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:69:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:69:8: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:69:9: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:84:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:84:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:85:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:85:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:86:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:86:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:87:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:87:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:88:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:88:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:88:8: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:88:9: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:89:3: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:89:5: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:89:10: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:89:11: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:89:12: remark: macro role kind=6 modifiers=0
// ROLE: args.cpp:89:13: remark: macro role kind=6 modifiers=0

// The expansion (a declaration macro's invocation is a ConstevalBlockDecl; its
// expansion is the declarations that follow): one member for each entry, of
// the entry's type. A one-word name is declared at the user's own token
// (verbose, count, and the positional input); a dashed one is a made name, at
// the macro's header.
// AST: FieldDecl {{.*}}args.cpp:67:8 referenced verbose 'bool'
// AST: FieldDecl {{.*}}args.cpp:68:18, col:25> col:8 referenced count 'int'
// AST: FieldDecl {{.*}}args.h:{{[0-9]+:[0-9]+}}, col:{{[0-9]+}}> line:{{[0-9]+:[0-9]+}} referenced dry_run 'bool'
// AST: FieldDecl {{.*}}args.cpp:70:4 referenced input 'std::string'

// The macro reports an error: the roles set before it are still reported, after
// the error. (The declarations come from its recovery, which sets no role.)
// FAILROLE: args.cpp:103:32: error: duplicate flag '-v'
// FAILROLE: args.cpp:103:13: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:14: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:16: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:18: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:31: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:32: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:34: remark: macro role kind=6 modifiers=0 expansion=
// FAILROLE: args.cpp:103:36: remark: macro role kind=6 modifiers=0 expansion=

// Completing the type: the compiler's own candidates, such as 'int'; the
// macro offers none and reports no error (--implicit-check-not).
// COMPLETE: COMPLETION: int{{$}}

// The same with the help string and the '>' not written yet.
// NOHELP: COMPLETION: int{{$}}
