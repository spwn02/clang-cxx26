// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A label that is declared with __label__ in a handler is still a local label
// after the first of two substitutions into it.

constexpr int one() {
  auto g = [](auto x) {
    return [=](auto y) {
      return match (x) -> int {
        case 0 => do -> int { __label__ L; int i = 0; L: if (++i < y) goto L; do_return i; };
        case _ => 0;
      };
    };
  };
  return sizeof(g(0)(3));
}
constexpr int two() {
  auto g = [](auto x) {
    return [=](auto y) {
      return match (x) -> int {
        case 0 or 1 => do -> int { __label__ L; int i = 0; if (i < y) goto L; i = 9; L: do_return i; };
        case _ => 0;
      };
    };
  };
  return sizeof(g(1)(3));
}
template <class T> int three(T x) {
  auto g = [=](auto y) {
    return [=](auto z) {
      if (case 0 or 1 = x) { __label__ L; int i = 0; L: if (++i < z) goto L; return i + int(y); }
      return 0;
    };
  };
  return g(1)(3);
}
static_assert(one() == sizeof(int) && two() == sizeof(int));
int use = three(0);
