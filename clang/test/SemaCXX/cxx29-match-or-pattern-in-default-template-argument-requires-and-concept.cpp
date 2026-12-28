// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match with an or-pattern that declares variables, in a place that is
// instantiated and where nothing depends on a template parameter: a default
// template argument, a noexcept-specifier, a requires-clause, a concept. It
// was made where it is written (its alternatives chosen once) and made again
// by each instantiation from what the first made, which chooses the
// alternatives for each of them again: "or-pattern alternative is redundant"
// for both alternatives, a constraint that was not satisfied (the
// substituted constraint was an error), a noexcept-specifier that was
// ill-formed. The match is made when the template is instantiated now, as the
// match in the body of a function template is. The values are computed by
// hand: P{0, 1} makes the first alternative `[0, int a]` bind a = 1, and
// P{2, 0} makes the second alternative bind a = 2.
struct P { int a, b; };

template <class T,
          int N = match (P{0, 1}) -> int {
            case [0, int a] or [int a, 0] => a + 4;
            case _ => 4;
          }>
struct DefaultTemplateArgument { static constexpr int v = N; };
static_assert(DefaultTemplateArgument<int>::v == 5);
static_assert(DefaultTemplateArgument<int, 9>::v == 9);

template <class T,
          int N = match constexpr (P{2, 0}) -> int {
            case [0, int a] or [int a, 0] => a;
            case _ => 4;
          }>
struct DefaultConstexprTemplateArgument { static constexpr int v = N; };
static_assert(DefaultConstexprTemplateArgument<int>::v == 2);

template <class T>
void exception_specification() noexcept(match (P{0, 1}) -> bool {
  case [0, int a] or [int a, 0] => a == 1;
  case _ => false;
}) {}
static_assert(noexcept(exception_specification<int>()));

template <class T>
void throwing_exception_specification() noexcept(match (P{0, 1}) -> bool {
  case [0, int a] or [int a, 0] => a == 2;
  case _ => false;
}) {}
static_assert(!noexcept(throwing_exception_specification<int>()));

template <class T>
  requires(match (P{0, 1}) -> bool {
    case [0, int a] or [int a, 0] => a == 1;
    case _ => false;
  })
constexpr int constrained() { return 1; }
template <class T> constexpr int constrained() { return 2; }
static_assert(constrained<int>() == 1);

template <class T>
  requires(match (P{0, 1}) -> bool {
    case [0, int a] or [int a, 0] => a == 2;
    case _ => false;
  })
constexpr int not_satisfied() { return 1; }
template <class T> constexpr int not_satisfied() { return 2; }
static_assert(not_satisfied<int>() == 2);

template <class T>
concept Satisfied = match (P{0, 1}) -> bool {
  case [0, int a] or [int a, 0] => a == 1;
  case _ => false;
};
static_assert(Satisfied<int>);

template <class T>
concept Combined = sizeof(T) > 0 && match (P{0, 1}) -> bool {
  case [0, int a] or [int a, 0] => a == 2;
  case _ => false;
};
static_assert(!Combined<int>);

template <class T>
concept Constexpr = match constexpr (P{2, 0}) -> bool {
  case [0, int a] or [int a, 0] => a == 2;
  case _ => false;
};
static_assert(Constexpr<int>);
