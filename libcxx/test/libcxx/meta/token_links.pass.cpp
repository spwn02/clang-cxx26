// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// mx::__link returns true when it records a link: two different tokens that
// have a file position. A token from a macro body, or the same token at both
// ends, records nothing and returns false. A token of a quote in the macro's
// own body has a file position, so a link to it is recorded.

#include <__meta/token_locations.h>
#include <meta>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

#define BODY_TOK body

__macro link_result(token_sequence ts) { return mx::__link(ts[1], ts[0]) ? ^^{ 1 } : ^^{ 0 }; }

__macro self_link(token_sequence ts) { return mx::__link(ts[0], ts[0]) ? ^^{ 1 } : ^^{ 0 }; }

__macro body_link(token_sequence ts) {
  constexpr auto q = ^^{ zz };
  return mx::__link(ts[0], q[0]) ? ^^{ 1 } : ^^{ 0 };
}

static_assert(link_result!(a a) == 1);
static_assert(link_result!(BODY_TOK a) == 0);
static_assert(self_link!(a) == 0);
static_assert(body_link!(a) == 1);

int main() {}
