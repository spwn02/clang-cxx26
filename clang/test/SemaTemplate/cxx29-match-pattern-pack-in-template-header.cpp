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
static_assert(trailing_return(0) == 3);

// The handler of the match that names the pack (`sizeof...(xs)`): the match
// is expanded by the deduction that substitutes the type of the parameter, and
// not left to be transformed again (nothing is, for a declaration), with the
// pack of the pattern as written instead of the one it was expanded to. The
// function was a candidate that was ignored, or the type of the call stayed
// dependent in the code generator.
struct Agg2 { int a = 1, b = 2; };
template <class T>
constexpr auto trailing_pack(T t) -> decltype(match (t) -> int {
  case [auto&&... xs] => sizeof...(xs);
  case _ => 0;
}) {
  return 4;
}
static_assert(trailing_pack(Agg3{}) == 4);
static_assert(trailing_pack(0) == 4);
static_assert(__is_same(decltype(trailing_pack(Agg3{})), int));
static_assert(sizeof(trailing_pack(Agg3{})) == sizeof(int));
constexpr int (*trailing_pack_pointer)(Agg3) = trailing_pack<Agg3>;
static_assert(trailing_pack_pointer(Agg3{}) == 4);

// The return type before the name.
template <class T>
constexpr decltype(match (T{}) -> int {
  case [auto&&... xs] => sizeof...(xs);
  case _ => 0;
}) leading_pack(T) {
  return 5;
}
static_assert(leading_pack(Agg3{}) == 5);
static_assert(leading_pack(Agg2{}) == 5);
static_assert(__is_same(decltype(leading_pack(Agg3{})), int));

// The bound of an array that the type of the function names: its value is the
// number of the elements the subject decomposes to (plus one), or one.
template <class T>
char (*array_bound(T))[match (T{}) -> int {
  case [auto&&... xs] => sizeof...(xs) + 1;
  case _ => 1;
}] {
  return nullptr;
}
static_assert(sizeof(*array_bound(Agg3{})) == 4);
static_assert(sizeof(*array_bound(Agg2{})) == 3);
static_assert(sizeof(*array_bound(7)) == 1);
char (*array_bound_pointer)[4] = array_bound(Agg3{});

// The same in a member template of a class template.
template <class C> struct Holder {
  template <class U>
  static constexpr auto member(U u) -> decltype(match (u) -> int {
    case [auto&&... xs] => sizeof...(xs);
    case _ => 0;
  }) {
    return 6;
  }
};
static_assert(Holder<int>::member(Agg2{}) == 6);
static_assert(Holder<long>::member(0) == 6);
