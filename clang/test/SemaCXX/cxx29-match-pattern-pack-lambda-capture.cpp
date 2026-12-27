// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A lambda in the handler of a match arm, or in the body of a case condition,
// whose pattern declares a pack may capture the pack, in a function that is not
// a template: the lambda is transformed with the handler when the arm is
// expanded, and a closure that is built before has no type for the pack.

// expected-no-diagnostics

// The pattern with the pack covers the whole subject (`[auto &&first,
// auto &&...rest]` is any aggregate of one or more elements), and there is no
// arm after it: one that followed would be redundant.

struct Agg3 { int a, b, c; };
struct Agg1 { int a; };

constexpr int by_copy(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [=] { return first * (rest + ... + 0); }();
  };
}
static_assert(by_copy(Agg3{2, 3, 4}) == 14);

constexpr int init_capture(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [first, ...r = rest] { return (r + ... + first); }();
  };
}
static_assert(init_capture(Agg3{2, 3, 4}) == 9);

constexpr int explicit_capture(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [rest...] { return (rest + ... + 0); }();
  };
}
static_assert(explicit_capture(Agg3{2, 3, 4}) == 7);

constexpr int by_reference(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [&] { return (rest + ... + 0); }();
  };
}
static_assert(by_reference(Agg3{2, 3, 4}) == 7);

constexpr int no_pack_named(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [=] { return first + (int)sizeof...(rest); }();
  };
}
static_assert(no_pack_named(Agg3{2, 3, 4}) == 4);

constexpr int nested_lambda(Agg3 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [=] { return [=] { return (rest + ... + first); }(); }();
  };
}
static_assert(nested_lambda(Agg3{2, 3, 4}) == 9);

// A pack of a structured binding pattern.
constexpr int binding_pack(Agg3 w) {
  return match (w) {
    case auto [first, ...rest] => [=] { return first + (rest + ... + 0); }();
  };
}
static_assert(binding_pack(Agg3{2, 3, 4}) == 9);

constexpr int binding_pack_in_condition(Agg3 w) {
  if (case auto [first, ...rest] = w)
    return [&] { return first + (rest + ... + 0); }();
  return -1;
}
static_assert(binding_pack_in_condition(Agg3{2, 3, 4}) == 9);

// Another arm, with its own lambda, is selected for another shape.
constexpr int arms(Agg1 w) {
  return match (w) {
    case [auto &&first, auto &&...rest] => [=] { return first + (rest + ... + 10); }();
  };
}
static_assert(arms(Agg1{3}) == 13);

constexpr int statement_arm(Agg3 w) {
  int result = 0;
  match (w) {
    case [auto &&first, auto &&...rest] => { result = [=] { return (rest + ... + first); }(); }
  }
  return result;
}
static_assert(statement_arm(Agg3{2, 3, 4}) == 9);

constexpr int in_condition(Agg3 w) {
  if (case [auto &&first, auto &&...rest] = w)
    return [=] { return (rest + ... + first); }();
  return -1;
}
static_assert(in_condition(Agg3{2, 3, 4}) == 9);

constexpr int in_condition_init_capture(Agg3 w) {
  if (case [auto &&first, auto &&...rest] = w)
    return [...r = rest] { return (r + ... + 0); }();
  return -1;
}
static_assert(in_condition_init_capture(Agg3{2, 3, 4}) == 7);

constexpr int in_constexpr_condition(Agg3 w) {
  if (case [auto &&first, auto &&...rest] = w)
    return [=] { return (rest + ... + first); }();
  else
    return -1;
}
static_assert(in_constexpr_condition(Agg3{2, 3, 4}) == 9);

// A lambda that is not in the scope of a pack stays an ordinary lambda.
constexpr int ordinary() {
  int x = 5;
  auto f = [=] { return x + 1; };
  return f();
}
static_assert(ordinary() == 6);

// A pattern pack that the substitution of a template parameter pack expands is
// several patterns, and is not kept as a pack for the transformation of the body
// of a generic lambda that follows.
template <class... Ts> constexpr int expanded_pack_in_generic_lambda() {
  constexpr Agg3 t{1, 2, 3};
  constexpr auto l = [&](auto) {
    return match (t) { case [Ts... xs] => 1; case _ => 2; };
  };
  return l(0);
}
static_assert(expanded_pack_in_generic_lambda<>() == 2);
static_assert(expanded_pack_in_generic_lambda<int>() == 2);
static_assert(expanded_pack_in_generic_lambda<int, int, int>() == 1);

template <class... Ts> constexpr int expanded_pack_used_in_handler() {
  constexpr Agg3 t{1, 2, 3};
  constexpr auto l = [&](auto) {
    return match (t) { case [Ts... xs] => (0 + ... + xs); case _ => -1; };
  };
  return l(0);
}
static_assert(expanded_pack_used_in_handler<int, int, int>() == 6);
static_assert(expanded_pack_used_in_handler<int, int>() == -1);

template <class... Ts> constexpr int expanded_pack_with_siblings() {
  constexpr Agg3 t{1, 2, 3};
  constexpr auto l = [&](auto) {
    return match (t) { case [Ts... xs, auto last] => last + (0 + ... + xs); case _ => -1; };
  };
  return l(0);
}
static_assert(expanded_pack_with_siblings<int, int>() == 6);
