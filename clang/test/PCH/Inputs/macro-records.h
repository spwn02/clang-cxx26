#include <__meta/token_locations.h>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro rec(token_sequence ts) { return ^^{ 1 }; }

namespace hdr { inline int thing = 0; }
__macro refer(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^hdr::thing, true); return ^^{ 1 }; }
__macro annotate(token_sequence ts) {
  (void)mx::__warning(ts[0], "annotated");
  (void)mx::__note(^^hdr::thing, "thing declared here");
  return ^^{ 1 };
}
__macro hint(token_sequence ts) { (void)mx::__hover(ts[0], "from the header"); return ^^{ 1 }; }
__macro linked(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 1 }; }
