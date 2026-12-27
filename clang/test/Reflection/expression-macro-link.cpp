// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro link'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions %s 2>&1 | FileCheck %s --check-prefix=OFF --implicit-check-not='remark:'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DTRUNC -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=TRUNC --implicit-check-not='remark: macro link'

// K4: mx::__link(use, def) records that the token use is a use of the
// DSL-local name that the token def defines, as a macro link record
// (-Rmacro-record): the expansion id, and the extents of the two tokens in
// the file, the use first. Links are delivered as references are (K2): on
// success, and after located errors when the body returned. One evaluation
// emits at most 4096 links. The compiler checks neither the spelling of the
// tokens nor that they belong to the invocation; clangd does.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

#define ID(x) (x)
#define BODY_TOK body
#define PAIR(a, b) lnk!(a b)

#ifdef TRUNC
// 4097 links in one evaluation: 4096 are emitted, and the invocation record
// says records were dropped.
__macro many_links(token_sequence ts) { for (int i = 0; i != 4097; ++i) (void)mx::__link(ts[1], ts[0]); return ^^{ 0 }; }
int big = many_links!(def use);
// TRUNC-COUNT-4096: [[# @LINE - 1]]:27: remark: macro link expansion=[[#]]
// TRUNC: remark: macro invocation status=0 expansion=[[#]] truncated=1
#else
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 0 }; }
int l1 = lnk!(def use);
// CHECK: [[# @LINE - 1]]:19:{[[# @LINE - 1]]:19-[[# @LINE - 1]]:22}{[[# @LINE - 1]]:15-[[# @LINE - 1]]:18}: remark: macro link expansion=[[#L1:]] [-Rmacro-record]
// CHECK: remark: macro invocation status=0 expansion=[[#L1]] truncated=0
// A token in a preprocessor macro argument is recorded where it is spelled.
int l2 = ID(lnk!(def use));
// CHECK: [[# @LINE - 1]]:22:{[[# @LINE - 1]]:22-[[# @LINE - 1]]:25}{[[# @LINE - 1]]:18-[[# @LINE - 1]]:21}: remark: macro link

// K2: after a located error, the body returned: the link is delivered after
// the error.
__macro lnk_err(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__error(ts[0], "link reported"); return ^^{ 0 }; }
int l3 = lnk_err!(def use); // expected-error {{link reported}}
// CHECK: error: link reported
// CHECK: [[# @LINE - 2]]:23:{[[# @LINE - 2]]:23-[[# @LINE - 2]]:26}{[[# @LINE - 2]]:19-[[# @LINE - 2]]:22}: remark: macro link expansion=[[#L3:]]
// CHECK: remark: macro invocation status=1 expansion=[[#L3]]
// OFF: error: link reported

// The body does not return: nothing but the invocation record is delivered.
__macro lnk_noreturn(token_sequence ts) {
  (void)mx::__link(ts[1], ts[0]);
  (void)mx::__error(ts[0], "no return");
  int zero = static_cast<int>(ts.size() - ts.size());
  int boom = 1 / zero;
  (void)boom;
  return ^^{ 0 };
}
int l4 = lnk_noreturn!(def use); // expected-error {{no return}}
// CHECK: error: no return
// CHECK: [[# @LINE - 2]]:10:{{.*}}: remark: macro invocation status=2

// __link returns true when it records a link. A token from a macro body, or
// the same token at both ends, records nothing and returns false.
__macro link_result(token_sequence ts) { return mx::__link(ts[1], ts[0]) ? ^^{ 1 } : ^^{ 0 }; }
static_assert(link_result!(a a) == 1);
// CHECK: [[# @LINE - 1]]:30:{[[# @LINE - 1]]:30-[[# @LINE - 1]]:31}{[[# @LINE - 1]]:28-[[# @LINE - 1]]:29}: remark: macro link
static_assert(link_result!(BODY_TOK a) == 0);
__macro self_link(token_sequence ts) { return mx::__link(ts[0], ts[0]) ? ^^{ 1 } : ^^{ 0 }; }
static_assert(self_link!(a) == 0);

// A definition from a quote in the macro's own body has a file position: the
// compiler records the link (clangd drops it, since that end is outside the
// invocation).
__macro body_link(token_sequence ts) { constexpr auto q = ^^{ zz }; return mx::__link(ts[0], q[0]) ? ^^{ 1 } : ^^{ 0 }; }
static_assert(body_link!(a) == 1);
// CHECK: [[# @LINE - 1]]:26:{[[# @LINE - 1]]:26-[[# @LINE - 1]]:27}{[[# @LINE - 2]]:63-[[# @LINE - 2]]:65}: remark: macro link

// An invocation in a #define body: each end maps to the spelling of its own
// argument, but the invocation has no record (its extent is in the macro
// body).
int l5 = PAIR(def, use);
// CHECK: [[# @LINE - 1]]:20:{[[# @LINE - 1]]:20-[[# @LINE - 1]]:23}{[[# @LINE - 1]]:15-[[# @LINE - 1]]:18}: remark: macro link
// CHECK-NOT: remark: macro invocation

// Outside a macro body a link is a located diagnostic out of place.
constexpr auto q2 = ^^{ zz yy };
static_assert(mx::__link(q2[1], q2[0])); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}
// expected-error@* {{located macro diagnostics are only valid in an expression-macro body}}

// Two expansions of one invocation disagree, and one of them failed: the two
// links have one use and different definitions. Keep this block last:
// pick_link<1> and pick_link<2> are instantiated at the end of the file.
__macro dep_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
  (void)mx::__link(ts[2], two ? ts[1] : ts[0]);
  if (two)
    (void)mx::__error(ts[0], "two refused");
  return ^^{ 1 };
}
template <int N> int pick_link() { return dep_link!(N, a b a); } // expected-error {{two refused}}
// CHECK: [[# @LINE - 1]]:43:{{.*}}: remark: macro invocation status=3 expansion=[[#D:]]
int p1 = pick_link<1>();
int p2 = pick_link<2>(); // expected-note {{in instantiation of function template specialization 'pick_link<2>' requested here}}
// CHECK: [[# @LINE - 4]]:60:{[[# @LINE - 4]]:60-[[# @LINE - 4]]:61}{[[# @LINE - 4]]:56-[[# @LINE - 4]]:57}: remark: macro link expansion=[[#D + 1]]
// CHECK: remark: macro invocation status=0 expansion=[[#D + 1]]
// CHECK: error: two refused
// CHECK: [[# @LINE - 7]]:60:{[[# @LINE - 7]]:60-[[# @LINE - 7]]:61}{[[# @LINE - 7]]:58-[[# @LINE - 7]]:59}: remark: macro link expansion=[[#D + 2]]
// CHECK: remark: macro invocation status=1 expansion=[[#D + 2]]
#endif
