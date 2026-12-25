// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fno-caret-diagnostics -Rmacro-record %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro invocation' --implicit-check-not='note:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fno-caret-diagnostics -Rmacro-role -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=ROLE --implicit-check-not='remark: macro invocation'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fno-caret-diagnostics %s 2>&1 | FileCheck %s --check-prefix=OFF --implicit-check-not='remark:' --implicit-check-not='note:'

// An invocation evaluated during template argument deduction (a SFINAE
// context) emits no invocation record. A diagnostic suppressed there is kept
// with the deduction context and replayed, followed by that context as notes,
// when the specialization is used; a tool that asks for the records would
// take those notes for notes of the diagnostic before them. The deferred
// invocation at the definition keeps its record. A role still goes through
// the SFINAE trap and is replayed with its notes, as before.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

// n is not constant at the definition, so the invocation there is deferred.
__macro dep(int n, token_sequence ts) {
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2)
    (void)mx::__error(ts[0], "two refused");
  return ^^{ 1 };
}
template <int N, class = decltype(dep!(N, tok))> int d(int) { return 0; }
// CHECK: :[[# @LINE - 1]]:35: remark: macro invocation status=3 expansion=[[#]] truncated=0 [-Rmacro-record]
// ROLE: :[[# @LINE - 2]]:35: remark: macro invocation status=3
template <int N> long d(long) { return 0; }
#warning first
// CHECK: warning: first
// OFF: warning: first
int e = d<1>(0);
// The error refuses the deduction: d(long) is chosen, and nothing is reported.
long f = d<2>(0);
#warning second
// CHECK: warning: second
// OFF: warning: second

__macro roled(int n, token_sequence ts) {
  if (is_constant_expression(n))
    (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  return ^^{ 1 };
}
template <int N, class = decltype(roled!(N, tok))> int r(int) { return 0; }
// ROLE: :[[# @LINE - 1]]:35: remark: macro invocation status=3
// CHECK: :[[# @LINE - 2]]:35: remark: macro invocation status=3
#warning third
// ROLE: warning: third
// CHECK: warning: third
// OFF: warning: third
int g = r<1>(0);
// ROLE-NEXT: :[[# @LINE - 8]]:45: remark: macro role kind=13 modifiers=0 expansion=[[#]] [-Rmacro-role]
// ROLE-NEXT: :[[# @LINE - 9]]:56: note: in instantiation of default argument for 'r<1>' required here
// ROLE-NEXT: :[[# @LINE - 3]]:9: note: while substituting deduced template arguments into function template 'r' [with N = 1, $1 = (no value)]
#warning fourth
// ROLE-NEXT: warning: fourth
// CHECK: warning: fourth
// OFF: warning: fourth
