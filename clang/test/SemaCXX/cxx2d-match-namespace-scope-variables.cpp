// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The variables of a match expression belong to the match ([expr.match]): the
// pattern variables, the variable that holds the subject. A match that is not
// in a function body, in the initializer of a variable at namespace scope, in a
// default member initializer, in a default argument, has no function to
// declare them in, and declared them in the namespace or the class. Two of them
// that bound the same name conflicted, a variable template whose initializer is
// a match could not be instantiated twice, and a pattern variable that a nested
// match took for its subject was a variable with static storage duration that
// is not constant. They are declared in a hidden function-like context of their
// own now, as the variables of a do-expression are.
//
// Each form is in its own declaration so that a regression names the form that
// broke.

namespace two_initializers {
constexpr int a = match (1) -> int { case int x => x; };
constexpr int b = match (2) -> int { case int x => x; };
static_assert(a + b == 3);
} // namespace two_initializers

// Two matches of one initializer.
constexpr int sum_of_two = match (1) -> int { case int s => s; } + match (2) -> int { case int s => s; };
static_assert(sum_of_two == 3);

// The name of a pattern variable is not declared in the namespace: it is not
// found after the match, and it does not conflict with a declaration of that
// name.
constexpr int hidden_name = match (5) -> int { case int hidden => hidden; };
constexpr int hidden = 7;
static_assert(hidden_name == 5 && hidden == 7);

int later_use() {
  return unrelated_name; // expected-error {{use of undeclared identifier 'unrelated_name'}}
}
constexpr int unrelated = match (1) -> int { case int unrelated_name => unrelated_name; };

// The pattern variable of a variable template is declared once per
// instantiation.
namespace variable_template {
template <int N> constexpr int vt = match (N) -> int { case int vx => vx; };
static_assert(vt<3> == 3);
static_assert(vt<4> == 4);
static_assert(vt<3> + vt<4> == 7);
} // namespace variable_template

template <class T> constexpr T typed_vt = match (T(6)) -> T { case T tx => tx; };
static_assert(typed_vt<int> == 6);
static_assert(typed_vt<long> == 6);
static_assert(typed_vt<char> == 6);

// A match nested in the handler of a match, whose subject is a pattern variable
// of the outer one.
namespace nested {
constexpr int f() { return match (5) -> int { case int bx => match (bx) -> int { case int by => by; }; }; }
static_assert(f() == 5);
constexpr int g = match (5) -> int { case int bx => match (bx) -> int { case int by => by; }; };
static_assert(g == 5);
constexpr int h = match (5) -> int { case int bx => match (bx + 1) -> int { case int by => bx + by; }; };
static_assert(h == 11);
constexpr int deep = match (1) -> int {
  case int p1 => match (p1 + 1) -> int {
    case int p2 => match (p2 + 1) -> int {
      case int p3 => p1 * 100 + p2 * 10 + p3;
    };
  };
};
static_assert(deep == 123);
} // namespace nested

// A variable of each alternative of an or-pattern.
namespace or_pattern {
struct P {
  int a;
  int b;
};
constexpr int first = match (P{0, 7}) -> int { case [0, int v] or [int v, 0] => v; case _ => -1; };
constexpr int second = match (P{9, 0}) -> int { case [0, int v] or [int v, 0] => v; case _ => -1; };
static_assert(first == 7);
static_assert(second == 9);
} // namespace or_pattern

// A structured binding pattern, a reference pattern variable and a projected
// subject.
namespace bindings {
struct Q {
  int a;
  int b;
};
constexpr int decomposed = match (Q{3, 4}) -> int { case [int qa, int qb] => qa * 10 + qb; };
static_assert(decomposed == 34);
constexpr Q global_q{5, 6};
constexpr int by_reference = match (global_q) -> int { case [const int &qa, const int &qb] => qa + qb; };
static_assert(by_reference == 11);
constexpr const int *address_of_global = match (global_q) -> const int * { case [const int &, const int &qb] => &qb; };
static_assert(address_of_global == &global_q.b);
} // namespace bindings

// A guard, and the init-statement of a match, declare variables too.
namespace guards_and_init {
constexpr int guarded = match (4) -> int { case int g if (g > 3) => g; case _ => 0; };
constexpr int guarded_again = match (2) -> int { case int g if (g > 3) => g; case _ => 0; };
static_assert(guarded == 4 && guarded_again == 0);
constexpr int with_init = match (int k = 8; k) -> int { case int m => m + k; };
constexpr int with_init_again = match (int k = 9; k) -> int { case int m => m + k; };
static_assert(with_init == 16 && with_init_again == 18);
} // namespace guards_and_init

// A match test declares its variables as well.
namespace match_test {
static_assert(match (3, case int t));
static_assert(match (4, case int t));
constexpr bool tested = match (5, case int t);
constexpr bool tested_again = match (6, case int t);
static_assert(tested && tested_again);
} // namespace match_test

// The same in a class: a static data member, a default member initializer, a
// default argument.
namespace in_a_class {
struct S {
  static constexpr int v = match (3) -> int { case int q => q; };
  static constexpr int w = match (4) -> int { case int q => q; };
  int m = match (5) -> int { case int q => q; };
  int n = match (6) -> int { case int q => q; };
  int k = match (m) -> int { case int q => q + 1; };
};
static_assert(S::v == 3 && S::w == 4);
static_assert(S{}.m == 5 && S{}.n == 6 && S{}.k == 6);
static_assert(S{7}.k == 8);

constexpr int with_default(int a = match (2) -> int { case int d => d; }, int b = match (3) -> int { case int d => d; }) {
  return a * 10 + b;
}
static_assert(with_default() == 23);
static_assert(with_default(4) == 43);

template <class T>
struct Templated {
  T m = match (T(5)) -> T { case T q => q; };
  static constexpr T s = match (T(7)) -> T { case T q => q; };
};
static_assert(Templated<int>{}.m == 5 && Templated<long>{}.m == 5);
static_assert(Templated<int>::s == 7 && Templated<long>::s == 7);
} // namespace in_a_class

// A match in a lambda, in a do-expression and in a function keeps declaring its
// variables where it did.
namespace in_functions {
constexpr int in_function() { return match (1) -> int { case int x => x; } + match (2) -> int { case int x => x; }; }
static_assert(in_function() == 3);
constexpr auto lambda = [] { return match (3) -> int { case int x => x; }; };
static_assert(lambda() == 3);
constexpr int in_do_expression = do { do_return match (4) -> int { case int x => x; }; };
static_assert(in_do_expression == 4);
constexpr int do_in_match = match (5) -> int { case int x => do { do_return x; }; };
static_assert(do_in_match == 5);
} // namespace in_functions

// A subject that names a variable of the match is read, not copied from the
// namespace: a second declaration of the same name is a different variable.
namespace ordinary_conflicts_remain {
constexpr int pattern = match (1) -> int { case int dup => dup; };
int dup = 3; // expected-note {{previous definition is here}}
int dup = 4; // expected-error {{redefinition of 'dup'}}
} // namespace ordinary_conflicts_remain
