// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -Xclang -verify %s
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG_MORE -ferror-limit=0 -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-parseable-fixits %s 2>&1 | FileCheck %s --check-prefix=FIXIT --implicit-check-not=fix-it:
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_DIAG -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wmacro-located-diagnostics -DCASE_VALID -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro role'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_VALID -Xclang -ast-dump -Xclang -ast-dump-filter=first_query %s 2>&1 | FileCheck %s --check-prefix=AST
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_FAIL -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=FAILROLE --implicit-check-not='remark: macro role' --implicit-check-not='remark: macro completion'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_SELECT -Rmacro-role -Xclang -code-completion-at=%s:99:38 -o - %s 2>&1 | FileCheck %s --check-prefix=SELECT --implicit-check-not='label=total' --implicit-check-not='label=id' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_QUALIFIED -Rmacro-role -Xclang -code-completion-at=%s:103:40 -o - %s 2>&1 | FileCheck %s --check-prefix=QUALIFIED --implicit-check-not='label=total' --implicit-check-not='label=id' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_TABLE -Rmacro-role -Xclang -code-completion-at=%s:107:46 -o - %s 2>&1 | FileCheck %s --check-prefix=TABLE --implicit-check-not='label=name' --implicit-check-not='label=WHERE' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_CLAUSE -Rmacro-role -Xclang -code-completion-at=%s:111:55 -o - %s 2>&1 | FileCheck %s --check-prefix=CLAUSE --implicit-check-not='label=users' --implicit-check-not='label=name' --implicit-check-not='label=AS' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_WHERE -Rmacro-role -Xclang -code-completion-at=%s:115:59 -o - %s 2>&1 | FileCheck %s --check-prefix=WHERE_COLUMN --implicit-check-not='label=total' --implicit-check-not='label=WHERE' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_ORDER -Rmacro-role -Xclang -code-completion-at=%s:119:62 -o - %s 2>&1 | FileCheck %s --check-prefix=ORDER --implicit-check-not='label=total' --implicit-check-not='error:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_COMPLETE_PARAM -Rmacro-role -Xclang -code-completion-at=%s:123:71 -o - %s 2>&1 | FileCheck %s --check-prefix=PARAM --implicit-check-not='macro completion' --implicit-check-not='error:'
// RUN: %python %S/Inputs/gen_large.py sql 100 > %t.cpp
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -Wall -Wextra -Werror %t.cpp

// sql! (cxx26/examples/macros/include/sql.h): diagnostics and their fix-its,
// token roles, the shape of the expansion, completion of columns, tables and
// keywords, and a large input.

#include <sql.h>

#include <string>

namespace shop {
struct users {
  std::string name;
  int age;
  std::string email;
};
struct orders {
  int id;
  std::string user;
  double total;
};
} // namespace shop

int min_age = 18;

#if defined(CASE_DIAG)

auto unknown_table = sql!<^^shop>(SELECT name FROM user); // expected-error {{unknown table 'user'; did you mean 'users'?}}
auto unknown_column = sql!<^^shop>(SELECT agee FROM users); // expected-error {{unknown column 'agee' in 'users'; did you mean 'age'?}}
auto unknown_alias = sql!<^^shop>(SELECT v.name FROM users AS u); // expected-error {{unknown alias 'v'}}
auto mismatch = sql!<^^shop>(SELECT name FROM users WHERE age = "x"); // expected-error {{cannot compare column 'age' of type 'int' with a string literal}} expected-note@29 {{column 'age' declared as 'int'}}
auto no_from = sql!<^^shop>(SELECT name users); // expected-error {{expected FROM clause}}
auto empty = sql!<^^shop>(); // expected-error {{expression macro 'sql<^^(namespace)>' reported an error}} expected-note@*:* {{constexpr message with tag 'sql': sql! expects a query}} expected-note@*:* 2 {{in call to}}

#elif defined(CASE_DIAG_MORE)

// More shapes of the same errors, and the other syntax errors.
auto number_vs_string = sql!<^^shop>(SELECT id FROM orders WHERE user = 5); // expected-error {{cannot compare column 'user' of type 'std::string' with a number}} expected-note@34 {{column 'user' declared as 'std::string'}}
auto literal_left = sql!<^^shop>(SELECT id FROM orders WHERE "x" = id); // expected-error {{cannot compare column 'id' of type 'int' with a string literal}} expected-note@33 {{column 'id' declared as 'int'}}
auto two_literals = sql!<^^shop>(SELECT id FROM orders WHERE 1 = "a"); // expected-error {{cannot compare a number with a string literal}}
auto far_column = sql!<^^shop>(SELECT zzz FROM users); // expected-error {{unknown column 'zzz' in 'users'}}
auto far_table = sql!<^^shop>(SELECT name FROM customers); // expected-error {{unknown table 'customers'}}
auto two_columns = sql!<^^shop>(SELECT agee, nam FROM users); // expected-error {{unknown column 'agee' in 'users'; did you mean 'age'?}} expected-error {{unknown column 'nam' in 'users'; did you mean 'name'?}}
auto where_column = sql!<^^shop>(SELECT name FROM users WHERE agee > 1 AND emial = "x"); // expected-error {{unknown column 'agee' in 'users'; did you mean 'age'?}} expected-error {{unknown column 'emial' in 'users'; did you mean 'email'?}}
auto order_column = sql!<^^shop>(SELECT name FROM users ORDER BY agee); // expected-error {{unknown column 'agee' in 'users'; did you mean 'age'?}}
auto where_alias = sql!<^^shop>(SELECT name FROM users AS u WHERE v.age = 1); // expected-error {{unknown alias 'v'}}
auto table_for_alias = sql!<^^shop>(SELECT users.name FROM users AS u); // expected-error {{unknown alias 'users'}}
auto alias_without_as = sql!<^^shop>(SELECT u.name FROM users); // expected-error {{unknown alias 'u'}}
auto single_quotes = sql!<^^shop>(SELECT name FROM users WHERE name = 'root'); // expected-error {{string literals use double quotes}}
auto no_select = sql!<^^shop>(name FROM users); // expected-error {{expected SELECT}}
auto no_column = sql!<^^shop>(SELECT FROM users); // expected-error {{expected a column name or '*'}}
auto trailing_comma = sql!<^^shop>(SELECT name, FROM users); // expected-error {{expected a column name}}
auto no_table = sql!<^^shop>(SELECT name FROM); // expected-error {{expected a table name}}
auto no_alias = sql!<^^shop>(SELECT name FROM users AS); // expected-error {{expected an alias name}}
auto no_operator = sql!<^^shop>(SELECT name FROM users WHERE age 5); // expected-error {{expected a comparison operator}}
auto no_operand = sql!<^^shop>(SELECT name FROM users WHERE age =); // expected-error {{expected a column, a literal or '{expression}'}}
auto empty_param = sql!<^^shop>(SELECT name FROM users WHERE age = {}); // expected-error {{expected an expression in '{}'}}
auto no_by = sql!<^^shop>(SELECT name FROM users ORDER age); // expected-error {{expected BY}}
auto trailing = sql!<^^shop>(SELECT name FROM users foo); // expected-error {{unexpected 'foo'}}
auto bad_number = sql!<^^shop>(SELECT name FROM users WHERE age = 0x1g); // expected-error {{invalid number '0x1g'}}
auto glued = sql!<^^shop>(SELECT name FROM users WHERE age < > 5); // expected-error {{expected a column, a literal or '{expression}'}}
auto select_star_columns = sql!<^^shop>(SELECT *, name FROM users); // expected-error {{expected FROM clause}}
// An error in a hole's C++ is the compiler's own.
auto hole_error = sql!<^^shop>(SELECT name FROM users WHERE age = {no_such_variable}); // expected-error {{use of undeclared identifier 'no_such_variable'}}

#elif defined(CASE_VALID)

auto first_query() {
  return sql!<^^shop>(SELECT u.name, u.age FROM users AS u WHERE u.age > {min_age} AND u.name <> "root");
}
auto everything() {
  return sql!<^^shop>(select * from orders where not id = 1 or total >= 2.5 and user <> "x" order by total desc);
}
#define ID(x) (x)
auto wrapped() { return ID(sql!<^^shop>(SELECT id FROM orders ORDER BY id)); }

#elif defined(CASE_FAIL)

// The macro reports an error.
auto failed = sql!<^^shop>(SELECT name FROM user);

#elif defined(CASE_COMPLETE_SELECT)

auto in_select = sql!<^^shop>(SELECT  FROM users);

#elif defined(CASE_COMPLETE_QUALIFIED)

auto qualified = sql!<^^shop>(SELECT u. FROM users AS u);

#elif defined(CASE_COMPLETE_TABLE)

auto in_from = sql!<^^shop>(SELECT name FROM );

#elif defined(CASE_COMPLETE_CLAUSE)

auto after_from = sql!<^^shop>(SELECT name FROM users );

#elif defined(CASE_COMPLETE_WHERE)

auto in_where = sql!<^^shop>(SELECT name FROM users WHERE );

#elif defined(CASE_COMPLETE_ORDER)

auto in_order = sql!<^^shop>(SELECT name FROM users ORDER BY );

#elif defined(CASE_COMPLETE_PARAM)

auto in_param = sql!<^^shop>(SELECT name FROM users WHERE age > {min_a});

#elif defined(CASE_REF)

auto ref_aliased = sql!<^^shop>(SELECT u.name, u.age FROM users AS u WHERE u.age > {min_age});
auto ref_qualified = sql!<^^shop>(SELECT users.name FROM users);

#elif defined(CASE_TABLE_REF)

// Copies of the failed queries of lines 6, 7 and 10 of the clangd replay
// scenario example-sql: which of them record their table.
auto bad = sql!<^^shop>(SELECT agee FROM users);
auto in_select = sql!<^^shop>(SELECT  FROM users);
auto in_alias = sql!<^^shop>(SELECT u. FROM users AS u);

#elif defined(CASE_LINK)

// Each use of the alias is linked to the alias after AS (the use, then the
// definition), and each alias token refers to the table without
// rename_through (rename=0): the alias when AS names it, a qualifier when it
// matches. A wrong alias links nothing, and nothing is linked when the table
// is unknown (checked over the whole output); a table name written as a
// qualifier refers to the table, renamed through the query.
auto linked = sql!<^^shop>(SELECT u.name FROM users AS u WHERE u.age > 1 ORDER BY u.age);
// LINK: [[# @LINE - 1]]:35:{[[# @LINE - 1]]:35-[[# @LINE - 1]]:36}{[[# @LINE - 1]]:56-[[# @LINE - 1]]:57}: remark: macro link expansion=[[#S1:]]
// LINK: [[# @LINE - 2]]:64:{[[# @LINE - 2]]:64-[[# @LINE - 2]]:65}{[[# @LINE - 2]]:56-[[# @LINE - 2]]:57}: remark: macro link expansion=[[#S1]]
// LINK: [[# @LINE - 3]]:83:{[[# @LINE - 3]]:83-[[# @LINE - 3]]:84}{[[# @LINE - 3]]:56-[[# @LINE - 3]]:57}: remark: macro link expansion=[[#S1]]
// LINK: remark: macro invocation status=0 expansion=[[#S1]] truncated=0
// ALIASREF: [[# @LINE - 5]]:56:{[[# @LINE - 5]]:56-[[# @LINE - 5]]:57}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: [[# @LINE - 6]]:35:{[[# @LINE - 6]]:35-[[# @LINE - 6]]:36}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: [[# @LINE - 7]]:64:{[[# @LINE - 7]]:64-[[# @LINE - 7]]:65}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: [[# @LINE - 8]]:83:{[[# @LINE - 8]]:83-[[# @LINE - 8]]:84}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: remark: macro invocation status=0
auto linked_error = sql!<^^shop>(SELECT u.agee FROM users AS u);
// LINK: [[# @LINE - 1]]:43: error: unknown column 'agee' in 'users'; did you mean 'age'?
// LINK: [[# @LINE - 2]]:41:{[[# @LINE - 2]]:41-[[# @LINE - 2]]:42}{[[# @LINE - 2]]:62-[[# @LINE - 2]]:63}: remark: macro link expansion=[[#S2:]]
// LINK: remark: macro invocation status=1 expansion=[[#S2]] truncated=0
// ALIASREF: [[# @LINE - 4]]:62:{[[# @LINE - 4]]:62-[[# @LINE - 4]]:63}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: [[# @LINE - 5]]:41:{[[# @LINE - 5]]:41-[[# @LINE - 5]]:42}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: remark: macro invocation status=1
auto other_alias = sql!<^^shop>(SELECT v.name FROM users AS u);
// LINK: [[# @LINE - 1]]:40: error: unknown alias 'v'
// LINK: [[# @LINE - 2]]:20:{{.*}}: remark: macro invocation status=1 expansion=[[#S3:]] truncated=0
// ALIASREF: [[# @LINE - 3]]:61:{[[# @LINE - 3]]:61-[[# @LINE - 3]]:62}: remark: macro reference entity='shop::users' rename=0
// ALIASREF: remark: macro invocation status=1
auto table_qualifier = sql!<^^shop>(SELECT users.name FROM users);
// LINK: [[# @LINE - 1]]:44:{[[# @LINE - 1]]:44-[[# @LINE - 1]]:49}: remark: macro reference entity='shop::users' rename=1
// LINK: [[# @LINE - 2]]:24:{{.*}}: remark: macro invocation status=0 expansion=[[#S4:]] truncated=0
// ALIASREF: remark: macro invocation status=0
auto unknown_table = sql!<^^shop>(SELECT u.name FROM usres AS u);
// LINK: [[# @LINE - 1]]:54: error: unknown table 'usres'; did you mean 'users'?
// LINK: [[# @LINE - 2]]:22:{{.*}}: remark: macro invocation status=1 expansion=[[#S5:]] truncated=0
// ALIASREF: remark: macro invocation status=1

#endif

// Where the diagnostics are: each at the token at fault, the type mismatch at
// the literal with its note at the column's declaration (the member of
// shop::users, not the column's token in the query), the missing FROM at the
// table name.
// WHERE: sql.cpp:43:52: error: unknown table 'user'; did you mean 'users'?
// WHERE: sql.cpp:44:43: error: unknown column 'agee' in 'users'; did you mean 'age'?
// WHERE: sql.cpp:45:42: error: unknown alias 'v'
// WHERE: sql.cpp:46:65: error: cannot compare column 'age' of type 'int' with a string literal
// WHERE: sql.cpp:29:7: note: column 'age' declared as 'int'
// WHERE: sql.cpp:47:41: error: expected FROM clause

// The fix-its: replace the name by the near one, replace the alias by the
// declared one, insert " FROM" after the last token of the select list (so
// the query reads SELECT name FROM users). The type mismatch and the empty
// query have none (no other fix-it anywhere in the output).
// FIXIT: sql.cpp:43:52: error: unknown table 'user'; did you mean 'users'?
// FIXIT: fix-it:"{{.*}}sql.cpp":{43:52-43:56}:"users"
// FIXIT: sql.cpp:44:43: error: unknown column 'agee' in 'users'; did you mean 'age'?
// FIXIT: fix-it:"{{.*}}sql.cpp":{44:43-44:47}:"age"
// FIXIT: sql.cpp:45:42: error: unknown alias 'v'
// FIXIT: fix-it:"{{.*}}sql.cpp":{45:42-45:43}:"u"
// FIXIT: sql.cpp:46:65: error: cannot compare column 'age' of type 'int' with a string literal
// FIXIT: sql.cpp:47:41: error: expected FROM clause
// FIXIT: fix-it:"{{.*}}sql.cpp":{47:40-47:40}:" FROM"
// FIXIT: sql.cpp:48:26: error: expression macro 'sql<^^(namespace)>' reported an error

// Roles of the first query (line 84): keywords are keyword (24), strings string
// (23), numbers number (25), the table is
// a class (8), the alias a variable (0, declared where `AS u` names it), each
// column a field (6). The order they are set in is the order of the parse,
// not of the text (the select list is resolved once its table is known), and
// the lines below follow it; no other token of the run has a role.
// ROLE: sql.cpp:84:23: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:84:44: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:84:49: remark: macro role kind=8 modifiers=0
// ROLE: sql.cpp:84:55: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:84:58: remark: macro role kind=0 modifiers=1
// ROLE: sql.cpp:84:30: remark: macro role kind=0 modifiers=0
// ROLE: sql.cpp:84:32: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:84:38: remark: macro role kind=0 modifiers=0
// ROLE: sql.cpp:84:40: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:84:60: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:84:66: remark: macro role kind=0 modifiers=0
// ROLE: sql.cpp:84:68: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:84:84: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:84:88: remark: macro role kind=0 modifiers=0
// ROLE: sql.cpp:84:90: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:84:98: remark: macro role kind=23 modifiers=0
// The lower-case query (line 87): `or`, `and` and `not` are C++ alternative
// tokens, and are keywords all the same; `*` and the operators get no role.
// ROLE: sql.cpp:87:23: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:32: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:37: remark: macro role kind=8 modifiers=0
// ROLE: sql.cpp:87:44: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:50: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:54: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:87:59: remark: macro role kind=25 modifiers=0
// ROLE: sql.cpp:87:61: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:64: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:87:73: remark: macro role kind=25 modifiers=0
// ROLE: sql.cpp:87:77: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:81: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:87:89: remark: macro role kind=23 modifiers=0
// ROLE: sql.cpp:87:93: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:99: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:108: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:87:102: remark: macro role kind=6 modifiers=0
// An invocation inside a preprocessor macro argument still gets its roles
// (line 90: SELECT, FROM, the table, the column, ORDER, BY).
// ROLE: sql.cpp:90:41: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:90:51: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:90:56: remark: macro role kind=8 modifiers=0
// ROLE: sql.cpp:90:48: remark: macro role kind=6 modifiers=0
// ROLE: sql.cpp:90:63: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:90:69: remark: macro role kind=24 modifiers=0
// ROLE: sql.cpp:90:72: remark: macro role kind=6 modifiers=0

// The expansion of the first query: a do expression that declares a variable
// for the parameter (initialized from the user's own expression), anchors the
// table and the columns (each ends at the user's token), and returns the
// query, built from make_select with the value of each node deduced from its
// operands; the literal "root" is the user's token.
// AST: CXXMacroInvocationExpr {{.*}} 'select<sql_lib::columns<&shop::users::name, &shop::users::age>, sql_lib::from<shop::users>, sql_lib::where<
// AST: DoExpr
// AST: VarDecl {{.*}} used sql_param_0 'int' cinit
// AST: DeclRefExpr {{.*}}sql.cpp:84:75> 'int' lvalue Var {{.*}} 'min_age' 'int'
// AST: UnaryExprOrTypeTraitExpr {{.*}} sizeof '[: splice :]::users'
// AST: UnaryOperator
// AST: DeclRefExpr {{.*}}sql.cpp:84:32>
// AST: UnaryOperator
// AST: DeclRefExpr {{.*}}sql.cpp:84:40>
// AST: UnaryOperator
// AST: DeclRefExpr {{.*}}sql.cpp:84:68>
// AST: UnaryOperator
// AST: DeclRefExpr {{.*}}sql.cpp:84:90>
// AST: DoReturnStmt
// AST: CallExpr {{.*}} 'select<
// AST: CXXFunctionalCastExpr {{.*}} '::sql_lib::where<sql_lib::and_<sql_lib::gt<sql_lib::col<&shop::users::age>, sql_lib::param<int>>, sql_lib::ne<
// AST: CXXFunctionalCastExpr {{.*}} '::sql_lib::and_<
// AST: CXXFunctionalCastExpr {{.*}} '::sql_lib::gt<
// AST: CXXFunctionalCastExpr {{.*}} '::sql_lib::param<decltype(sql_param_0)>':'sql_lib::param<int>'
// AST: CXXFunctionalCastExpr {{.*}} '::sql_lib::ne<
// AST: CXXFunctionalCastExpr {{.*}} '::sql_lib::lit< ::std::string_view>':'sql_lib::lit<std::string_view>'
// AST: StringLiteral {{.*}}<col:98> 'const char[5]' lvalue "root"

// The macro reports an error: the roles it set (SELECT and FROM) are still
// reported, after the error; the table named by the error has none.
// FAILROLE: sql.cpp:95:45: error: unknown table 'user'; did you mean 'users'?
// FAILROLE: sql.cpp:95:28: remark: macro role kind=24 modifiers=0 expansion=
// FAILROLE: sql.cpp:95:40: remark: macro role kind=24 modifiers=0 expansion=

// Completing at the column of the select list or after `u.`: the columns of
// the table named after the cursor (field, with the type), and no column of
// the other table (orders: id, total).
// SELECT: remark: macro completion kind=4 label=name insert=name detail=std::string documentation=A column of users
// SELECT: remark: macro completion kind=4 label=age insert=age detail=int documentation=A column of users
// SELECT: remark: macro completion kind=4 label=email insert=email detail=std::string documentation=A column of users
// QUALIFIED: remark: macro completion kind=4 label=name insert=name detail=std::string documentation=A column of users
// QUALIFIED: remark: macro completion kind=4 label=age insert=age detail=int documentation=A column of users
// QUALIFIED: remark: macro completion kind=4 label=email insert=email detail=std::string documentation=A column of users

// Completing a table: every class of the namespace, as a class (3), and no
// column or keyword.
// TABLE: remark: macro completion kind=3 label=users insert=users detail=table
// TABLE: remark: macro completion kind=3 label=orders insert=orders detail=table

// After a complete FROM clause: the keywords that can follow, no table and no
// column.
// CLAUSE: remark: macro completion kind=6 label=WHERE insert=WHERE detail=keyword
// CLAUSE: remark: macro completion kind=6 label=ORDER insert=ORDER detail=keyword

// Where an operand goes (after WHERE, after BY): the columns again.
// WHERE_COLUMN: remark: macro completion kind=4 label=name insert=name detail=std::string documentation=A column of users
// WHERE_COLUMN: remark: macro completion kind=4 label=age insert=age detail=int documentation=A column of users
// WHERE_COLUMN: remark: macro completion kind=4 label=email insert=email detail=std::string documentation=A column of users
// ORDER: remark: macro completion kind=4 label=name insert=name detail=std::string documentation=A column of users
// ORDER: remark: macro completion kind=4 label=age insert=age detail=int documentation=A column of users
// ORDER: remark: macro completion kind=4 label=email insert=email detail=std::string documentation=A column of users

// Inside a `{expression}`: the user's tokens are injected, so ordinary C++
// completion offers the variable, and the macro offers no candidate of its
// own; the unfinished query is no error (the checks over the whole output
// come first: the diagnostics print before the COMPLETION line).
// PARAM: COMPLETION: min_age : [#int#]min_age
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_REF -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=REF --implicit-check-not='remark: macro reference'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -DCASE_TABLE_REF -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=TABLEREF --implicit-check-not='remark: macro reference'

// The table and each column token refer to their declaration (the struct and
// its member), and the macro renames them through the query: the token is the
// entity's own name. A table name written as a qualifier (no alias) refers to
// the table too; an alias (u) refers to the table without rename_through: the
// macro does not rename the table through it. The order is the order of the
// parse (the table first).
// REF: sql.cpp:127:59:{127:59-127:64}: remark: macro reference entity='shop::users' rename=1 expansion=
// REF: sql.cpp:127:68:{127:68-127:69}: remark: macro reference entity='shop::users' rename=0 expansion=
// REF: sql.cpp:127:40:{127:40-127:41}: remark: macro reference entity='shop::users' rename=0 expansion=
// REF: sql.cpp:127:42:{127:42-127:46}: remark: macro reference entity='shop::users::name' rename=1 expansion=
// REF: sql.cpp:127:48:{127:48-127:49}: remark: macro reference entity='shop::users' rename=0 expansion=
// REF: sql.cpp:127:50:{127:50-127:53}: remark: macro reference entity='shop::users::age' rename=1 expansion=
// REF: sql.cpp:127:76:{127:76-127:77}: remark: macro reference entity='shop::users' rename=0 expansion=
// REF: sql.cpp:127:78:{127:78-127:81}: remark: macro reference entity='shop::users::age' rename=1 expansion=
// REF: sql.cpp:128:58:{128:58-128:63}: remark: macro reference entity='shop::users' rename=1 expansion=
// REF: sql.cpp:128:42:{128:42-128:47}: remark: macro reference entity='shop::users' rename=1 expansion=
// REF: sql.cpp:128:48:{128:48-128:52}: remark: macro reference entity='shop::users::name' rename=1 expansion=

// A failed query keeps the references it made before its error (status 1): a
// select list with an unknown column or with no column still reaches FROM and
// records the table; a dot with no column after it ends the parse in the
// select list, before FROM, so that query records nothing.
// TABLEREF: sql.cpp:134:32: error: unknown column 'agee' in 'users'; did you mean 'age'?
// TABLEREF: sql.cpp:134:42:{134:42-134:47}: remark: macro reference entity='shop::users' rename=1 expansion=
// TABLEREF: sql.cpp:134:12:{{.*}}: remark: macro invocation status=1 expansion=
// TABLEREF: sql.cpp:135:39: error: expected a column name or '*'
// TABLEREF: sql.cpp:135:44:{135:44-135:49}: remark: macro reference entity='shop::users' rename=1 expansion=
// TABLEREF: sql.cpp:135:18:{{.*}}: remark: macro invocation status=1 expansion=
// TABLEREF: sql.cpp:136:40: error: expected a column name after '.'
// TABLEREF: sql.cpp:136:17:{{.*}}: remark: macro invocation status=1 expansion=
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_LINK -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=LINK --implicit-check-not='remark: macro link'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../../libcxx/include -idirafter %S/../../../../build-libcxx/include/c++/v1 -I %S/../../../../cxx26/examples/macros/include -fsyntax-only -ferror-limit=0 -DCASE_LINK -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=ALIASREF --implicit-check-not='rename=0'
