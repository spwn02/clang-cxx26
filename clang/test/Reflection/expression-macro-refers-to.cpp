// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DVERIFY -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro reference'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DTRUNC -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=TRUNC --implicit-check-not='remark: macro reference'

// K3: mx::__refers_to records that a token (or the tokens first..last) means
// the entity a reflection designates, as a macro reference record
// (-Rmacro-record): the entity, whether renaming the entity renames the
// tokens, the expansion id, and the tokens' extent in the file. References
// are delivered as roles are (K2): on success, and after located errors when
// the body returned.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

#define ID(x) x

namespace lib { int target = 1; struct widget {}; template <class T> struct box {}; namespace inner {} }

#if defined(VERIFY)
// Outside a macro body a reference is a located diagnostic out of place.
constexpr auto q = ^^{ zz };
static_assert(mx::__refers_to(q[0], ^^lib::target)); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}
// expected-error@* {{located macro diagnostics are only valid in an expression-macro body}}

#elif defined(TRUNC)
// 4097 references in one evaluation: 4096 are emitted, and the invocation
// record says records were dropped.
__macro many(token_sequence ts) {
  for (int i = 0; i != 4097; ++i)
    (void)mx::__refers_to(ts[0], ^^lib::target);
  return ^^{ 0 };
}
int big = many!(target);
// TRUNC-COUNT-4096: remark: macro reference entity='lib::target'
// TRUNC: remark: macro invocation status=0 expansion=[[#]] truncated=1

#else
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^lib::target); return ^^{ 0 }; }
int r1 = ref!(target);
// CHECK: [[# @LINE - 1]]:15:{[[# @LINE - 1]]:15-[[# @LINE - 1]]:21}: remark: macro reference entity='lib::target' rename=0 expansion=[[#R1:]] [-Rmacro-record]
// CHECK: remark: macro invocation status=0 expansion=[[#R1]] truncated=0
__macro ref_range(token_sequence ts) { (void)mx::__refers_to(ts[0], ts[1], ^^lib::widget, true); return ^^{ 0 }; }
int r2 = ref_range!(target other);
// CHECK: [[# @LINE - 1]]:21:{[[# @LINE - 1]]:21-[[# @LINE - 1]]:33}: remark: macro reference entity='lib::widget' rename=1

// What a reflection designates: a template, a namespace, a parameter, a
// variable (and a type with a declaration, above) are recorded; a type
// without a declaration, the global namespace and a value record nothing and
// return false.
void f(int p);
__macro kinds(token_sequence ts) {
  int n = 0;
  n += mx::__refers_to(ts[0], ^^lib::box);
  n += mx::__refers_to(ts[0], ^^lib::inner);
  n += mx::__refers_to(ts[0], std::meta::parameters_of(^^f)[0]);
  n += mx::__refers_to(ts[0], ^^lib::target);
  n += mx::__refers_to(ts[0], ^^int);
  n += mx::__refers_to(ts[0], ^^::);
  n += mx::__refers_to(ts[0], std::meta::reflect_constant(3));
  return ^^{ \(std::meta::reflect_constant(n)) };
}
static_assert(kinds!(t) == 4);
// CHECK: [[# @LINE - 1]]:22:{[[# @LINE - 1]]:22-[[# @LINE - 1]]:23}: remark: macro reference entity='lib::box' rename=0 expansion=[[#K:]]
// CHECK: [[# @LINE - 2]]:22:{[[# @LINE - 2]]:22-[[# @LINE - 2]]:23}: remark: macro reference entity='lib::inner' rename=0 expansion=[[#K]]
// CHECK: [[# @LINE - 3]]:22:{[[# @LINE - 3]]:22-[[# @LINE - 3]]:23}: remark: macro reference entity='p' rename=0 expansion=[[#K]]
// CHECK: [[# @LINE - 4]]:22:{[[# @LINE - 4]]:22-[[# @LINE - 4]]:23}: remark: macro reference entity='lib::target' rename=0 expansion=[[#K]]
// CHECK: [[# @LINE - 5]]:15:{[[# @LINE - 5]]:15-[[# @LINE - 5]]:24}: remark: macro invocation status=0 expansion=[[#K]] truncated=0

// K2: after a located error, the body returned: the reference is delivered
// after the error.
__macro ref_fail(token_sequence ts) {
  (void)mx::__refers_to(ts[0], ^^lib::target);
  (void)mx::__error(ts[0], "reported");
  return ^^{ 0 };
}
int d1 = ref_fail!(tok);
// CHECK: [[# @LINE - 1]]:20: error: reported
// CHECK: [[# @LINE - 2]]:20:{[[# @LINE - 2]]:20-[[# @LINE - 2]]:23}: remark: macro reference entity='lib::target' rename=0 expansion=[[#D1:]]
// CHECK: [[# @LINE - 3]]:10:{[[# @LINE - 3]]:10-[[# @LINE - 3]]:24}: remark: macro invocation status=1 expansion=[[#D1]] truncated=0

// The body does not return: nothing but the invocation record is delivered.
__macro ref_no_return(token_sequence ts) {
  (void)mx::__refers_to(ts[0], ^^lib::target);
  (void)mx::__error(ts[0], "no return");
  int zero = static_cast<int>(ts.size() - ts.size());
  int boom = 1 / zero;
  (void)boom;
  return ^^{ 0 };
}
int d2 = ref_no_return!(tok2);
// CHECK: [[# @LINE - 1]]:25: error: no return
// CHECK: [[# @LINE - 2]]:10:{[[# @LINE - 2]]:10-[[# @LINE - 2]]:30}: remark: macro invocation status=2

// A token in a preprocessor macro argument is recorded where it is spelled.
int r3 = ID(ref!(target));
// CHECK: [[# @LINE - 1]]:18:{[[# @LINE - 1]]:18-[[# @LINE - 1]]:24}: remark: macro reference entity='lib::target' rename=0 expansion=[[#R3:]]
// CHECK: [[# @LINE - 2]]:13:{[[# @LINE - 2]]:13-[[# @LINE - 2]]:25}: remark: macro invocation status=0 expansion=[[#R3]]

// The ends are in different arguments: no extent, so no reference (and no
// invocation record, since the invocation is in a macro body).
#define PAIR(a, b) ref_range!(a b)
static_assert(PAIR(target, other) == 0);
// CHECK-NOT: remark: macro invocation

// A comment of more than 50 bytes puts the two tokens of one argument in two
// source location entries; they still have one extent.
int r4 = ID(ref_range!(target /* a comment of more than fifty characters, so the run splits */ other));
// CHECK: [[# @LINE - 1]]:24:{[[# @LINE - 1]]:24-[[# @LINE - 1]]:101}: remark: macro reference entity='lib::widget' rename=1 expansion=[[#R4:]]
// CHECK: [[# @LINE - 2]]:13:{[[# @LINE - 2]]:13-[[# @LINE - 2]]:102}: remark: macro invocation status=0 expansion=[[#R4]]

// Two expansions of one invocation disagree, and one of them failed: two
// references with one extent and different entities. Keep this block last.
// pick<1> and pick<2> are instantiated at the end of the file, so an
// invocation written after it would be evaluated before them.
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2) {
    (void)mx::__refers_to(ts[0], ^^lib::widget);
    (void)mx::__error(ts[0], "two refused");
  } else {
    (void)mx::__refers_to(ts[0], ^^lib::target);
  }
  return ^^{ 1 };
}
template <int N> int pick() { return dep!(N, tok); }
// CHECK: [[# @LINE - 1]]:38:{[[# @LINE - 1]]:38-[[# @LINE - 1]]:50}: remark: macro invocation status=3 expansion=[[#E:]]
int i = pick<1>();
int j = pick<2>();
// CHECK: [[# @LINE - 4]]:46:{[[# @LINE - 4]]:46-[[# @LINE - 4]]:49}: remark: macro reference entity='lib::target' rename=0 expansion=[[#E + 1]]
// CHECK: [[# @LINE - 5]]:38:{[[# @LINE - 5]]:38-[[# @LINE - 5]]:50}: remark: macro invocation status=0 expansion=[[#E + 1]]
// CHECK: [[# @LINE - 6]]:46: error: two refused
// CHECK: [[# @LINE - 7]]:46:{[[# @LINE - 7]]:46-[[# @LINE - 7]]:49}: remark: macro reference entity='lib::widget' rename=0 expansion=[[#E + 2]]
// CHECK: [[# @LINE - 8]]:38:{[[# @LINE - 8]]:38-[[# @LINE - 8]]:50}: remark: macro invocation status=1 expansion=[[#E + 2]]
#endif
