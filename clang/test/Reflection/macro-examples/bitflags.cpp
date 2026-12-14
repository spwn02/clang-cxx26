// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=permissions %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=permissions::read %s 2>&1 | FileCheck %s --check-prefix=CONST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL_MACRO -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILMACRO --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE -Rmacro-role -Xclang -code-completion-at=%s:58:75 %s -o - 2>&1 | FileCheck %s --check-prefix=COMPLETE
// RUN: %python %S/Inputs/gen_large.py bitflags 64 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// bitflags! (cxx26/examples/macros/include/bitflags.h): diagnostics and their
// fix-its, token roles, the shape of the expansion, completion, and a large
// input.

#include <bitflags.h>

#if defined(CASE_DIAG)

bitflags!(fit_big : std::uint8_t { small = 1, big = 1 << 9 }); // expected-error {{flag value does not fit in the underlying type}} expected-note {{expression evaluates to}}
bitflags!(same_value : std::uint8_t { a = 1, b = 1 }); // expected-error {{flag 'b' has the same value as another single-bit flag}} expected-note {{expression evaluates to}}
bitflags!(dup_flag : std::uint8_t { read = 1, read = 2 }); // expected-error {{duplicate flag 'read'}} expected-note {{first declared here}}
bitflags!(no_equals : std::uint8_t { read 1 }); // expected-error {{expected '=' after flag name}}
bitflags!(p { a = 1 }); // expected-error {{expected ':' and an underlying type after the name}}

// More shapes of the same errors.
bitflags!(fit_loose : std::uint8_t { x = 5 | 1 << 9 }); // expected-error {{flag value does not fit in the underlying type}}
bitflags!(no_value : std::uint8_t { x = }); // expected-error {{expected a value after '='}}
bitflags!(no_flag_name : std::uint8_t { 1 = 2 }); // expected-error {{expected a flag name}}
bitflags!(no_brace : std::uint8_t); // expected-error {{expected '{' after the underlying type}}
bitflags!(); // expected-error {{expression macro 'bitflags' reported an error}} expected-note@*:* {{constexpr message with tag 'bitflags': bitflags! needs}} expected-note@*:* 2 {{in call to}}

// The checks name the first value token of the flag at fault, not an earlier
// flag's.
bitflags!(second_big : std::uint8_t { ok = 1, ok2 = 2, big = 1 << 8 }); // expected-error {{flag value does not fit in the underlying type}} expected-note {{expression evaluates to}}

#elif defined(CASE_VALID)

bitflags!(permissions : std::uint8_t { read = 1 << 0, write = 1 << 1, exec = 1 << 2, all = read | write | exec, });
bitflags!(nothing : std::uint8_t {});

constexpr permissions rw = permissions::read | permissions::write;
static_assert(rw.contains(permissions::write));

#elif defined(CASE_FAIL)

// A static_assert fails in the expansion: the macro itself succeeded.
bitflags!(fit_big : std::uint8_t { small = 1, big = 1 << 9 });

#elif defined(CASE_FAIL_MACRO)

// The macro reports an error.
bitflags!(dup_flag : std::uint8_t { read = 1, read = 2 });

#elif defined(CASE_COMPLETE)

bitflags!(partial : std::uint8_t { read = 1 << 0, write = 1 << 1, all = re });

#endif

#if defined(CASE_DIAG)

// An invocation that reports an error recovers the type it would define from
// the flags without an error: the code after it sees the type, its constants,
// operators and formatter, and nothing more is reported. A duplicate flag
// keeps its first value; a flag with another error is left out.
bitflags!(t : std::uint8_t { read = 1, read = 2 }); // expected-error {{duplicate flag 'read'}} expected-note {{first declared here}}
static_assert(t::read.bits() == 1);
static_assert((~t::read).empty());
static_assert(std::formattable<t, char>);
bitflags!(u : std::uint8_t { a = 1, b = , c = 4 }); // expected-error {{expected a value after '='}}
static_assert((u::a | u::c).bits() == 5);
// A flag whose value names a flag left out is left out too, and so on along a
// chain (a value is never guessed); a flag that names none is recovered.
bitflags!(p1 : std::uint8_t { read = 1, write = , all = read | write }); // expected-error {{expected a value after '='}}
static_assert(p1::read.bits() == 1);
bitflags!(p2 : std::uint8_t { read 1, all = read }); // expected-error {{expected '=' after flag name}}
static_assert(p2{}.empty());
bitflags!(chain : std::uint8_t { a = , b = a, c = b, d = 8 }); // expected-error {{expected a value after '='}}
static_assert(chain::d.bits() == 8);
template <class T> concept has_b = requires { T::b; };
template <class T> concept has_c = requires { T::c; };
static_assert(!has_b<chain> && !has_c<chain>);

#endif

// WHERE: bitflags.cpp:21:53: error: static assertion failed{{.*}}flag value does not fit in the underlying type
// WHERE: bitflags.cpp:22:50: error: static assertion failed{{.*}}flag 'b' has the same value as another single-bit flag
// WHERE: bitflags.cpp:23:47: error: duplicate flag 'read'
// WHERE: bitflags.cpp:23:37: note: first declared here
// WHERE: bitflags.cpp:24:38: error: expected '=' after flag name
// WHERE: bitflags.cpp:25:11: error: expected ':' and an underlying type after the name
// WHERE: bitflags.cpp:28:42: error: static assertion failed{{.*}}flag value does not fit
// WHERE: bitflags.cpp:29:39: error: expected a value after '='
// WHERE: bitflags.cpp:30:41: error: expected a flag name
// WHERE: bitflags.cpp:31:27: error: expected '{' after the underlying type
// WHERE: bitflags.cpp:36:62: error: static assertion failed{{.*}}flag value does not fit

// The fix-its: insert " =" after the flag name.
// FIXIT: bitflags.cpp:24:38: error: expected '=' after flag name
// FIXIT: fix-it:"{{.*}}bitflags.cpp":{24:42-24:42}:" ="
// FIXIT: bitflags.cpp:78:31: error: expected '=' after flag name
// FIXIT: fix-it:"{{.*}}bitflags.cpp":{78:35-78:35}:" ="

// Each flag name is an enum_constant (11), declaration|readonly (1|16 = 17).
// ROLE: bitflags.cpp:40:40: remark: macro role kind=11 modifiers=17
// ROLE: bitflags.cpp:40:55: remark: macro role kind=11 modifiers=17
// ROLE: bitflags.cpp:40:71: remark: macro role kind=11 modifiers=17
// ROLE: bitflags.cpp:40:86: remark: macro role kind=11 modifiers=17
// An earlier flag named in a later value is the constant too (readonly, 16).
// ROLE: bitflags.cpp:40:92: remark: macro role kind=11 modifiers=16
// ROLE: bitflags.cpp:40:99: remark: macro role kind=11 modifiers=16
// ROLE: bitflags.cpp:40:107: remark: macro role kind=11 modifiers=16

// The expansion (a declaration macro's invocation is a ConstevalBlockDecl;
// its expansion is the declarations that follow): the struct, its alias and
// members, the operators, the flag-value scope with its checks, and the flag
// constants.
// AST: CXXRecordDecl {{.*}} struct permissions definition
// AST: TypeAliasDecl {{.*}} underlying_type
// AST: CXXMethodDecl {{.*}} bits
// AST: CXXMethodDecl {{.*}} contains
// AST: CXXMethodDecl {{.*}} empty
// AST: FriendDecl
// AST: FunctionDecl {{.*}} operator|
// AST: CXXRecordDecl {{.*}} struct values_ definition
// AST: StaticAssertDecl
// AST: VarDecl {{.*}} read 'const underlying_type'{{.*}} static inline constexpr
// AST: VarDecl {{.*}} write 'const underlying_type'{{.*}} static inline constexpr
// AST: VarDecl {{.*}} all 'const underlying_type'{{.*}} static inline constexpr
// AST: VarDecl {{.*}} table

// The flag constant is declared in the class and defined, constexpr, after
// it, at the user's own token.
// CONST: Dumping permissions::read:
// CONST: VarDecl {{.*}}bitflags.cpp:40:40>{{.*}} read 'const permissions' static
// CONST: Dumping permissions::read:
// CONST: VarDecl {{.*}}bitflags.cpp:40:40 {{.*}}read 'const permissions' inline constexpr

// A static_assert that fails in the expansion does not take the roles away:
// the macro itself succeeded.
// FAILROLE: bitflags.cpp:49:36: remark: macro role kind=11 modifiers=17
// FAILROLE: bitflags.cpp:49:47: remark: macro role kind=11 modifiers=17
// FAILROLE: bitflags.cpp:49:53: error: static assertion failed{{.*}}flag value does not fit

// A macro that reports an error still delivers the roles it set before it,
// after the error: the names before it keep their highlighting.
// FAILMACRO: bitflags.cpp:54:47: error: duplicate flag 'read'
// FAILMACRO: bitflags.cpp:54:37: remark: macro role kind=11 modifiers=17 expansion=

// Completing 'all = re': the C++ completion of the value runs (it finds the
// earlier flag 'read'), no macro candidate appears, and the macro reports no
// error of its own.
// COMPLETE-NOT: remark: macro completion
// COMPLETE-NOT: reported an error
// COMPLETE: COMPLETION: read : [#const underlying_type#]read
// (clang prints only the candidates that start with the typed 're', so no
// check on 'write' could fail.)
