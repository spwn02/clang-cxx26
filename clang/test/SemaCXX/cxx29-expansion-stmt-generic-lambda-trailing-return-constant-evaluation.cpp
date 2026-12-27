// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A generic lambda with a trailing return type (its return type needs no body
// to be known) that is called in the body of a `template for`, or in the code
// that a case condition copies for each alternative of an or-pattern, of a
// constexpr function that is not a template: the call operator was requested
// while the copies were made, and, as the member of a local class, was queued to
// be instantiated at the end of the translation unit (the end of the function
// that holds a local class's instantiations is where an instantiation drains
// them, and the parse of a function does not). The constant evaluation of the
// function, which follows its definition, found the call operator undefined.
// ('[](auto q) { return q; }' was right, as the return type had to be known.)

constexpr long trailing_in_expansion(int) {
  long acc = 0;
  template for (auto v : {1, 2}) {
    acc += [](auto q) -> long { return q; }(v);
  }
  return acc;
}
static_assert(trailing_in_expansion(3) == 3);

constexpr long trailing_applied_to_a_parameter(int a) {
  long acc = 0;
  template for (auto v : {1, 2}) {
    acc += [](auto q) -> long { return q; }(a);
  }
  return acc;
}
static_assert(trailing_applied_to_a_parameter(3) == 6);

constexpr long trailing_named(int) {
  long acc = 0;
  template for (auto v : {1, 2}) {
    auto l = [](auto q) -> long { return q * 10; };
    acc += l(v);
  }
  return acc;
}
static_assert(trailing_named(3) == 30);

constexpr long variable = []{
  long acc = 0;
  template for (auto v : {1, 2, 3}) {
    acc += [](auto q) -> long { return q; }(v);
  }
  return acc;
}();
static_assert(variable == 6);

struct P { int a, b; };
constexpr long trailing_in_case_condition(P p) {
  if (case [int x, int y] = p)
    return [](auto q) -> long { return q; }(x + y);
  return 0;
}
static_assert(trailing_in_case_condition(P{1, 2}) == 3);

// An or-pattern: the handler is copied for each alternative.
constexpr long trailing_in_or_pattern(P p) {
  if (case [0, int y] or [int y, 0] = p)
    return [](auto q) -> long { return q; }(y);
  return -1;
}
static_assert(trailing_in_or_pattern(P{0, 2}) == 2);
static_assert(trailing_in_or_pattern(P{3, 0}) == 3);
static_assert(trailing_in_or_pattern(P{1, 1}) == -1);

constexpr long trailing_in_match(P p) {
  return match (p) {
    case [0, int y] or [int y, 0] => [](auto q) -> long { return q; }(y);
    case [int x, int y] => [](auto q) -> long { return q; }(x * y);
  };
}
static_assert(trailing_in_match(P{3, 0}) == 3);
static_assert(trailing_in_match(P{3, 4}) == 12);

// The instantiation of the template that holds the code is what drains them, as
// it did.
template <class T> constexpr long trailing_in_template(T a) {
  long acc = 0;
  template for (auto v : {1, 2}) {
    acc += [](auto q) -> long { return q; }(v) + a;
  }
  return acc;
}
static_assert(trailing_in_template(10) == 23);
