// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// expected-no-diagnostics

// P2688R6 [expr.pattern.match.structured]: a structured binding pattern whose
// binding is a pack ([auto... xs]) takes as many elements as the subject has.
// With a subject that depends on a template argument the pack has no length
// until the case condition is instantiated, in a generic lambda in a function
// template as in the body of an expansion statement of one: instantiating the
// condition did not find the pack that its handler names (an assertion in
// findInstantiationOf).

struct T3 { int a, b, c; };
struct T2 { int a, b; };

template <class T> constexpr int in_generic_lambda(T x) {
  int s = 0;
  auto l = [&](auto v) {
    if (case [auto... xs] = v) {
      s += (xs + ...);
    }
  };
  l(x);
  return s;
}
static_assert(in_generic_lambda(T3{1, 2, 3}) == 6);
static_assert(in_generic_lambda(T2{4, 5}) == 9);

template <class T> constexpr int in_expansion_statement(T x) {
  int s = 0;
  T arr[2] = {x, x};
  template for (case [auto... xs] : arr) {
    s += (xs + ...);
  }
  return s;
}
static_assert(in_expansion_statement(T3{1, 2, 3}) == 12);
static_assert(in_expansion_statement(T2{4, 5}) == 18);

struct Holder {
  template <class T> constexpr int member(T x) {
    int s = 0;
    auto l = [&](auto v) {
      if (case [auto... xs] = v) {
        s += (xs + ...);
      }
    };
    l(x);
    return s;
  }
};
static_assert(Holder{}.member(T3{1, 2, 3}) == 6);

template <class T> constexpr int direct(T x) {
  int s = 0;
  if (case [auto... xs] = x) {
    s += (xs + ...);
  }
  return s;
}
static_assert(direct(T3{1, 2, 3}) == 6);
static_assert(direct(T2{4, 5}) == 9);

template <class T> constexpr int in_while(T x) {
  int s = 0;
  while (case [auto... xs] = x) {
    s += (xs + ...);
    break;
  }
  return s;
}
static_assert(in_while(T3{1, 2, 3}) == 6);

template <class T> constexpr int in_match(T x) {
  return match (x) {
    case [auto... xs] => (xs + ...);
  };
}
static_assert(in_match(T3{1, 2, 3}) == 6);
static_assert(in_match(T2{4, 5}) == 9);

// A subject that does not depend on the template argument.
template <class T> constexpr int independent(T) {
  int s = 0;
  auto l = [&](auto v) {
    if (case [auto... xs] = v) {
      s += (xs + ...);
    }
  };
  l(T3{1, 2, 3});
  return s;
}
static_assert(independent(0) == 6);

// A pack and a binding of its own.
template <class T> constexpr int first_and_rest(T x) {
  int s = 0;
  auto l = [&](auto v) {
    if (case [auto first, auto... rest] = v) {
      s += first * 100 + (rest + ... + 0);
    }
  };
  l(x);
  return s;
}
static_assert(first_and_rest(T3{1, 2, 3}) == 105);
static_assert(first_and_rest(T2{4, 5}) == 405);

// The same without a template, for the arity of the subject.
constexpr int no_template(T3 v) {
  int s = 0;
  if (case [auto... xs] = v) {
    s += (xs + ...);
  }
  return s;
}
static_assert(no_template({1, 2, 3}) == 6);
