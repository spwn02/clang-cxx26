// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A structured binding pack that a generic lambda declares is a pack of the
// lambda: a use that is not expanded is diagnosed where it is written. The
// pack was not recorded as a pack of the lambda, so the lambda was taken to
// carry a pack of its enclosing context to an expansion there, and the error
// was reported at the initializer of the lambda, far from the use (and
// without the use being named).

struct Agg3 { int a, b, c; };

void use_not_expanded() {
  auto l = [](auto w) {
    auto [x, ...ys] = w;
    return ys; // expected-error {{expression contains unexpanded parameter pack 'ys'}}
  };
}

void use_in_match_not_expanded() {
  auto l = [](auto w) {
    return match (w) { case auto [x, ...ys] => ys; case _ => -1; }; // expected-error {{expression contains unexpanded parameter pack 'ys'}}
  };
}

// Expanded uses are fine, and have the values of the elements: 2 + 3, and 2.
constexpr int sum_and_count = [](auto w) {
  auto [x, ...ys] = w;
  return (0 + ... + ys) * 10 + sizeof...(ys);
}(Agg3{1, 2, 3});
static_assert(sum_and_count == 5 * 10 + 2);
