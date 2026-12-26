// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The result type of a match is a placeholder with a constraint that names a
// template parameter (`-> Same<T> auto`). The constraint was left unchecked
// when the match was deduced in the template, and the instantiation kept the
// type that was deduced there: a type that does not satisfy the constraint of
// the substitution was accepted, and decltype of the call was that type. The
// instantiation substitutes into the placeholder and deduces it again from the
// handlers, which checks the constraint (as it does outside of a template).

template <class U, class T> concept Same = __is_same(U, T); // #same

// Outside of a template.
int plain_ok() { return match (0) -> Same<int> auto { case _ => 5; }; }
long plain_bad() {
  return match (0) -> Same<int> auto { case _ => 5L; };
  // expected-error@-1 {{deduced type 'long' does not satisfy 'Same<int>'}}
  // expected-note@#same {{because '__is_same(long, int)' evaluated to false}}
}

// A function template: the constraint is satisfied.
template <class T> constexpr auto ok(T) {
  return match (0) -> Same<T> auto { case _ => T(5); };
}
static_assert(ok(1) == 5);
static_assert(ok(1L) == 5L);
static_assert(__is_same(decltype(ok(1)), int));
static_assert(__is_same(decltype(ok(1L)), long));
static_assert(__is_same(decltype(ok('a')), char));

// A constraint that is satisfied with several handlers, a guard, and a pattern
// that binds.
template <class T> constexpr auto several(T v) {
  return match (v) -> Same<T> auto {
    case 0 => T(10);
    case T k if (k > 5) => T(20);
    case _ => T(30);
  };
}
static_assert(several(0) == 10);
static_assert(several(7L) == 20L);
static_assert(several((short)3) == 30);
static_assert(__is_same(decltype(several((short)3)), short));

// The constraint is not satisfied: the instantiation is ill-formed, and the
// diagnostic names the substituted constraint.
template <class T> constexpr auto bad(T) {
  return match (0) -> Same<T> auto { case _ => 5L; };
  // expected-error@-1 {{deduced type 'long' does not satisfy 'Same<int>'}}
  // expected-note@#same {{because '__is_same(long, int)' evaluated to false}}
}
static_assert(bad(1L) == 5L);
static_assert(__is_same(decltype(bad(1L)), long));
auto use_bad = bad(1); // expected-note {{in instantiation of function template specialization 'bad<int>' requested here}}

// The handlers do not agree: the first one deduces the placeholder.
template <class T> constexpr auto mismatch(T) {
  return match (0) -> Same<T> auto { case 0 => T(1); case _ => 5L; };
  // expected-error@-1 {{match handler yields type 'long', conflicting with previously deduced type 'int'}}
}
auto use_mismatch = mismatch(1); // expected-note {{in instantiation of function template specialization 'mismatch<int>' requested here}}

// The deduced type is the one of the substitution: decltype of the call.
template <class T> constexpr auto widen(T v) {
  return match (v) -> Same<long> auto { case _ => 5L; };
}
static_assert(__is_same(decltype(widen(1)), long));
static_assert(__is_same(decltype(widen(1.0)), long));

// The type of the call is a known one, not a dependent type that no
// static_assert about it can evaluate.
template <class T> constexpr auto same_long(T) {
  return match (0) -> Same<T> auto { case _ => 5L; };
}
static_assert(__is_same(decltype(same_long(1L)), long));
static_assert(__is_same(decltype(same_long(1L)), char)); // expected-error {{static assertion failed due to requirement '__is_same(long, char)'}}

// A reference placeholder.
template <class T> constexpr decltype(auto) refd(T &v) {
  return match (0) -> Same<T> auto & { case _ => v; };
}
constexpr int global_value = 3;
static_assert(refd(global_value) == 3);
static_assert(__is_same(decltype(refd(global_value)), const int &));

// A generic lambda: the constraint names the type of a parameter.
constexpr auto lam_ok = [](auto a) {
  return match (0) -> Same<decltype(a)> auto { case _ => decltype(a)(5); };
};
static_assert(lam_ok(1) == 5);
static_assert(lam_ok(1L) == 5L);
static_assert(__is_same(decltype(lam_ok(1)), int));
static_assert(__is_same(decltype(lam_ok(1L)), long));

constexpr auto lam_bad = [](auto a) {
  return match (0) -> Same<decltype(a)> auto { case _ => 5L; };
  // expected-error@-1 {{deduced type 'long' does not satisfy 'Same<decltype(a)>'}}
  // expected-note@#same {{because '__is_same(long, int)' evaluated to false}}
};
static_assert(lam_bad(1L) == 5L);
auto use_lam_bad = lam_bad(1); // expected-note {{in instantiation of function template specialization '(lambda)::operator()<int>' requested here}}

// A generic lambda in a template: the constraint names the template
// parameter, it is substituted when the template is instantiated.
template <class T> constexpr auto make() {
  return [](auto a) { return match (0) -> Same<T> auto { case _ => 5L; }; };
}
constexpr auto made = make<long>();
static_assert(made(1) == 5L);
static_assert(__is_same(decltype(made(1)), long));

// A match that selects its arm at the instantiation, and a nested match.
template <class T> constexpr auto selected() {
  return match constexpr (sizeof(T)) -> Same<T> auto {
    case 1 => T(1);
    case _ => T(2);
  };
}
static_assert(selected<char>() == 1);
static_assert(selected<int>() == 2);
static_assert(__is_same(decltype(selected<int>()), int));

template <class T> constexpr auto nested(T v) {
  return match (v) -> Same<T> auto {
    case _ => match (v) -> Same<T> auto { case _ => v; };
  };
}
static_assert(nested(4) == 4);
static_assert(__is_same(decltype(nested(4)), int));

// A constraint that does not depend on a template parameter keeps its meaning,
// and a placeholder without a constraint is deduced as before.
template <class T> constexpr auto fixed(T) {
  return match (0) -> Same<int> auto { case _ => 5; };
}
static_assert(fixed(1.0) == 5);
template <class T> constexpr auto free_placeholder(T v) {
  return match (0) -> auto { case _ => v; };
}
static_assert(__is_same(decltype(free_placeholder(1L)), long));
