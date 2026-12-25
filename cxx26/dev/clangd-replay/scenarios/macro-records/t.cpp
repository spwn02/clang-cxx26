#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int target = 1; struct widget {}; }
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^lib::target); return ^^{ 0 }; }
int c = ref!(target);
int w = undeclared_name;
