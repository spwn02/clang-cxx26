// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The type of a local enumeration in the handler of an or-pattern is not known
// before the handler is instantiated. A match with several subjects, one of
// which has the type, is not checked for what it covers before that.
constexpr int enumeration() {
  return match (3, 2) {
    case [1, const int m] || [const int m, 2] => do -> int {
      enum E { e = m };
      E x = e;
      do_return match (x, 7) { case [auto k, 7] => +k; case _ => 0; };
    };
    case _ => 0;
  };
}
static_assert(enumeration() == 3);
