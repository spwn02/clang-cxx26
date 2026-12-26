// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DVERIFY -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-record -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro hover'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DTRUNC -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=TRUNC --implicit-check-not='remark: macro hover'
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -DBYTES -Rmacro-record %s 2>&1 | FileCheck %s --check-prefix=BYTES --implicit-check-not='remark: macro hover'

// K9: mx::__hover records hover text for a token (or the tokens first..last)
// as a macro hover record (-Rmacro-record): the text, the expansion id, and
// the tokens' extent in the file. A text over 4096 bytes is cut on a UTF-8
// boundary. Hovers are delivered as references are (K2): on success, and
// after located errors when the body returned. One evaluation emits at most
// 1024 hovers and 256 KiB of hover text.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

namespace lib { int target = 1; }

#if defined(VERIFY)
// Outside a macro body a hover is a located diagnostic out of place.
constexpr auto q = ^^{ zz };
static_assert(mx::__hover(q[0], "x")); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}
// expected-error@* {{located macro diagnostics are only valid in an expression-macro body}}

// A text that is not a constant string is a located error at the token.
char runtime_text[] = "x";
__macro bad_text(token_sequence ts) {
  (void)mx::__hover(ts[0], std::string_view(runtime_text, 1));
  return ^^{ 0 };
}
int bt = bad_text!(tok); // expected-error {{macro hover text argument is not a constant string}}

#elif defined(TRUNC)
// 1025 hovers in one evaluation: 1024 are emitted, and the invocation record
// says records were dropped.
__macro many(token_sequence ts) {
  for (int i = 0; i != 1025; ++i)
    (void)mx::__hover(ts[0], "h");
  return ^^{ 0 };
}
int big = many!(tok);
// TRUNC-COUNT-1024: remark: macro hover text=h expansion=
// TRUNC: remark: macro invocation status=0 expansion=[[#]] truncated=1

#elif defined(BYTES)
// 65 hovers of 4096 bytes: 64 of them make the 262,144 bytes of the cap, so
// the 65th is dropped, and the invocation record says so.
__macro heavy(token_sequence ts) {
  char text[4096] = {};
  for (int i = 0; i != 4096; ++i)
    text[i] = 'b';
  for (int i = 0; i != 65; ++i)
    (void)mx::__hover(ts[0], std::string_view(text, 4096));
  return ^^{ 0 };
}
int heavy_use = heavy!(tok);
// BYTES-COUNT-64: remark: macro hover text=bbbb
// BYTES: remark: macro invocation status=0 expansion=[[#]] truncated=1

#else
__macro hov(token_sequence ts) {
  (void)mx::__hover(ts[0], ts[1], "outer\nsecond line");
  (void)mx::__hover(ts[1], "inner √ x² − 1");
  return ^^{ 0 };
}
int h1 = hov!(alpha beta);
// CHECK: [[# @LINE - 1]]:15:{[[# @LINE - 1]]:15-[[# @LINE - 1]]:25}: remark: macro hover text=outer
// CHECK-NEXT: second line expansion=[[#H:]] [-Rmacro-record]
// CHECK: [[# @LINE - 3]]:21:{[[# @LINE - 3]]:21-[[# @LINE - 3]]:25}: remark: macro hover text=inner √ x² − 1 expansion=[[#H]]
// CHECK: [[# @LINE - 4]]:10:{[[# @LINE - 4]]:10-[[# @LINE - 4]]:26}: remark: macro invocation status=0 expansion=[[#H]] truncated=0

// A text of 4097 bytes, 4095 'a' and a two-byte 'é', is cut to the 4095 'a':
// the 'é' is not split.
__macro long_text(token_sequence ts) {
  char text[4097] = {};
  for (int i = 0; i != 4095; ++i)
    text[i] = 'a';
  text[4095] = "é"[0];
  text[4096] = "é"[1];
  (void)mx::__hover(ts[0], std::string_view(text, 4097));
  return ^^{ 0 };
}
int l1 = long_text!(tok);
// CHECK: [[# @LINE - 1]]:21:{[[# @LINE - 1]]:21-[[# @LINE - 1]]:24}: remark: macro hover text={{(a{255}){16}(a{15})}} expansion=[[#L1:]] [-Rmacro-record]
// CHECK: [[# @LINE - 2]]:10:{[[# @LINE - 2]]:10-[[# @LINE - 2]]:25}: remark: macro invocation status=0 expansion=[[#L1]] truncated=0

// An empty text, and tokens with no single file extent (their ends are in two
// arguments of a preprocessor macro), record nothing and return false.
__macro empty_text(token_sequence ts) {
  return ^^{ \(std::meta::reflect_constant(mx::__hover(ts[0], ""))) };
}
static_assert(!empty_text!(t));
__macro split(token_sequence ts) {
  return ^^{ \(std::meta::reflect_constant(mx::__hover(ts[0], ts[1], "x"))) };
}
#define PAIR(a, b) split!(a b)
static_assert(!PAIR(alpha, beta));

// Within one expansion, references come before hovers, whatever order the
// body recorded them in.
__macro hov_ref(token_sequence ts) {
  (void)mx::__hover(ts[0], "after the reference");
  (void)mx::__refers_to(ts[0], ^^lib::target);
  return ^^{ 0 };
}
int o1 = hov_ref!(target);
// CHECK: [[# @LINE - 1]]:19:{[[# @LINE - 1]]:19-[[# @LINE - 1]]:25}: remark: macro reference entity='lib::target' rename=0 expansion=[[#O1:]]
// CHECK: [[# @LINE - 2]]:19:{[[# @LINE - 2]]:19-[[# @LINE - 2]]:25}: remark: macro hover text=after the reference expansion=[[#O1]]
// CHECK: [[# @LINE - 3]]:10:{[[# @LINE - 3]]:10-[[# @LINE - 3]]:26}: remark: macro invocation status=0 expansion=[[#O1]] truncated=0

// K2: after a located error, the body returned: the hover is delivered after
// the error.
__macro hov_fail(token_sequence ts) {
  (void)mx::__hover(ts[0], "delivered");
  (void)mx::__error(ts[0], "reported");
  return ^^{ 0 };
}
int d1 = hov_fail!(tok);
// CHECK: [[# @LINE - 1]]:20: error: reported
// CHECK: [[# @LINE - 2]]:20:{[[# @LINE - 2]]:20-[[# @LINE - 2]]:23}: remark: macro hover text=delivered expansion=[[#D1:]]
// CHECK: [[# @LINE - 3]]:10:{[[# @LINE - 3]]:10-[[# @LINE - 3]]:24}: remark: macro invocation status=1 expansion=[[#D1]] truncated=0

// The body does not return: nothing but the invocation record is delivered.
__macro hov_no_return(token_sequence ts) {
  (void)mx::__hover(ts[0], "not delivered");
  (void)mx::__error(ts[0], "no return");
  int zero = static_cast<int>(ts.size() - ts.size());
  int boom = 1 / zero;
  (void)boom;
  return ^^{ 0 };
}
int d2 = hov_no_return!(tok2);
// CHECK: [[# @LINE - 1]]:25: error: no return
// CHECK: [[# @LINE - 2]]:10:{[[# @LINE - 2]]:10-[[# @LINE - 2]]:30}: remark: macro invocation status=2

// Two expansions of one invocation disagree, and one of them failed: two
// hovers with one extent and different texts. Keep this block last. pick<1>
// and pick<2> are instantiated at the end of the file, so an invocation
// written after it would be evaluated before them.
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2) {
    (void)mx::__hover(ts[0], "two");
    (void)mx::__error(ts[0], "two refused");
  } else {
    (void)mx::__hover(ts[0], "one");
  }
  return ^^{ 1 };
}
template <int N> int pick() { return dep!(N, tok); }
// CHECK: [[# @LINE - 1]]:38:{[[# @LINE - 1]]:38-[[# @LINE - 1]]:50}: remark: macro invocation status=3 expansion=[[#E:]]
int i = pick<1>();
int j = pick<2>();
// CHECK: [[# @LINE - 4]]:46:{[[# @LINE - 4]]:46-[[# @LINE - 4]]:49}: remark: macro hover text=one expansion=[[#E + 1]]
// CHECK: [[# @LINE - 5]]:38:{[[# @LINE - 5]]:38-[[# @LINE - 5]]:50}: remark: macro invocation status=0 expansion=[[#E + 1]]
// CHECK: [[# @LINE - 6]]:46: error: two refused
// CHECK: [[# @LINE - 7]]:46:{[[# @LINE - 7]]:46-[[# @LINE - 7]]:49}: remark: macro hover text=two expansion=[[#E + 2]]
// CHECK: [[# @LINE - 8]]:38:{[[# @LINE - 8]]:38-[[# @LINE - 8]]:50}: remark: macro invocation status=1 expansion=[[#E + 2]]
#endif
