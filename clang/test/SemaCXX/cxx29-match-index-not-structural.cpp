// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The type of 'index' has a private base class, so it is not structural. That is
// an error, also if the match is instantiated or not exhaustive.

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;
  consteval alternative_info(decltype(^^int) info = {}, bool empty = false) : info(info), empty(empty) {}
};
} // namespace std

struct Base {};
struct Index : private Base {
  unsigned value;
  constexpr Index(unsigned value) : value(value) {}
  constexpr operator unsigned() const noexcept { return value; }
};
struct Choice { unsigned state; };

template <> struct std::alternative_traits<Choice> {
  static constexpr alternative_info alternatives[] = {^^char, ^^int};
  static constexpr bool has_residual_states = false;
  static constexpr Index index(const Choice &c) noexcept { return Index(c.state); }
  template <unsigned I> static constexpr int get(const Choice &) { return 0; }
};

int ordinary(const Choice &c) {
  return match (c) { case { char: _ } => 1; }; // expected-error {{structural-valued 'index'}}
}

template <class T> int dependent(const T &c) {
  // What makes the case unusable in the instantiation is told in a note.
  return match (c) { case { char: _ } => 1; }; // #match
}
template int dependent(const Choice &);
// expected-error@#match {{match expression is not exhaustive}}
// expected-warning@#match {{match case is never selected}}
// expected-note@#match {{structural-valued 'index'}}
// expected-error@#match {{cannot initialize return object}}
// expected-note@-5 {{in instantiation of function template specialization}}
