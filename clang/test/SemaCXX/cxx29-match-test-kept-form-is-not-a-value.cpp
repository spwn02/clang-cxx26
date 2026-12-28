// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A test (`match (subject, case pattern)`, and the condition `if (case pattern
// = subject)`) with an or-pattern that declares variables, in a template, is
// made when the template is instantiated (the alternative is chosen then), and
// is not a value that anything evaluates where it is written, also when its
// subject and pattern do not depend on a template parameter: the check of the
// initializer of a constexpr variable, `if constexpr`, the noexcept-specifier
// and the initializer of a static data member rejected it ("must be initialized
// by a constant expression"). The values are computed by hand: with P{3, 0}
// the first alternative `[0, int a]` fails on 3, the second binds a = 3.
struct P { int a, b; };

template <class T> constexpr bool variable = false;
template <class T> constexpr bool variable<T *> =
    match (P{3, 0}, case [0, int a] or [int a, 0]);
static_assert(variable<int *>);
static_assert(!variable<int>);

template <class T> constexpr int local_constexpr() {
  constexpr bool k = match (P{3, 0}, case [0, int a] or [int a, 0]);
  return k;
}
static_assert(local_constexpr<int>() == 1);

template <class T> constexpr int constexpr_if() {
  if constexpr (match (P{3, 0}, case [0, int a] or [int a, 0]))
    return 1;
  else
    return 2;
}
static_assert(constexpr_if<int>() == 1);

template <class T> constexpr int constexpr_if_condition() {
  if constexpr (case [0, int a] or [int a, 0] = P{3, 0})
    return 1;
  else
    return 0;
}
static_assert(constexpr_if_condition<int>() == 1);

template <class T> struct Member {
  static constexpr bool value = match (P{3, 0}, case [0, int a] or [int a, 0]);
};
static_assert(Member<int>::value);

template <class T>
void exception_specification() noexcept(
    match (P{3, 0}, case [0, int a] or [int a, 0])) {}
static_assert(noexcept(exception_specification<int>()));

template <class T>
  requires(match (P{3, 0}, case [0, int a] or [int a, 0]))
constexpr int constrained() { return 1; }
static_assert(constrained<int>() == 1);
