// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -fno-caret-diagnostics %s 2>&1 | FileCheck %s --implicit-check-not='remark:'

// Without -Rmacro-record the invocation records are not emitted at all, so
// they cannot take the notes of an earlier diagnostic. An invocation written
// in an argument that the outer macro interpolates maps to the file and has a
// record; the outer macro's "in expansion of" note, emitted after its
// expansion is parsed, still follows the error it belongs to, whatever the
// inner invocation's status.

#include <__meta/token_locations.h>
#include <debugging>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro wrap(token_sequence ts) { return ^^{ \(ts) + 1 }; }

// Status 2.
__macro inner(token_sequence ts) { std::constexpr_error_str("tag", "no"); return ^^{ 0 }; }
int v = wrap!(inner!(x));
// CHECK: :[[# @LINE - 1]]:21: error: expression macro 'inner' reported an error
// CHECK-NEXT: note: constexpr message with tag 'tag': no
// CHECK-NEXT: note: in call to 'constexpr_error_str(
// CHECK-NEXT: note: in call to 'inner(
// CHECK-NEXT: :[[# @LINE - 5]]:14: note: in expansion of expression macro 'wrap'

// Status 1.
__macro inner_loc(token_sequence ts) { (void)mx::__error(ts[0], "located"); return ^^{ 0 }; }
int w = wrap!(inner_loc!(x));
// CHECK: :[[# @LINE - 1]]:26: error: located
// CHECK-NEXT: :[[# @LINE - 2]]:14: note: in expansion of expression macro 'wrap'

// Status 2, in a preprocessor macro argument.
#define PP(e) (e)
int z = PP(wrap!(inner!(x)));
// CHECK: :[[# @LINE - 1]]:24: error: expression macro 'inner' reported an error
// CHECK-NEXT: note: constexpr message with tag 'tag': no
// CHECK-NEXT: note: in call to 'constexpr_error_str(
// CHECK-NEXT: note: in call to 'inner(
// CHECK-NEXT: :[[# @LINE - 5]]:17: note: in expansion of expression macro 'wrap'

// Status 0: the inner invocation expands; the outer expansion has the error.
__macro ok(token_sequence ts) { return ^^{ 1 }; }
__macro wrap_bad(token_sequence ts) { return ^^{ no_such_name + \(ts) }; }
int u = wrap_bad!(ok!(x));
// CHECK: :[[# @LINE - 1]]:9: error: use of undeclared identifier 'no_such_name'
// CHECK-NEXT: note: expanded from macro 'wrap_bad'
// CHECK-NEXT: :[[# @LINE - 3]]:18: note: in expansion of expression macro 'wrap_bad'
