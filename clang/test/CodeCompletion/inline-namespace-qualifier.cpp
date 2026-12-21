// Names found through an inline namespace are not spelled with the inline
// namespace, however deep: std::meta::punctuator::left_brace, not
// std::__1::meta::__reflection_v2::punctuator::left_brace. The members of an
// inline namespace are found through the enclosing namespace, so the shorter
// spelling is valid, and it is what is inserted into the user's file.

namespace std {
inline namespace __1 {
namespace meta {
inline namespace __reflection_v2 {
enum class punctuator { left_brace, left_paren, right_brace };
enum class op { plus, minus };
} // namespace __reflection_v2
} // namespace meta
} // namespace __1
} // namespace std

namespace app {
using namespace std::meta;

bool is(punctuator p);

bool preferred() {
  return is(left);
  // RUN: %clang_cc1 -fsyntax-only -std=c++20 -code-completion-at=%s:%(line-1):17 %s -o - | FileCheck -check-prefix=CHECK-PREFERRED %s
  // CHECK-PREFERRED: left_brace : [#std::meta::punctuator#]std::meta::punctuator::left_brace
  // CHECK-PREFERRED: left_paren : [#std::meta::punctuator#]std::meta::punctuator::left_paren
  // CHECK-PREFERRED-NOT: __1
  // CHECK-PREFERRED-NOT: __reflection_v2
}

int switched(punctuator p) {
  switch (p) {
  case left
  // RUN: %clang_cc1 -fsyntax-only -std=c++20 -code-completion-at=%s:%(line-1):12 %s -o - | FileCheck -check-prefix=CHECK-CASE %s
  // CHECK-CASE: left_brace : [#std::meta::punctuator#]std::meta::punctuator::left_brace
  // CHECK-CASE-NOT: __1
  // CHECK-CASE-NOT: __reflection_v2
  }
  return 0;
}
} // namespace app

namespace N {
inline namespace I {
int shadowed;
int only_inline;
} // namespace I
} // namespace N
using namespace N;

// A name that a closer one hides is offered with the qualifier that finds it.
void hidden() {
  int shadowed;
  shad
  // RUN: %clang_cc1 -fsyntax-only -std=c++20 -code-completion-at=%s:%(line-1):7 %s -o - | FileCheck -check-prefix=CHECK-HIDDEN %s
  // CHECK-HIDDEN: shadowed : [#int#]shadowed
  // CHECK-HIDDEN: shadowed (Hidden) : [#int#]N::shadowed
}

// An inline namespace that is all there is to spell is still spelled.
namespace M {
inline namespace J {
int only_here;
} // namespace J
void g() {
  int only_here;
  only_h
  // RUN: %clang_cc1 -fsyntax-only -std=c++20 -code-completion-at=%s:%(line-1):9 %s -o - | FileCheck -check-prefix=CHECK-ONLY %s
  // CHECK-ONLY: only_here (Hidden) : [#int#]J::only_here
}
} // namespace M
