// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// A located note belongs to the located error or warning that its macro body
// reported before it. A note without one (a lone note) is an ordinary note of
// the diagnostic reported before the invocation: it is printed after that
// diagnostic when it is shown and dropped when it is not, so it never appears
// in place of a hidden diagnostic.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro lone(token_sequence ts) {
  (void)mx::__note(ts[0], "lone note");
  return ^^{ 0 };
}

// After a diagnostic that is shown. This is the first located note of the
// file, so evaluating it also lays out the type of its fix-it, which reports a
// -Wpadded check that is not shown: what the evaluation itself reports does not
// count. (The declaration keeps the #warning after the checks of the body above,
// which report default-off warnings when the parser looks past its brace.)
using separator = int;
// expected-warning@+1 {{shown}}
#warning shown
int a = lone!(t); // expected-note {{lone note}}

// After a diagnostic that is not shown.
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-W#warnings"
#warning hidden
int b = lone!(u);
#pragma clang diagnostic pop

// The note comes before the error of its body: it is not the error's, and the
// diagnostic reported before the invocation (the hidden warning) is not shown.
__macro note_first(token_sequence ts) {
  (void)mx::__note(ts[0], "early note");
  (void)mx::__error(ts[1], "late error");
  (void)mx::__note(ts[1], "the error's note");
  return ^^{ 0 };
}
int c = note_first!(v w); // expected-error {{late error}} expected-note {{the error's note}}
