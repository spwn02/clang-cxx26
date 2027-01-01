// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// Whether control falls off the end of a do-expression in the handler of an
// or-pattern is known when the handler is instantiated for the alternative that
// is selected, also outside of a template.

constexpr int coveredByName(int a, int b) {
  return match (a, b) {
    case [0, const int m] || [const int m, 0] => do -> int {
      match (m) { case const int k => { do_return k; } }
    };
    case _ => -1;
  };
}
static_assert(coveredByName(0, 5) == 5 && coveredByName(6, 0) == 6);

constexpr int coveredByValues(int a, int b) {
  return match (a, b) {
    case [0, const auto m] || [const auto m, 0] => do -> int {
      match (m > 0) {
        case true => { do_return 3; }
        case false => { do_return 1; }
      }
    };
    case _ => -1;
  };
}
static_assert(coveredByValues(0, 5) == 3 && coveredByValues(-6, 0) == 1);

constexpr int knownCondition(int a, int b) {
  return match (a, b) {
    case [0, const int m] || [const int m, 0] => do {
      if (sizeof(m) == 4) { do_return m; }
    };
    case _ => -1;
  };
}
static_assert(knownCondition(0, 5) == 5);

int fallsOff(int a, int b) {
  return match (a, b) {
    case [0, const int m] || [const int m, 0] => do -> int {
      if (a == m) { do_return m; }
    }; // expected-error {{control may fall off the end of do-expression}}
    case _ => -1;
  };
}
int fallsOffWithoutName(int a) {
  int known = do -> int {
    if (a) { do_return 1; }
  }; // expected-error {{control may fall off the end of do-expression}}
  int expansion = do -> int {
    template for (constexpr int i : {1, 2}) { if (a == i) { do_return i; } }
  }; // expected-error {{control may fall off the end of do-expression}}
  return known + expansion;
}

// A nested match with an or-pattern that declares names is made when the
// handler, or the template, is instantiated: nothing is known about it before.
struct Pair { int x, y; };
constexpr int nested(int a, int b, Pair p) {
  return match (a, b) {
    case [1, const int m] || [const int m, 2] => do -> int {
      match (p) {
        case [1, int k] || [int k, 1] => { do_return k; }
        case _ => { do_return m; }
      }
    };
    case _ => 0;
  };
}
static_assert(nested(1, 5, {1, 3}) == 3 && nested(6, 2, {4, 4}) == 6);

template <class T> constexpr int nestedInTemplate(Pair p) {
  return do -> int {
    match (p) {
      case [1, int k] || [int k, 1] => { do_return k; }
      case _ => { do_return sizeof(T); }
    }
  };
}
static_assert(nestedInTemplate<char>({1, 3}) == 3);
static_assert(nestedInTemplate<char>({4, 1}) == 4);
static_assert(nestedInTemplate<char>({4, 4}) == 1);
