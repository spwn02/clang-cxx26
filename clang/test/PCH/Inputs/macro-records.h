#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro rec(token_sequence ts) { return ^^{ 1 }; }
