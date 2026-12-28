// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A fold expression in a generic lambda that names a structured binding pack of
// the enclosing function and a pack of the lambda is expanded when the lambda is
// called: the bindings were not found then (an assertion failed).

struct Q { int a, b; };
struct R { int a; long b; char c; };

template <class T> constexpr int by_reference(T q) {
  auto [...xs] = Q{q, 2};
  return [&](auto... v) { return ((xs * 10 + v) + ...); }(3, 4);
}
static_assert(by_reference(1) == 37);

template <class T> constexpr int by_copy(T q) {
  auto [...xs] = Q{q, 2};
  return [=](auto... v) { return ((xs * 10 + v) + ...); }(3, 4) +
         [xs...](auto... v) { return ((xs * 10 + v) + ...); }(3, 4);
}
static_assert(by_copy(1) == 74);

template <class T> constexpr int nested(T q) {
  auto [...xs] = Q{q, 2};
  return [&](auto... v) {
    return [&](auto... w) { return ((xs * 10 + v + w) + ...); }(100, 200);
  }(3, 4);
}
static_assert(nested(1) == 337);

template <class T> constexpr int not_the_first(T q) {
  auto [x, ...xs] = R{q, 2, 3};
  return [&](auto... v) {
    return ((xs * x + (int)sizeof(xs) + v) + ...);
  }(30, 40);
}
static_assert(not_the_first(1) == 5 + sizeof(long) + 1 + 70);

template <class T> constexpr int written(T q) {
  auto [...xs] = Q{q, 2};
  [&](auto... v) { ((xs += v), ...); }(3, 4);
  return (xs * ...);
}
static_assert(written(1) == 24);

template <class T> constexpr int in_a_lambda(T q) {
  return [&] {
    auto [...xs] = Q{q, 2};
    return [&](auto... v) { return ((xs * 10 + v) + ...); }(3, 4);
  }();
}
static_assert(in_a_lambda(1) == 37);

template <class T> constexpr T in_a_contract(const T q)
  pre([&] {
    auto [...xs] = Q{q, 2};
    return [&](auto... v) { return ((xs * 10 + v) + ...); }(3, 4) == 37;
  }()) {
  return q;
}
static_assert(in_a_contract(1) == 1);

template <class T> int length(T q) {
  auto [...xs] = Q{q, 2};
  return [&](auto... v) { return ((xs + v) + ...); }(3); // expected-error {{pack expansion contains parameter pack 'v' that has a different length (2 vs. 1) from outer parameter packs}} \
                                                         // expected-note {{in instantiation of function template specialization}}
}
int use = length(1); // expected-note {{in instantiation of function template specialization 'length<int>' requested here}}
