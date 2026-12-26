// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// mx::__hover returns true when it records hover text for a token or for the
// tokens first..last; a text over 4096 bytes is cut and still recorded. An
// empty text, or tokens with no single file extent (the last token before
// the first), record nothing and return false.

#include <__meta/token_locations.h>
#include <meta>
#include <string_view>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro kinds(token_sequence ts) {
  char long_text[5000] = {};
  for (int i = 0; i != 5000; ++i)
    long_text[i] = 'x';
  unsigned results = 0;
  results |= unsigned(mx::__hover(ts[0], "one token")) << 0;
  results |= unsigned(mx::__hover(ts[0], ts[1], "two tokens")) << 1;
  results |= unsigned(mx::__hover(ts[0], std::string_view(long_text, 5000))) << 2;
  results |= unsigned(mx::__hover(ts[0], "")) << 3;
  results |= unsigned(mx::__hover(ts[0], ts[1], "")) << 4;
  results |= unsigned(mx::__hover(ts[1], ts[0], "reversed")) << 5;
  return ^^{ \(std::meta::reflect_constant(results)) };
}

static_assert(kinds!(first second) == 0b00'0111u);

int main() {}
