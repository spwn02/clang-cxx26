// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match, or a match test, whose pattern declares a pack of the enclosing
// template (`case [Ts... xs]`), or whose subject depends on the template, is
// where there is no function to be instantiated: the initializer of a variable
// template, a default argument or a default template argument of a template,
// the noexcept-specifier or the trailing return type of a function template.
// The parser expanded the arms of such a match at once, as it does for a match
// that is not in a template, and looked for the instantiation of the pack
// ('findInstantiationOf' asserted). The match is left as written, and it is
// expanded by the substitution of the template arguments. The values are
// computed by hand.

struct Agg3 { int a = 1, b = 2, c = 3; };

// The initializer of a variable template.
template <class... Ts> constexpr int vtp = match (Agg3{}) {
  case [Ts... xs] => (0 + ... + xs);
  case _ => -1;
};
static_assert(vtp<int, int, int> == 6);
static_assert(vtp<int, int> == -1);

template <class... Ts> constexpr int vtbound = match (Agg3{}) {
  case [auto a, Ts... xs] => a * 100 + (0 + ... + xs);
  case _ => -1;
};
static_assert(vtbound<int, int> == 105);

template <class... Ts> constexpr bool vtb =
    match (Agg3{}, case [Ts... xs] if ((0 + ... + xs) > 5));
static_assert(vtb<int, int, int>);
template <class... Ts> constexpr bool vtb_false =
    match (Agg3{}, case [Ts... xs] if ((0 + ... + xs) > 6));
static_assert(!vtb_false<int, int, int>);

template <class... Ts> constexpr int vtc = match constexpr (Agg3{}) -> int {
  case [Ts... xs] => (0 + ... + xs);
  case _ => -1;
};
static_assert(vtc<int, int, int> == 6);

// The default argument of a function template.
template <class... Ts>
constexpr int default_argument(int v = match (Agg3{}) {
  case [Ts... xs] => (0 + ... + xs);
  case _ => -1;
}) {
  return v;
}
static_assert(default_argument<int, int, int>() == 6);
static_assert(default_argument<int, int, int>(4) == 4);
static_assert(default_argument<int>() == -1);

// The default template argument of a template.
template <class... Ts, int N = match (Agg3{}) {
  case [Ts... xs] => (0 + ... + xs);
  case _ => -1;
}>
constexpr int default_template_argument() {
  return N;
}
static_assert(default_template_argument<int, int, int>() == 6);

// The noexcept-specifier of a function template: a subject of the parameter's
// type, and a pack of the pattern.
template <class T>
void noexcept_specifier(T t) noexcept(match (t) -> bool {
  case [auto&&... xs] => sizeof...(xs) == 3;
  case _ => false;
}) {}
static_assert(noexcept(noexcept_specifier(Agg3{})));
static_assert(!noexcept(noexcept_specifier(0)));

// The trailing return type of a function template.
template <class T>
constexpr auto trailing_return(T t) -> decltype(match (t) -> int {
  case [auto&&... xs] => sizeof...(xs);
  case _ => 0;
}) {
  return 3;
}
static_assert(trailing_return(Agg3{}) == 3);
