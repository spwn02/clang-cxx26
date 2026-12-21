// Completing right after the pattern of a match case, where checking the
// pattern calls the type's alternative_traits::get. That function has a
// deduced return type, so the call instantiates its body at once, and the body
// invokes an expression macro. The macro is expanded while the parser's current
// token is the code-completion token. Entering the expansion's token stream
// must step over that token and not complete (and cut parsing off) inside the
// expansion: that completed in the wrong place (so the list was produced twice,
// once for the expansion and once for the match), and left the stream on the
// preprocessor's stack with its tokens freed, which the parser read again and
// crashed on.
//
// RUN: %clang_cc1 -std=c++29 -I %S/../Reflection/Inputs -fsyntax-only -code-completion-at=%s:56:29 %s -o - | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -I %S/../Reflection/Inputs -fsyntax-only -code-completion-at=%s:56:28 %s -o - | FileCheck %s
#include "token-sequence.h"

namespace std {
class type_info {
public:
  bool operator==(const type_info &) const;
};

template <class T> struct alternative_traits;

struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;

  consteval alternative_info(decltype(^^int) info = {}, bool empty = false)
      : info(info), empty(empty) {}
};
} // namespace std

__macro same(auto &&x) { return ^^{ \(x) }; }

struct Choice {
  unsigned state;
  int integer;
  double real;
};

template <> struct std::alternative_traits<Choice> {
  static constexpr alternative_info alternatives[] = {^^int, ^^double};
  static constexpr bool has_residual_states = false;
  static constexpr __SIZE_TYPE__ index(const Choice &c) noexcept { return c.state; }

  template <__SIZE_TYPE__ I, class Self>
  static constexpr decltype(auto) get(Self &&c) {
    if constexpr (I == 0)
      return (same!(static_cast<Self &&>(c).integer));
    else
      return (same!(static_cast<Self &&>(c).real));
  }
};

void use(Choice &c) {
  match (c) { case {int &v}  => (void)v; case _ => {} };
}
// The list is produced once, for the match case.
// CHECK: COMPLETION: __func__
// CHECK-NOT: COMPLETION: __func__
