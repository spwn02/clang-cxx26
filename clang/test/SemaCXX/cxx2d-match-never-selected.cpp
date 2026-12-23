// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify=off -Wno-match-case-never-selected %s

// off-no-diagnostics

// -Wmatch-case-never-selected: inside a template, a case whose pattern does
// not apply to the instantiated subject is skipped. A case that no
// instantiation in the translation unit selects is almost certainly a
// mistake; one that some instantiation selects is generic dispatch.

struct Box { int value; };

// A typed declaration pattern is not unwrapped: `T x` against `Box` never
// applies.
template <class T> constexpr int unwrap(Box b) {
  return match (b) {
    case T x => 1; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{declaration pattern of type 'int' is not applicable to subject of type 'Box'}}
    case _ => 0;
  };
}
static_assert(unwrap<int>(Box{1}) == 0);

// Selected by one instantiation: generic dispatch, no warning.
template <class T> constexpr int dispatch(T v) {
  return match (v) {
    case int i => 1;
    case _ => 0;
  };
}
static_assert(dispatch(1) == 1);
static_assert(dispatch(Box{1}) == 0);

// Never instantiated: nothing to say.
template <class T> constexpr int unused(Box b) {
  return match (b) {
    case T x => 1;
    case _ => 0;
  };
}

// A braced alternative whose binding cannot bind: `int &&` to the `const int`
// lvalue a pointer to const projects.
template <class T> constexpr int deref(const T *p) {
  return match (p) {
    case {T &&v} => 1; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{braced alternative pattern does not match any projectable state of 'const int *'}}
    case _ => 0;
  };
}
constexpr int one = 1;
static_assert(deref(&one) == 0);

// The same, written correctly, is selected.
template <class T> constexpr int deref_ok(const T *p) {
  return match (p) {
    case {const T &v} => v;
    case _ => 0;
  };
}
static_assert(deref_ok(&one) == 1);

// A member template of a class template over a product subject, instantiated
// twice: one warning for the written case.
template <class T> struct Pair {
  T first;
  template <class U> constexpr int both(const U *second) const {
    return match (&first, second) {
      case [{T &&a}, {U &&b}] => 1; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{braced alternative pattern does not match any projectable state of 'const int *'}}
      case _ => 0;
    };
  }
};
constexpr Pair<int> pi{1};
constexpr long two = 2;
static_assert(pi.both(&two) == 0);
static_assert(pi.both(&one) == 0);
