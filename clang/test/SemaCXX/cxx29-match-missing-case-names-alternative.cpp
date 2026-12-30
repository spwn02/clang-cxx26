// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The example of a missing case says which alternative is missing: by the name
// that the discriminator has for it, by its type if no other alternative has
// that type, or by its index.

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
int missing_error(const R &r) { return match (r) { case { .value } => 1; }; } // expected-error {{missing case: { .error: _ }}}
int missing_value(const R &r) { return match (r) { case { .error } => 1; }; } // expected-error {{missing case: { .value: _ }}}
int both(const R &r) { return match (r) { case { .value } => 1; case { .error: _ } => 2; }; }
int both_by_type(const R &r) { return match (r) { case { int: _ } => 1; }; }
int one_by_type(const R &r) { return match (r) { case { int: 0 } => 1; }; } // expected-error {{missing case: { .value: 1 }}}
int different(const Result<int, char> &r) { return match (r) { case { .value } => 1; }; } // expected-error {{missing case: { .error: _ }}}
int guard(const R &r) { return match (r) { case { .value } => 1; case { .error: auto e } if (e > 0) => 2; }; } // expected-error {{missing case: { .error: _ }}}
int literal(const R &r) { return match (r) { case { .value } => 1; case { .error: 0 } => 2; }; } // expected-error {{missing case: { .error: 1 }}}
int flag(const Result<bool, bool> &r) { return match (r) { case { .value } => 1; case { .error: true } => 2; }; } // expected-error {{missing case: { .error: false }}}

// `void` has no value that a pattern could match.
int missing_void(const Result<void, int> &r) { return match (r) { case { .error } => 1; }; } // expected-error {{missing case: { .value }}}
int missing_other(const Result<void, int> &r) { return match (r) { case { .value } => 1; }; } // expected-error {{missing case: { .error: _ }}}

int nested(const Result<R, R> &r) { return match (r) { case { .value: { .value } } => 1; case { .error } => 2; }; } // expected-error {{missing case: { .value: { .error: _ } }}}
int nested_literal(const Result<R, R> &r) {
  return match (r) { // expected-error {{missing case: { .error: { .value: 1 } }}}
    case { .value } => 1;
    case { .error: { .error } } => 2;
    case { .error: { .value: 0 } } => 3;
  };
}
struct Two { R r; bool b; };
int member(const Two &t) { return match (t) { case [{ .value }, _] => 1; case [_, true] => 2; }; } // expected-error {{missing case: [{ .error: 0 }, false]}}

template <class T> int dependent(const T &r) { return match (r) { case { .value } => 1; }; } // expected-error {{missing case: { .error: _ }}}
template int dependent(const R &); // expected-note {{in instantiation of}}

int pointer(const int *p) { return match (p) { case {} => 1; }; } // expected-error {{missing case: { .value: _ }}}

// The printed cases are the missing ones.
int accepted1(const R &r) { return match (r) { case { .value } => 1; case { .error: _ } => 2; }; }
int accepted2(const Result<void, int> &r) { return match (r) { case { .error } => 1; case { .value } => 2; }; }
int accepted3(const Result<R, R> &r) { return match (r) { case { .value: { .value } } => 1; case { .error } => 2; case { .value: { .error: _ } } => 3; }; }
int redundant(const R &r) { return match (r) { case { .value } => 1; case { .error: _ } => 2; case { .value: _ } => 3; }; } // expected-error {{redundant}}

// A class as the discriminator: static members, those of a base, and none that
// a pattern could not name.
template <int Kind, class... Ts> struct Choice { unsigned state; };
template <int I, class T, class... Ts> struct Nth { using type = typename Nth<I - 1, Ts...>::type; };
template <class T, class... Ts> struct Nth<0, T, Ts...> { using type = T; };

struct Index {
  unsigned value;
  template <unsigned I> static constexpr unsigned index = I;
  constexpr operator unsigned() const noexcept { return value; }
};
struct NoIndex {
  unsigned value;
  constexpr operator unsigned() const noexcept { return value; }
};
struct BaseNames { static constexpr unsigned first = 0; };
struct Names : BaseNames {
  unsigned value;
  static constexpr unsigned out_of_range = 9;
  static constexpr const char *no_index = "";
  static unsigned function();
  static constexpr unsigned __reserved = 1;
  static constexpr unsigned second = 1;
  constexpr Names(unsigned v) : value(v) {}
  constexpr operator unsigned() const noexcept { return value; }
private:
  static constexpr unsigned hidden = 2;
};
template <int Kind> struct Discriminator { using type = Index; };
template <> struct Discriminator<1> { using type = NoIndex; };
template <> struct Discriminator<2> { using type = Names; };

template <int Kind, class... Ts> struct std::alternative_traits<Choice<Kind, Ts...>> {
  static constexpr alternative_info alternatives[] = {^^Ts...};
  static constexpr bool has_residual_states = false;
  static constexpr typename Discriminator<Kind>::type index(const Choice<Kind, Ts...> &c) noexcept { return {c.state}; }
  template <unsigned I> static constexpr typename Nth<I, Ts...>::type get(const Choice<Kind, Ts...> &) { return {}; }
};

int index_same(const Choice<0, int, int> &c) { return match (c) { case { .index<0> } => 1; }; } // expected-error {{missing case: { .index<1>: _ }}}
int index_accepted(const Choice<0, int, int> &c) { return match (c) { case { .index<0> } => 1; case { .index<1>: _ } => 2; }; }
int index_literal(const Choice<0, int, int> &c) { return match (c) { case { .index<0> } => 1; case { .index<1>: 0 } => 2; }; } // expected-error {{missing case: { .index<1>: 1 }}}
int index_types(const Choice<0, int, char> &c) { return match (c) { case { int: _ } => 1; }; } // expected-error {{missing case: { char }}}
int index_type_accepted(const Choice<0, int, char> &c) { return match (c) { case { int: _ } => 1; case { char } => 2; }; }
int index_type_literal(const Choice<0, int, long> &c) { return match (c) { case { int: _ } => 1; case { long: 0 } => 2; }; } // expected-error {{missing case: { long: 1 }}}
int index_type_literal_accepted(const Choice<0, int, bool> &c) { return match (c) { case { int: _ } => 1; case { bool: true } => 2; case { bool: false } => 3; }; }
int index_local() {
  struct Local {};
  Choice<0, int, Local> c{};
  return match (c) { case { int: _ } => 1; }; // expected-error {{missing case: { .index<1>: _ }}}
}

int names_base(const Choice<2, int, int, int> &c) { return match (c) { case { .second } => 1; }; } // expected-error {{missing case: { .first: _ }}}
int names_own(const Choice<2, int, int, int> &c) { return match (c) { case { .first } => 1; }; } // expected-error {{missing case: { .second: _ }}}
int names_hidden(const Choice<2, int, int, long> &c) { return match (c) { case { int: _ } => 1; }; } // expected-error {{missing case: { long }}}

// There is no way to say which one it is.
int nothing(const Choice<1, int, int> &c) { return match (c) { case { int: 0 } => 1; }; } // expected-error {{missing case: { 1 }}}

// An enumerator has the name that finds it.
namespace enums {
enum class Scoped { x, y };
inline namespace v1 { enum Unscoped { u1, u2 }; }
struct Class { enum class Member { x, y }; };
template <class T> struct Template { enum class Member { x, y }; };
}
int scoped(enums::Scoped e) { return match (e) { case enums::Scoped::x => 1; }; } // expected-error {{missing case: enums::Scoped::y}}
int unscoped(enums::Unscoped e) { return match (e) { case enums::u1 => 1; }; } // expected-error-re {{missing case: enums::{{(v1::)?}}u2}}
int member(enums::Class::Member e) { return match (e) { case enums::Class::Member::x => 1; }; } // expected-error {{missing case: enums::Class::Member::y}}
int member(enums::Template<int>::Member e) { return match (e) { case enums::Template<int>::Member::x => 1; }; } // expected-error {{missing case: enums::Template<int>::Member::y}}
int local() {
  struct Class { enum class Member { x, y }; };
  enum class Scoped { x, y } e = Scoped::x;
  return match (e) { case Scoped::x => 1; } // expected-error {{missing case: Scoped::y}}
         + match (Class::Member::x) { case Class::Member::x => 1; }; // expected-error {{missing case: Class::Member::y}}
}

// A pattern that selects several alternatives is redundant only if each of them is covered.
int either(const R &r) { return match (r) { case ({ .value: int v } or { int v }) => v; }; }
int covered(const R &r) { return match (r) { case ({ int: _ } or { .value: _ }) => 1; }; } // expected-error {{or-pattern alternative is redundant}}
