// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// mx::__refers_to returns true when it records a reference: the reflection
// designates a declaration (a template, a namespace, a parameter, a variable,
// a type with a declaration). A reflection without one (a type without a
// declaration, the global namespace, a value) records nothing and returns
// false.

#include <__meta/token_locations.h>
#include <meta>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

namespace lib {
int target = 1;
struct widget {};
template <class T>
struct box {};
namespace inner {}
} // namespace lib

void f(int p);

__macro kinds(token_sequence ts) {
  unsigned results = 0;
  results |= unsigned(mx::__refers_to(ts[0], ^^lib::box)) << 0;
  results |= unsigned(mx::__refers_to(ts[0], ^^lib::inner)) << 1;
  results |= unsigned(mx::__refers_to(ts[0], std::meta::parameters_of(^^f)[0])) << 2;
  results |= unsigned(mx::__refers_to(ts[0], ^^lib::target)) << 3;
  results |= unsigned(mx::__refers_to(ts[0], ts[1], ^^lib::widget, true)) << 4;
  results |= unsigned(mx::__refers_to(ts[0], ^^int)) << 5;
  results |= unsigned(mx::__refers_to(ts[0], ^^::)) << 6;
  results |= unsigned(mx::__refers_to(ts[0], std::meta::reflect_constant(3))) << 7;
  return ^^{ \(std::meta::reflect_constant(results)) };
}

static_assert(kinds!(first second) == 0b0001'1111u);

// mx::__note(info, message) returns false, placing nothing, for a reflection
// without a declaration.
__macro note_kinds(token_sequence) {
  unsigned results = 0;
  results |= unsigned(mx::__note(^^int, "x")) << 0;
  results |= unsigned(mx::__note(std::meta::reflect_constant(3), "x")) << 1;
  results |= unsigned(mx::__note(^^::, "x")) << 2;
  return ^^{ \(std::meta::reflect_constant(results)) };
}

static_assert(note_kinds!(first) == 0u);

int main() {}
