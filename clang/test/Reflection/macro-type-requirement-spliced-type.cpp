// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -fsyntax-only -fcxx-exceptions -Xclang -verify %s

// The type of a type requirement can be a type that a macro interpolates into
// its tokens: `requires { typename \(type_of(v)); }`. The parser took the type
// annotation of such a requirement for the splice of a reflection splice type
// (`typename [:r:]`) and cast it to one, so the assertion of that cast (a
// segfault in a build without assertions) was all a macro that wrote a type
// requirement with a type it computed got. The type is known: the requirement
// is satisfied when the type exists, as for any other type name.
//
// The same holds for a requirement that names a member of the interpolated type
// (`typename \(type_of(v))::inner`), which began a scope the requirement did not
// take, and for a scope written in front of the type, which is looked up as in
// any other spliced type.

#include <meta>
#include <type_traits>

namespace ns {
struct S {
  using inner = int;
  int x;
};
struct NoInner {};
template <class T>
struct Box {
  using type = T;
};
} // namespace ns

struct G {
  int g;
};

template <class T>
macro has_type(T &&v) {
  return ^^{ requires { typename \(type_of(v)); } };
}

template <class T>
macro has_inner(T &&v) {
  return ^^{ requires { typename \(type_of(v))::inner; } };
}

template <class T>
macro has_scoped(T &&v) {
  return ^^{ requires { typename ns::\(type_of(v)); } };
}

template <class T>
macro has_type_and_more(T &&v) {
  return ^^{ requires { typename \(type_of(v)); requires sizeof(\(type_of(v))) > 0; typename \(type_of(v))::inner; } };
}

// A satisfied requirement: the type exists.
void satisfied(G g, ns::S s, int i, ns::Box<int> b, const ns::S cs, ns::S *p) {
  static_assert(has_type!(g));
  static_assert(has_type!(s));
  static_assert(has_type!(i));
  static_assert(has_type!(b));
  static_assert(has_type!(cs));
  static_assert(has_type!(p));
}

void several_requirements(ns::S s) {
  static_assert(has_type_and_more!(s));
}

// The requirement is an ordinary expression of the macro: it can be combined
// and used where a constant expression is.
void in_a_constant_expression(G g) {
  static_assert(has_type!(g) && has_type!(g));
  constexpr bool b = has_type!(g);
  static_assert(b);
}

// A member of the interpolated type.
void member_of_spliced_type(ns::S s) {
  static_assert(has_inner!(s));
}

// In a template the macro is expanded when the template is instantiated, with
// the type of the argument.
template <class T>
constexpr bool template_has_type(T t) {
  return has_type!(t);
}

template <class T>
constexpr bool template_has_inner(T t) {
  return has_inner!(t);
}

template <class T>
constexpr bool template_has_scoped(T t) {
  return has_scoped!(t);
}

template <class... Ts>
constexpr bool pack_has_type(Ts... ts) {
  return (has_type!(ts) && ...);
}

void in_templates() {
  static_assert(template_has_type(G{}));
  static_assert(template_has_type(0));
  static_assert(template_has_type(ns::S{}));
  static_assert(template_has_inner(ns::S{}));
  static_assert(template_has_scoped(ns::S{}));
  static_assert(pack_has_type(G{}, 0, ns::S{}));
  static_assert(pack_has_type());
}

// A requirement the type does not satisfy is a hard error here: the expansion
// is not in a template, so it is not a substitution failure.
void unsatisfied(ns::NoInner n) {
  static_assert(has_inner!(n)); // expected-error {{no type named 'inner' in 'ns::NoInner'}} \
                                // expected-note {{in expansion of expression macro 'has_inner<ns::NoInner &>'}}
}

// In a template the expansion happens when the template is instantiated: the
// error is the same, and the instantiation is noted.
template <class T>
constexpr bool template_has_inner_unsatisfied(T t) {
  return has_inner!(t); // expected-error {{no type named 'inner' in 'ns::NoInner'}} \
                        // expected-note {{in expansion of expression macro 'has_inner<ns::NoInner &>'}}
}

void unsatisfied_in_a_template() {
  (void)template_has_inner_unsatisfied(ns::NoInner{}); // expected-note {{in instantiation of function template specialization 'template_has_inner_unsatisfied<ns::NoInner>' requested here}}
}

// A scope in front of the spliced type is looked up as the name of the type: a
// type that has no such name in the scope is diagnosed, in a template too.
void missing_in_scope(G g) {
  (void)has_scoped!(g); // expected-error {{no type named 'G' in namespace 'ns'}}
}

template <class T>
constexpr bool template_has_scoped_missing(T t) {
  return has_scoped!(t); // expected-error {{no type named 'G' in namespace 'ns'}}
}

void missing_in_scope_in_a_template() {
  (void)template_has_scoped_missing(G{}); // expected-note {{in instantiation of function template specialization 'template_has_scoped_missing<G>' requested here}}
}
