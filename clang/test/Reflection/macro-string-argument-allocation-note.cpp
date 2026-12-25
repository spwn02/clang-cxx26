// RUN: not %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -ferror-limit=0 %s 2>&1 | FileCheck %s --implicit-check-not='not deallocated'

// std::meta::id, str_lit and tokenize accept integer and character arguments.
// Evaluating one used the entry point of a top-level evaluation, which ends in
// CheckMemoryLeaks on the enclosing evaluation: a container that the calling
// macro body still holds was reported as an allocation "not deallocated", as
// a stray note after a located error, and in place of the real reason when the
// body fails later.

#include <__meta/token_locations.h>
#include <vector>
using std::meta::token_sequence;
namespace mx = std::meta::__x;

// The diagnostic fix-it type is laid out before the invocation, so that no
// ignored -Wpadded warning suppresses the notes that follow.
consteval mx::__diagnostic_fixit copy(const mx::__diagnostic_fixit &f) {
  return f;
}

// A located error, with an integer argument while a container is alive.
__macro located(token_sequence ts) {
  std::vector<int> live{1, 2, 3};
  (void)mx::__error(ts[0], "reported");
  const auto name = std::meta::id("v", live.size(), "_");
  (void)name;
  return ^^{};
}

// The body fails for another reason after such a call.
__macro later_failure(token_sequence ts) {
  std::vector<int> live{1, 2, 3};
  const auto name = std::meta::id("v", live.size(), "_");
  (void)name;
  int *p = nullptr;
  return *p == 0 ? ^^{} : ^^{};
}

// A character argument.
__macro character(token_sequence ts) {
  std::vector<int> live{1, 2, 3};
  const auto name = std::meta::id("v", 'x');
  (void)name;
  int *p = nullptr;
  return *p == 0 ? ^^{} : ^^{};
}

int x = nosuch;
// CHECK: error: use of undeclared identifier 'nosuch'
located!(bad);
// CHECK: error: reported
later_failure!(bad);
// CHECK: error: expression macro 'later_failure' did not produce a token sequence
// CHECK: note: dereferencing a null pointer is not allowed in a constant expression
character!(bad);
// CHECK: error: expression macro 'character' did not produce a token sequence
// CHECK: note: dereferencing a null pointer is not allowed in a constant expression
