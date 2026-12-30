// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// Or-patterns in alternatives of or-patterns take part in the checks for
// missing and redundant cases, also in an alternative that does not apply.

namespace std {
template <class T> struct alternative_traits;
struct alternative_info {
  decltype(^^int) info = {};
  bool empty = false;
  consteval alternative_info(decltype(^^int) info = {}, bool empty = false) : info(info), empty(empty) {}
};
}

template <class T, class E> struct Result {
  T v; E e; bool ok;
  constexpr T const &value() const { return v; }
};
template <class E> struct Result<void, E> {
  E e; bool ok;
  constexpr void value() const {}
};

template <class T, class E> struct std::alternative_traits<Result<T, E>> {
  static constexpr alternative_info alternatives[] = {^^T, ^^E};
  static constexpr bool has_residual_states = false;
  enum class state { value, error, second_name = error };
  static constexpr state index(const Result<T, E> &r) noexcept { return r.ok ? state::value : state::error; }
  template <state S> static constexpr decltype(auto) get(const Result<T, E> &r) {
    if constexpr (S == state::value)
      return r.value();
    else
      return (r.e);
  }
};

using R = Result<int, int>;

int nested(const R &r) { return match (r) { case ({ .value: 1 } or { .value: (int or 2) }) => 2; }; } // expected-error {{missing case: { .error: _ }}} expected-error {{or-pattern alternative is redundant}}
int nested_declaration(const R &r) { return match (r) { case ({ .value: (int v or auto v) } or { .error: auto v }) => v; }; } // expected-error {{or-pattern alternative is redundant}}
int nested_accepted(const R &r) { return match (r) { case ({ .value: 1 } or { .value: (3 or int) }) => 2; case { .error } => 3; }; }
int covered(const R &r) { return match (r) { case { .value: _ } => 1; case ({ .value: 1 } or { .value: (int or 2) }) => 2; }; } // expected-error {{missing case: { .error: _ }}} expected-error {{match case is redundant}}
int second(int i) { return match (i) { case _ => 1; case (1 or (int or 2)) => 2; }; } // expected-error {{match case is redundant}}

// The case is checked for both alternatives that `int` selects.
struct Two { const R &a; const R &b; };
int copies(const Two &t) { return match (t) { case [({ int: _ } or { .value }), _] => 1; }; } // expected-error {{or-pattern alternative is redundant}}
int copies_accepted(const Two &t) { return match (t) { case [({ .value } or { int: _ }), ({ .value } or { int: _ })] => 1; }; }

// (A redundant alternative can be useful for other template arguments.)
template <class T> int in_template(const T &r) {
  return match (r) { case ({ .value: 1 } or { .value: (int or 3) }) => 2; }; // expected-error {{missing case: { .error: _ }}}
}
template int in_template(const R &); // expected-note {{in instantiation of function template specialization}}
