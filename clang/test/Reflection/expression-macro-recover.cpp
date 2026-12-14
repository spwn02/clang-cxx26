// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -ast-dump -Xclang -ast-dump-filter=use_want3 %s 2>/dev/null | FileCheck %s --check-prefix=AST-WANT3
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -ast-dump -Xclang -ast-dump-filter=use_str_or %s 2>/dev/null | FileCheck %s --check-prefix=AST-STR
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Xclang -ast-dump -Xclang -ast-dump-filter=use_untyped_recovery %s 2>/dev/null | FileCheck %s --check-prefix=AST-UNTYPED
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 -Rmacro-role %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 %s 2>&1 | FileCheck %s --check-prefix=DIAG

// K11: mx::__recover records a recovery expansion. When the body returned
// after reporting a located error, an expression, declaration or statement
// invocation parses the recovery in place of the failed expansion. The
// program stays ill-formed; an expression result is a recovery expression of
// the recovery's type and value category, or an untyped one when the
// recovery has no fixed type (void, an overload set, a bound member).
//
// Clang reports nothing more after a failed initializer, so "no further
// error" never proves that a recovery was used: every case that uses one has
// a positive (an undeclared marker_* name only a parsed recovery can report,
// or an AST line). Every case that does not relies on -verify, which fails on
// a marker's unexpected error.

#include <__meta/token_locations.h>
#include <debugging>
#include <string>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

// 1. Expression position, used and wrapped.
__macro want3(token_sequence ts) {
  if (ts.size() != 3) {
    (void)mx::__error(ts[0], "want three tokens");
    (void)mx::__recover(^^{ 0 });
  }
  return ^^{};
}
int use_want3() {
  return want3!(a b); // expected-error {{want three tokens}}
}
// AST-WANT3: FunctionDecl {{.*}} use_want3 'int ()'
// AST-WANT3: CXXMacroInvocationExpr {{.*}} 'int' contains-errors
// AST-WANT3-NEXT: UnresolvedLookupExpr {{.*}} 'want3'
// AST-WANT3-NEXT: RecoveryExpr {{.*}} 'int' contains-errors
// AST-WANT3-NEXT: IntegerLiteral {{.*}} 'int' 0
// Unwrapped, the recovered 0 would fail the assertion.
static_assert(want3!(a b) == 1); // expected-error {{want three tokens}}

// 2. Typed and 'auto' variables.
__macro str_or(token_sequence ts) {
  (void)mx::__error(ts[0], "not a string");
  (void)mx::__recover(^^{ std::string() });
  return ^^{ 1 + };
}
void use_str_or() {
  std::string s = str_or!(bad); // expected-error {{not a string}}
  (void)s.size();
}
// AST-STR: FunctionDecl {{.*}} use_str_or 'void ()'
// AST-STR: VarDecl {{.*}} s 'std::string' cinit
// AST-STR-NEXT: ExprWithCleanups {{.*}} 'std::string' contains-errors
// AST-STR-NEXT: CXXMacroInvocationExpr {{.*}} 'std::string' contains-errors
// AST-STR-NEXT: UnresolvedLookupExpr {{.*}} 'str_or'
// AST-STR-NEXT: RecoveryExpr {{.*}} 'std::string' contains-errors
// AST-STR-NEXT: CXXBindTemporaryExpr {{.*}} 'std::string'
void use_auto_str_or() {
  auto a = str_or!(bad); // expected-error {{not a string}}
  (void)a.size();
}

// 3. A real error inside the recovery is reported, with the expansion note.
__macro hole(token_sequence ts) {
  (void)mx::__error(ts[0], "bad hole");
  (void)mx::__recover(^^{ ((void)(\(ts[1])), 0) });
  return ^^{ 1 + };
}
int h = hole!(bad undeclared_name); // expected-error {{bad hole}} expected-error {{use of undeclared identifier 'undeclared_name'}} expected-note {{in expansion of expression macro 'hole'}}
// DIAG: expression-macro-recover.cpp:[[# @LINE - 1]]:15: error: bad hole
// DIAG: expression-macro-recover.cpp:[[# @LINE - 2]]:19: error: use of undeclared identifier 'undeclared_name'
// DIAG: expression-macro-recover.cpp:[[# @LINE - 3]]:14: note: in expansion of expression macro 'hole'

// 4. No located error: the recovery is ignored.
__macro ok(token_sequence) {
  (void)mx::__recover(^^{ ((void)marker_ok, 0) });
  return ^^{ 42 };
}
static_assert(ok!(1 2 3) == 42);

// 5. A hard failure after recording: no recovery. (The evaluation notes come
// before the located error in the record and are not shown; that predates
// __recover.)
__macro hard(token_sequence ts) {
  (void)mx::__recover(^^{ marker_hard });
  (void)mx::__error(ts[0], "hard failure");
  int zero = static_cast<int>(ts.size() - ts.size());
  int boom = 1 / zero;
  (void)boom;
  return ^^{ 0 };
}
int hf = hard!(tok); // expected-error {{hard failure}}

// 6. Only std::constexpr_error_str: no recovery.
__macro str_only(token_sequence) {
  (void)mx::__recover(^^{ marker_str });
  std::constexpr_error_str("tag", "declined");
  return ^^{ 0 };
}
int so = str_only!(tok); // expected-error {{expression macro 'str_only' reported an error}} expected-note@* {{constexpr message with tag}} expected-note@* 2 {{in call to}}

// 7. The last recorded recovery wins.
__macro last_wins(token_sequence ts) {
  (void)mx::__recover(^^{ marker_first });
  (void)mx::__recover(^^{ ((void)marker_second, 0) });
  (void)mx::__error(ts[0], "last wins");
  return ^^{ 1 + };
}
int lw = last_wins!(tok); // expected-error {{last wins}} expected-error {{use of undeclared identifier 'marker_second'}} expected-note {{in expansion of expression macro 'last_wins'}}
// A token of the macro body is located at the invocation, expanded from the
// body.
// DIAG: expression-macro-recover.cpp:[[# @LINE - 3]]:21: error: last wins
// DIAG: expression-macro-recover.cpp:[[# @LINE - 4]]:10: error: use of undeclared identifier 'marker_second'
// DIAG: expression-macro-recover.cpp:[[# @LINE - 9]]:34: note: expanded from macro 'last_wins'
// DIAG: expression-macro-recover.cpp:[[# @LINE - 6]]:20: note: in expansion of expression macro 'last_wins'

// 8. Declaration position.
__macro decl_or(token_sequence ts) {
  (void)mx::__error(ts[0], "bad declaration");
  (void)mx::__recover(^^{ struct recovered_type { int v; }; });
  return ^^{ int };
}
decl_or!(bad); // expected-error {{bad declaration}}
recovered_type r{1};

// 9. Statement position.
__macro stmt_or(token_sequence ts) {
  (void)mx::__error(ts[0], "bad statement");
  (void)mx::__recover(^^{ int from_recovery = 0; });
  return ^^{ int };
}
int use_stmt_or() {
  stmt_or!(bad); // expected-error {{bad statement}}
  return from_recovery;
}

// 10. A recovery that does not parse.
__macro bad_recovery(token_sequence ts) {
  (void)mx::__error(ts[0], "bad recovery");
  (void)mx::__recover(^^{ 1 + });
  return ^^{ 0 };
}
int br = bad_recovery!(tok); // expected-error {{bad recovery}} expected-error {{expected expression}} expected-note {{in expansion of expression macro 'bad_recovery'}}
// DIAG: expression-macro-recover.cpp:[[# @LINE - 1]]:24: error: bad recovery
// DIAG: expression-macro-recover.cpp:[[# @LINE - 2]]:27: error: expected expression
// DIAG: expression-macro-recover.cpp:[[# @LINE - 3]]:23: note: in expansion of expression macro 'bad_recovery'

// 11. Outside a macro body nothing is recorded and the result is false; in the
// evaluation of a macro body it is true.
static_assert(!mx::__recover(^^{ 0 }));
__macro recorded() {
  return mx::__recover(^^{ 0 }) ? ^^{ 1 } : ^^{ 2 };
}
static_assert(recorded!() == 1);

// 12. At instantiation: the located error and the recovery's error are
// reported once, and the role is delivered.
__macro tpl_recover(token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  (void)mx::__error(ts[0], "template failure");
  (void)mx::__recover(^^{ ((void)marker_tpl, 0) });
  return ^^{ 1 + };
}
template <class T> int tpl(T) {
  return tpl_recover!(tpl_token); // expected-error {{template failure}} expected-error {{use of undeclared identifier 'marker_tpl'}} expected-note {{in expansion of expression macro 'tpl_recover'}}
}
int inst = tpl<int>(1); // expected-note {{in instantiation of function template specialization 'tpl<int>' requested here}}
// ROLE: expression-macro-recover.cpp:[[# @LINE - 3]]:23: remark: macro role kind=13 modifiers=0 expansion=
// DIAG: expression-macro-recover.cpp:[[# @LINE - 4]]:23: error: template failure
// DIAG: expression-macro-recover.cpp:[[# @LINE - 3]]:12: note: in instantiation of function template specialization 'tpl<int>' requested here
// DIAG: expression-macro-recover.cpp:[[# @LINE - 6]]:10: error: use of undeclared identifier 'marker_tpl'
// DIAG: expression-macro-recover.cpp:[[# @LINE - 11]]:34: note: expanded from macro 'tpl_recover'
// DIAG: expression-macro-recover.cpp:[[# @LINE - 8]]:22: note: in expansion of expression macro 'tpl_recover'

// 13. An lvalue recovery keeps its value category: assigning to it, taking
// its address or incrementing it reports nothing more.
int g = 0;
__macro lv(token_sequence ts) {
  (void)mx::__error(ts[0], "lvalue failure");
  (void)mx::__recover(^^{ g });
  return ^^{ g };
}
void use_lv() {
  lv!(bad) = 1; // expected-error {{lvalue failure}}
  int *p = &lv!(bad); // expected-error {{lvalue failure}}
  (void)p;
  lv!(bad)++; // expected-error {{lvalue failure}}
}
// Also once the template it is written in is instantiated.
__macro hole_any(token_sequence ts) {
  (void)mx::__error(ts[0], "hole failure");
  (void)mx::__recover(^^{ \(ts[1]) });
  return ^^{ 0 };
}
template <class T> void lv_template() {
  int local = 0;
  hole_any!(bad local) = 1; // expected-error {{hole failure}}
  int *p = &hole_any!(bad local); // expected-error {{hole failure}}
  (void)p;
}
template void lv_template<int>();

// 14. Member and operator invocations ignore the recovery.
struct M {
  __macro member_fail(this M const &, token_sequence ts) {
    (void)mx::__error(ts[0], "member failure");
    (void)mx::__recover(^^{ marker_member });
    return ^^{ 0 };
  }
  __macro operator+(this M const &, int) {
    (void)mx::__error(std::meta::token{}, "operator failure");
    (void)mx::__recover(^^{ marker_operator });
    return ^^{ 0 };
  }
};
int mf = M{}.member_fail!(tok); // expected-error {{member failure}}
int of = M{} + 1; // expected-error {{operator failure}}

// 15. A recovery of no fixed type (an overload set, a bound member function,
// a void expression) is untyped: nothing that uses it is checked.
int ovl(int);
int ovl(double);
struct BM { int f(); } bm_object;
__macro bm(token_sequence ts) {
  (void)mx::__error(ts[0], "bound failure");
  (void)mx::__recover(^^{ bm_object.f });
  return ^^{ 0 };
}
__macro vr(token_sequence ts) {
  (void)mx::__error(ts[0], "void failure");
  (void)mx::__recover(^^{ ((void)(1), (void)(2)) });
  return ^^{ 1 + };
}
template <class T> int use_member(T t) { return t.a; }
int use_untyped_recovery() {
  (void)hole_any!(bad ovl); // expected-error {{hole failure}}
  int bound = bm!(bad); // expected-error {{bound failure}}
  int v = vr!(bad); // expected-error {{void failure}}
  int a = vr!(bad).a; // expected-error {{void failure}}
  return bound + v + a + use_member(vr!(bad)); // expected-error {{void failure}}
}
// AST-UNTYPED: FunctionDecl {{.*}} use_untyped_recovery 'int ()'
// AST-UNTYPED: CXXMacroInvocationExpr {{.*}} '<dependent type>' contains-errors
// AST-UNTYPED-NEXT: UnresolvedLookupExpr {{.*}} 'hole_any'
// AST-UNTYPED-NEXT: RecoveryExpr {{.*}} '<dependent type>' contains-errors
// AST-UNTYPED-NEXT: UnresolvedLookupExpr {{.*}} 'ovl'
// AST-UNTYPED: VarDecl {{.*}} bound 'int' cinit
// AST-UNTYPED: RecoveryExpr {{.*}} '<dependent type>' contains-errors
// AST-UNTYPED-NEXT: MemberExpr {{.*}} '<bound member function type>' .f
// AST-UNTYPED: VarDecl {{.*}} v 'int' cinit
// AST-UNTYPED: RecoveryExpr {{.*}} '<dependent type>' contains-errors
// AST-UNTYPED-NEXT: ParenExpr {{.*}} 'void'

// 16. A typed recovery is checked against what uses it: a macro recovers with
// the type its expansion would have.
int mismatch = str_or!(bad); // expected-error {{not a string}} expected-error {{no viable conversion from 'std::string' (aka 'basic_string<char>') to 'int'}} expected-note@* {{candidate function}}
