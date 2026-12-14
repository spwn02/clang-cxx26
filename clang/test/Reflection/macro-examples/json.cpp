// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=server_config %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE -Rmacro-role -Xclang -code-completion-at=%s:72:36 %s -o - 2>&1 | FileCheck %s --check-prefix=VALUE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_NESTED -Rmacro-role -Xclang -code-completion-at=%s:76:52 %s -o - 2>&1 | FileCheck %s --check-prefix=NESTED
// RUN: %python %S/Inputs/gen_large.py json 300 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// json! (cxx26/examples/macros/include/json.h): diagnostics and their
// fix-its, token roles, the shape of the expansion, completion inside a
// value, and a large input.

#include <json.h>

#include <string>

std::string cert_path = "/etc/c.pem";

#if defined(CASE_DIAG)

auto dup = json!({"a": 1, "a": 2}); // expected-error {{duplicate key "a"}} expected-note {{first defined here}}
auto trailing = json!({"a": 1,}); // expected-warning {{trailing comma is not allowed in JSON}}
auto no_colon = json!({"a" 1}); // expected-error {{expected ':' after key}}
auto bare_key = json!({a: 1}); // expected-error {{object key must be a string literal}}
auto digit_key = json!({"1st": 1}); // expected-error {{key "1st" cannot be used as a member name}}
auto same_member = json!({"a-b": 1, "a_b": 2}); // expected-error {{keys "a-b" and "a_b" both map to member 'a_b'}} expected-note {{other key here}}
auto empty = json!(); // expected-error {{expression macro 'json' reported an error}} expected-note@*:* {{constexpr message with tag 'json': json! expects an object or an array}} expected-note@*:* 2 {{in call to}}


#elif defined(CASE_DIAG_MORE)

// More shapes of the same errors, nested and in arrays.
auto keyword_key = json!({"class": 1}); // expected-error {{key "class" cannot be used as a member name}}
auto reserved_key = json!({"__x": 1}); // expected-error {{key "__x" cannot be used as a member name}}
auto reserved_upper = json!({"_X": 1}); // expected-error {{key "_X" cannot be used as a member name}}
auto empty_key = json!({"": 1}); // expected-error {{key "" cannot be used as a member name}}
auto non_ascii_key = json!({"naïve": 1}); // expected-error {{key "naïve" cannot be used as a member name}}
auto not_a_container = json!(5); // expected-error {{json! expects an object or an array}}
auto after_value = json!({} 5); // expected-error {{unexpected tokens after the value}}
auto nested_dup = json!({"o": {"a": 1, "a": 2}}); // expected-error {{duplicate key "a"}} expected-note {{first defined here}}
auto nested_same_key_ok = json!({"o": {"a": 1}, "p": {"a": 2}});
auto array_trailing = json!([1, 2,]); // expected-warning {{trailing comma is not allowed in JSON}}
auto nested_trailing = json!({"a": [1, 2,], "b": {"c": 3,}}); // expected-warning {{trailing comma is not allowed in JSON}} expected-warning {{trailing comma is not allowed in JSON}}
auto missing_value = json!({"a":}); // expected-error {{expected a value after ':'}}
auto missing_value_comma = json!({"a": , "b": 1}); // expected-error {{expected a value after ':'}}
auto double_error = json!({"a" 1, b: 2, "a": 3}); // expected-error {{expected ':' after key}} expected-error {{object key must be a string literal}} expected-error {{duplicate key "a"}} expected-note {{first defined here}}
auto number_key = json!({1: 2}); // expected-error {{object key must be a string literal}}
auto one_array_item_missing = json!([1, , 2]); // expected-error {{expected a value}}

#elif defined(CASE_VALID)

auto server_config() {
  return json!({"port": 8080, "ok": true});
}
auto settings() {
  return json!({ "port": 8080, "hosts": ["alpha", "beta"], "tls": { "enabled": true, "cert": cert_path }, "content-type": "text/html" });
}
#define ID(x) (x)
auto wrapped() { return ID(json!({"key": 1})); }
auto negative() { return json!({"t": -2.5}); } auto spaced() { return json!({"n": - 1}); }
#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = json!({"a": 1, "a": 2});

#elif defined(CASE_COMPLETE)

auto in_value = json!({"n": cert_pa});

#elif defined(CASE_COMPLETE_NESTED)

auto in_array = json!({"list": [1, {"deep": cert_pa}]});

#elif defined(CASE_RECOVER)

// The recovery is do { (void)(v1); ... (void)(vn); }: it parses, so the
// invocation reports no "in expansion of" note.
auto cfg = json!({"a": 1, "a": prot}); // expected-error {{duplicate key "a"}} expected-note {{first defined here}} expected-error {{use of undeclared identifier 'prot'}}
// Every value expression, nested ones included, each once and in source order.
auto nested = json!({"k": one, "k": [two, {"d": three}], "e": four}); // expected-error {{duplicate key "k"}} expected-note {{first defined here}} expected-error {{use of undeclared identifier 'one'}} expected-error {{use of undeclared identifier 'two'}} expected-error {{use of undeclared identifier 'three'}} expected-error {{use of undeclared identifier 'four'}}
// With no value expression the recovery is do { }: nothing else is reported.
auto bare = json!({"a": 1, "a": 2}); // expected-error {{duplicate key "a"}} expected-note {{first defined here}}
// The result type is not fixed: the recovery is untyped, so nothing that uses it is checked.
int not_a_guess = json!({"a": 1, "a": 2}).member; // expected-error {{duplicate key "a"}} expected-note {{first defined here}}
int known = 1;
int add(int a, int b) { return a + b; }
// In a function template the recovery parses at the definition, and the
// instantiation reports nothing more (no consteval-only value).
template <class T> int in_template() { return json!({"a": known, "a": zz_missing_in_template}); } // expected-error {{duplicate key "a"}} expected-note {{first defined here}} expected-error {{use of undeclared identifier 'zz_missing_in_template'}}
int instantiated = in_template<int>();
// A value with an error drops only its own statement: the good values beside
// it, one with a comma inside, are still parsed (the RECAST lines below).
auto good_and_bad = json!({"a": known, "a": zz_missing, "b": [add(known, 2)]}); // expected-error {{duplicate key "a"}} expected-note {{first defined here}} expected-error {{use of undeclared identifier 'zz_missing'}}

#endif

// Where the diagnostics are: the duplicate at the second key with its note on
// the first; the missing colon and the bare key at the key; the member clash
// at the second key, its note on the first.
// WHERE: json.cpp:25:27: error: duplicate key "a"
// WHERE: json.cpp:25:19: note: first defined here
// WHERE: json.cpp:26:30: warning: trailing comma is not allowed in JSON
// WHERE: json.cpp:27:24: error: expected ':' after key
// WHERE: json.cpp:28:24: error: object key must be a string literal
// WHERE: json.cpp:29:25: error: key "1st" cannot be used as a member name
// WHERE: json.cpp:30:37: error: keys "a-b" and "a_b" both map to member 'a_b'
// WHERE: json.cpp:30:27: note: other key here

// The fix-its: remove the trailing comma, insert ':' after the key (empty
// range at its end), replace the bare name by the quoted key. The other
// errors have none.
// FIXIT: json.cpp:26:30: warning: trailing comma is not allowed in JSON
// FIXIT: fix-it:"{{.*}}json.cpp":{26:30-26:31}:""
// FIXIT: json.cpp:27:24: error: expected ':' after key
// FIXIT: fix-it:"{{.*}}json.cpp":{27:27-27:27}:":"
// FIXIT: json.cpp:28:24: error: object key must be a string literal
// FIXIT: fix-it:"{{.*}}json.cpp":{28:24-28:25}:"\"a\""

// Each key is a field (6), as the declaration of its member (modifier 1); a
// string value is a string (23), true, false and null keywords (24), a number a
// number (25); in
// the second function, the four keys of the object, and in the third, the key
// of an invocation inside a preprocessor macro argument.
// ROLE: json.cpp:57:17: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:57:25: remark: macro role kind=25 modifiers=0
// ROLE: json.cpp:57:31: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:57:37: remark: macro role kind=24 modifiers=0
// ROLE: json.cpp:60:18: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:60:26: remark: macro role kind=25 modifiers=0
// ROLE: json.cpp:60:32: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:60:42: remark: macro role kind=23 modifiers=0
// ROLE: json.cpp:60:51: remark: macro role kind=23 modifiers=0
// ROLE: json.cpp:60:60: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:60:69: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:60:80: remark: macro role kind=24 modifiers=0
// ROLE: json.cpp:60:86: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:60:107: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:60:123: remark: macro role kind=23 modifiers=0
// ROLE: json.cpp:63:35: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:63:42: remark: macro role kind=25 modifiers=0
// A '-' that touches its number is part of it: the range is two tokens, a role
// on each (line 64).
// ROLE: json.cpp:64:33: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:64:38: remark: macro role kind=25 modifiers=0
// ROLE: json.cpp:64:39: remark: macro role kind=25 modifiers=0
// A '-' that does not touch its number (line 64, after the first invocation) is
// no part of it: only the number has a role (--implicit-check-not).
// ROLE: json.cpp:64:78: remark: macro role kind=6 modifiers=1
// ROLE: json.cpp:64:85: remark: macro role kind=25 modifiers=0

// The expansion of json!({"port": 8080, "ok": true}): a do expression that
// declares the struct (a member for each key, annotated with the key, whose
// string literal is the user's token), then returns it initialized from the
// values (each at the user's token).
// AST: CXXMacroInvocationExpr {{.*}} 'json_object_0'
// AST: DoExpr {{.*}} 'json_object_0'
// AST: CXXRecordDecl {{.*}} struct json_object_0 definition
// AST: FieldDecl {{.*}} port '::std::int64_t':'long'
// AST: CXX26AnnotationAttr
// AST: StringLiteral {{.*}}json.cpp:57:17> 'const char[5]' lvalue "port"
// AST: FieldDecl {{.*}} ok 'bool'
// AST: CXX26AnnotationAttr
// AST: StringLiteral {{.*}}json.cpp:57:31> 'const char[3]' lvalue "ok"
// AST: DoReturnStmt
// AST: InitListExpr {{.*}} 'json_object_0'
// AST: ImplicitCastExpr {{.*}}json.cpp:57:25> '::std::int64_t':'long' <IntegralCast>
// AST: IntegerLiteral {{.*}}<col:25> 'int' 8080
// AST: CXXBoolLiteralExpr {{.*}}json.cpp:57:37> 'bool' true

// The macro reports an error: the keys it had marked are still coloured, the
// roles are reported after the error.
// FAILROLE: json.cpp:68:30: error: duplicate key "a"
// FAILROLE: json.cpp:68:22: remark: macro role kind=6 modifiers=1 expansion=
// FAILROLE: json.cpp:68:27: remark: macro role kind=25 modifiers=0 expansion=
// FAILROLE: json.cpp:68:30: remark: macro role kind=6 modifiers=1 expansion=
// FAILROLE: json.cpp:68:35: remark: macro role kind=25 modifiers=0 expansion=

// Completing in a value: the user's tokens are injected, so ordinary C++
// completion offers the variable; the macro offers no candidate of its own,
// and the unfinished value is no error (the NOT lines come before the
// COMPLETION line: the diagnostics print before it, so a NOT after it would
// scan nothing).
// VALUE-NOT: macro completion
// VALUE-NOT: reported an error
// VALUE-NOT: error:
// VALUE: COMPLETION: cert_path : [#std::string#]cert_path

// The same inside an array and a nested object.
// NESTED-NOT: macro completion
// NESTED-NOT: reported an error
// NESTED-NOT: error:
// NESTED: COMPLETION: cert_path : [#std::string#]cert_path
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_RECOVER -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_RECOVER -Xclang -ast-dump -Xclang -ast-dump-filter=good_and_bad %s 2>/dev/null | FileCheck %s --check-prefix=RECAST

// A value with an error drops only its own statement of the recovery: the
// recovery is an untyped void do expression, and the good values beside the
// bad one (known, and add(known, 2) with its comma, nested in an array) are
// parsed under it.
// RECAST: VarDecl {{.*}} good_and_bad 'auto'
// RECAST: RecoveryExpr {{.*}} '<dependent type>' contains-errors
// RECAST-NEXT: DoExpr {{.*}} 'void'
// RECAST: DeclRefExpr {{.*}}json.cpp:97:33> 'int' lvalue Var {{.*}} 'known'
// RECAST: CallExpr {{.*}}json.cpp:97:63, col:75> 'int'
// RECAST: DeclRefExpr {{.*}} 'add'
// RECAST: DeclRefExpr {{.*}}col:67> 'int' lvalue Var {{.*}} 'known'
