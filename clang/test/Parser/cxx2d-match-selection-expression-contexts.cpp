// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wno-unused-value -verify %s

// A match selection is an expression wherever one is: after a comma, as a
// template argument, as the operand of sizeof without parentheses and as the
// argument of alignas. The name `match` that it begins with is not looked up as
// a type or an entity before the selection is recognized; a type, a function or
// a variable named `match` is still what it names.

// expected-no-diagnostics

// ---- after the comma operator ------------------------------------------------

constexpr int comma_in_parentheses() {
  int a = (0, match (2) -> int { case int x => x; });
  return a;
}
static_assert(comma_in_parentheses() == 2);

constexpr int comma_chain() {
  return (1, 2, match (3) -> int { case int x => x + 1; });
}
static_assert(comma_chain() == 4);

constexpr int comma_statement() {
  int y = 0;
  y = 7, match (2) -> int { case int x => x; };
  return y;
}
static_assert(comma_statement() == 7);

constexpr int comma_in_for() {
  int y = 0;
  for (int i = 0; i < 2; ++i, match (2) -> int { case int x => x; })
    y += i;
  return y;
}
static_assert(comma_in_for() == 1);

// ---- as a template argument --------------------------------------------------

template <int N> struct B { static constexpr int value = N; };

B<match (3) -> int { case int x => x; }> b3;
static_assert(B<match (3) -> int { case int x => x + 1; }>::value == 4);

template <int N> struct W { static constexpr int value = N; };
W<match (4) { case 4 => 1; case _ => 0; }> w4;
static_assert(W<match (5) { case 4 => 1; case _ => 0; }>::value == 0);

template <class T, int N> struct Two { static constexpr int value = N; };
static_assert(Two<int, match (3) -> int { case int x => x; }>::value == 3);

// ---- sizeof and alignas ------------------------------------------------------

constexpr unsigned size_of_selection = sizeof match (8) -> int { case int x => x; };
static_assert(size_of_selection == sizeof(int));

constexpr unsigned size_of_wide = sizeof match (8) -> long { case int x => x; };
static_assert(size_of_wide == sizeof(long));

alignas(match (8) -> int { case int x => x; }) char aligned_by_selection[8];
static_assert(alignof(decltype(aligned_by_selection)) == 1);

struct alignas(match (16) -> int { case int x => x; }) Aligned { char c; };
static_assert(alignof(Aligned) == 16);

// ---- a function named match --------------------------------------------------

namespace function_named_match {
constexpr int match(int x) { return x; }

constexpr int comma = (0, match(2));
static_assert(comma == 2);

template <int N> struct S { static constexpr int value = N; };
S<match(3)> s;
static_assert(S<match(5)>::value == 5);

constexpr unsigned size_of_call = sizeof match(8);
static_assert(size_of_call == sizeof(int));

alignas(match(8)) char aligned[8];
struct alignas(match(16)) Aligned { char c; };
static_assert(alignof(Aligned) == 16);

constexpr int in_function() {
  int y = 0;
  y = 1, match(2);
  return (y, match(4));
}
static_assert(in_function() == 4);
} // namespace function_named_match

// ---- a function object named match -------------------------------------------

namespace variable_named_match {
struct F {
  constexpr int operator()(int x) const { return x; }
};
constexpr F match;

constexpr int comma = (0, match(2));
static_assert(comma == 2);

template <int N> struct S { static constexpr int value = N; };
static_assert(S<match(3)>::value == 3);

constexpr unsigned size_of_call = sizeof match(8);
static_assert(size_of_call == sizeof(int));

alignas(match(8)) char aligned[8];
} // namespace variable_named_match

// ---- a type named match ------------------------------------------------------

namespace type_named_match {
struct match {
  constexpr match(int x) : value(x) {}
  int value;
};

constexpr int comma = (0, match(2)).value;
static_assert(comma == 2);

template <class T> struct S { static constexpr int size = sizeof(T); };
static_assert(S<match>::size == sizeof(int));

constexpr unsigned size_of_temporary = sizeof match(8);
static_assert(size_of_temporary == sizeof(match));
} // namespace type_named_match

// ---- a function template named match -----------------------------------------

namespace template_named_match {
template <class T> constexpr T match(T x) { return x; }

constexpr int comma = (0, match<int>(2));
static_assert(comma == 2);

template <int N> struct S { static constexpr int value = N; };
static_assert(S<match<int>(3)>::value == 3);
static_assert(S<match(4)>::value == 4);
} // namespace template_named_match
