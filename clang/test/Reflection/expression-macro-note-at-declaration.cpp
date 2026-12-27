// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -DVERIFY -Xclang -verify %s
// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -DVERIFY -fdiagnostics-print-source-range-info %s 2>&1 | FileCheck %s --check-prefix=WHERE
// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -DKINDS -Xclang -verify %s

// K8: mx::__note(info, message) attaches a note to the declaration a
// reflection designates, so a macro can point at a member and not only at a
// token. A reflection without a declaration, or of a declaration without a
// source location, places nothing and returns false.

#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

#if defined(VERIFY)
namespace lib { struct users { int age; }; }
__macro check(token_sequence ts) {
  (void)mx::__error(ts[0], "cannot compare column 'age'");
  (void)mx::__note(^^lib::users::age, "column 'age' declared as 'int'");
  return ^^{ 0 };
}
int x = check!(age); // expected-error {{cannot compare column 'age'}} expected-note@-6 {{column 'age' declared as 'int'}}
// WHERE: expression-macro-note-at-declaration.cpp:[[# @LINE - 7]]:36: note: column 'age' declared as 'int'

// A declaration without a source location (a builtin typedef) has no place
// for the note: nothing is recorded, and the note is not moved to the
// invocation.
__macro check_builtin(token_sequence ts) {
  (void)mx::__error(ts[0], "cannot use a builtin type");
  (void)mx::__note(^^__int128_t, "builtin typedef here");
  return ^^{ 0 };
}
int y = check_builtin!(t); // expected-error {{cannot use a builtin type}}

#elif defined(KINDS)
// A type without a declaration, a value, the global namespace and a
// declaration without a source location.
__macro kinds(token_sequence ts) {
  unsigned results = 0;
  results |= unsigned(mx::__note(^^int, "x")) << 0;
  results |= unsigned(mx::__note(std::meta::reflect_constant(3), "x")) << 1;
  results |= unsigned(mx::__note(^^::, "x")) << 2;
  results |= unsigned(mx::__note(^^__int128_t, "x")) << 3;
  return ^^{ \(std::meta::reflect_constant(results)) };
}
static_assert(kinds!(a) == 0u); // expected-no-diagnostics
#endif
