// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro invocation'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=FLAG
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions %s 2>&1 | FileCheck %s --check-prefix=OFF --implicit-check-not='remark:'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DCTX -Rmacro-role -Rmacro-record -fno-caret-diagnostics %s 2>&1 | FileCheck %s --check-prefix=CTX

// The invocation record of an expression macro (-Rmacro-record): every
// evaluated invocation ends with one remark, giving its status (0 expanded,
// 1 located error and the body returned, 2 failed, 3 deferred to
// instantiation), its expansion id, whether records were dropped, and the
// invocation's extent, from the macro name to the closing bracket.

#include <__meta/token_locations.h>
#include <debugging>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

// FLAG-NOT: unknown remark option

#ifdef CTX
__macro roled(token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  return ^^{ 1 };
}
template <class T> int ctxf() { int r = roled!(t); return T::missing + r; }
int k = ctxf<int>();
// CTX: remark: macro invocation status=3
// CTX: remark: macro role
// CTX: remark: macro invocation status=0
// CTX: error: type 'int' cannot be used prior to '::' because it has no members
// CTX-NEXT: note: in instantiation of function template specialization 'ctxf<int>' requested here
#else
__macro ok(token_sequence ts) { return ^^{ 1 }; }
int a = ok!(x y);
// CHECK: [[# @LINE - 1]]:9:{[[# @LINE - 1]]:9-[[# @LINE - 1]]:17}: remark: macro invocation status=0 expansion=[[#]] truncated=0 [-Rmacro-record]

__macro bad(token_sequence ts) { (void)mx::__error(ts[0], "bad"); return ^^{ 2 }; }
int b = bad!(q);
// CHECK: error: bad
// CHECK: [[# @LINE - 2]]:9:{[[# @LINE - 2]]:9-[[# @LINE - 2]]:16}: remark: macro invocation status=1
// OFF: error: bad

__macro declined(token_sequence ts) { std::constexpr_error_str("tag", "declined"); return ^^{ 0 }; }
int c = declined!(q);
// CHECK: [[# @LINE - 1]]:9:{{.*}}: remark: macro invocation status=2

#define ID(x) (x)
int d = ID(ok!(w));
// CHECK: [[# @LINE - 1]]:12:{[[# @LINE - 1]]:12-[[# @LINE - 1]]:18}: remark: macro invocation status=0
int e = ID(ok!(w) + ok!(v));
// CHECK: [[# @LINE - 1]]:12:{[[# @LINE - 1]]:12-[[# @LINE - 1]]:18}: remark: macro invocation status=0
// CHECK: [[# @LINE - 2]]:21:{[[# @LINE - 2]]:21-[[# @LINE - 2]]:27}: remark: macro invocation status=0

__macro mk(token_sequence n) { return ^^{ int \(n) = 1; }; }
mk!(zz);
// CHECK: [[# @LINE - 1]]:1:{[[# @LINE - 1]]:1-[[# @LINE - 1]]:8}: remark: macro invocation status=0

// Keep this block last. pick<1> and pick<2> are instantiated at the end of
// the file, so an invocation written after it would be evaluated before them.
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2)
    (void)mx::__error(ts[0], "two refused");
  return ^^{ 1 };
}
template <int N> int pick() { return dep!(N, tok); }
// CHECK: [[# @LINE - 1]]:38:{{.*}}: remark: macro invocation status=3 expansion=[[#E3:]]
int i = pick<1>();
int j = pick<2>();
// CHECK: [[# @LINE - 4]]:38:{{.*}}: remark: macro invocation status=0 expansion=[[#E3 + 1]]
// CHECK: error: two refused
// CHECK: [[# @LINE - 6]]:38:{{.*}}: remark: macro invocation status=1 expansion=[[#E3 + 2]]
// FLAG: remark: macro invocation status=0
#endif
