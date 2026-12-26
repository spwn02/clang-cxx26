// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A pack that is not expanded in the predicate of a function contract
// specifier or of a contract_assert is diagnosed where it is written; it
// asserted when the function was instantiated (the condition is
// type-dependent: it was not checked for the pack). A lambda in the predicate
// carries the pack to the expansion that encloses the lambda.

template <class... Ts>
int pre_pack(Ts... xs) pre(xs > 0); // expected-error {{expression contains unexpanded parameter pack 'xs'}}

template <class... Ts>
int post_pack(Ts... xs) post(r : r > xs); // expected-error {{expression contains unexpanded parameter pack 'xs'}}

template <class... Ts>
int assert_pack(Ts... xs) {
  contract_assert(xs > 0); // expected-error {{expression contains unexpanded parameter pack 'xs'}}
  return 0;
}

template <class... Ts>
int expanded(Ts... xs) pre(((xs > 0) && ...)) { return 0; }
template <class... Ts>
int in_lambda(Ts... xs) pre([](auto... ys) { return ((ys > 0) && ...); }(xs...)) { return 0; }
template <class... Ts>
int lambda_pattern(Ts... xs) pre(([xs] { return xs > 0; }() && ...)) { return 0; }

int use() { return expanded(1, 2) + in_lambda(1, 2) + lambda_pattern(1, 2); }
