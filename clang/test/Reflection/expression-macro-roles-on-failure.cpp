// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role %s 2>&1 | FileCheck %s --implicit-check-not='remark: macro'
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Rmacro-role -Xclang -code-completion-at=%s:72:28 %s -o - 2>&1 | FileCheck %s --check-prefix=COMPL --implicit-check-not='macro completion'

// K2: the roles of an expansion that reported a located error, and whose body
// returned, are delivered after the located diagnostics. Completion
// candidates are not.

#include <__meta/token_locations.h>
#include <debugging>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro fail_role(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  (void)mx::__error(ts[0], "reported");
  return ^^{ 0 };
}
int a = fail_role!(tok); // expected-error {{reported}}
// CHECK: error: reported
// CHECK: expression-macro-roles-on-failure.cpp:[[# @LINE - 2]]:20: remark: macro role kind=13 modifiers=0 expansion=

// The body does not return: nothing is delivered.
__macro no_return(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  (void)mx::__error(ts[0], "no return");
  int zero = static_cast<int>(ts.size() - ts.size());
  int boom = 1 / zero;
  (void)boom;
  return ^^{ 0 };
}
int b = no_return!(tok2); // expected-error {{no return}}

// A declined expansion without a located error keeps today's behaviour.
__macro declined(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  std::constexpr_error_str("tag", "declined");
  return ^^{ 0 };
}
int c = declined!(tok3); // expected-error {{expression macro 'declined' reported an error}} expected-note@* {{constexpr message with tag}} expected-note@* 2 {{in call to}}

// A role at the spelled token even through a user macro.
#define ID(x) x
int z = ID(fail_role!(tok4)); // expected-error {{reported}}
// CHECK: expression-macro-roles-on-failure.cpp:[[# @LINE - 1]]:23: remark: macro role kind=13 modifiers=0 expansion=

// Order: located warning, note and error, then the role.
__macro ordered(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::variable);
  (void)mx::__warning(ts[0], "warned");
  (void)mx::__note(ts[0], "noted");
  (void)mx::__error(ts[0], "ordered error");
  return ^^{ 0 };
}
int d = ordered!(tok5); // expected-warning {{warned}} expected-note {{noted}} expected-error {{ordered error}}
// CHECK: warning: warned
// CHECK: note: noted
// CHECK: error: ordered error
// CHECK: remark: macro role kind=0 modifiers=0 expansion=

// Completion: the candidate of a failed expansion is not delivered.
__macro complete_fail(token_sequence ts) {
  if (mx::__is_completion(ts[0])) {
    (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
    (void)mx::__complete(ts[0], "hx_leak", "leak", mx::__completion_kind::text);
    (void)mx::__error(ts[0], "failed completion");
  }
  return ^^{ 0 };
}
void test() {
  (void)complete_fail!(hx_leak);
}
// COMPL: failed completion
// COMPL: macro role kind=13
