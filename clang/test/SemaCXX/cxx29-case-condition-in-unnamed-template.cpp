// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A case condition in the declaration of a template is expanded by the
// instantiation. One in a template whose parameters have no names, in the
// default argument of the first template parameter, or in the declaration of an
// abbreviated function template was expanded where it is written, which was an
// assertion when the template was instantiated.

struct P {
  int a, b;
};
#define TWO                                                                    \
  do -> int {                                                                  \
    P p{0, 2};                                                                 \
    if (case [0, int a] or [int a, 0] = p) {                                   \
      do_return a;                                                             \
    }                                                                          \
    do_return 0;                                                               \
  }

template <class> auto trailing() -> decltype(TWO) { return 2; }
static_assert(__is_same(decltype(trailing<int>()), int));
template <class> constexpr int parameter(int (*)[TWO]) { return 2; }
static_assert(parameter<int>(nullptr) == 2);
template <class> constexpr int variable = TWO;
static_assert(variable<int> == 2);
template <class> concept Concept = TWO == 2;
static_assert(Concept<int>);
template <class> using Alias = int[TWO];
static_assert(sizeof(Alias<int>) == 2 * sizeof(int));
template <template <class> class, int...>
  requires(TWO == 2)
constexpr int clause() noexcept(TWO == 2) {
  return 2;
}
template <class> struct Q;
static_assert(noexcept(clause<Q>()) && clause<Q>() == 2);

template <int N = TWO> constexpr int first() { return N; }
static_assert(first() == 2);
template <class = int[TWO]> struct First {
  static constexpr int value = 2;
};
static_assert(First<>::value == 2);

template <class T> struct Class {
  template <class> static constexpr int member(int (*)[TWO]) { return 2; }
  static constexpr int abbreviated(auto, int (*)[TWO]) { return 2; }
  template <class> static constexpr int variable = TWO;
};
static_assert(Class<int>::member<int>(nullptr) == 2);
static_assert(Class<int>::abbreviated(1, nullptr) == 2);
static_assert(Class<int>::variable<int> == 2);
template <> template <class> constexpr int Class<long>::variable = 1 + TWO;
static_assert(Class<long>::variable<int> == 3);

constexpr auto function(auto x) -> decltype(TWO) { return x; }
static_assert(function(2) == 2);
constexpr int function(auto x, int (*)[TWO]) noexcept(TWO == 2)
  requires(TWO == 2)
{
  return x;
}
static_assert(noexcept(function(2, nullptr)) && function(2, nullptr) == 2);
constexpr int contract(auto x) pre(TWO == x) { return x; }
static_assert(contract(2) == 2);
constexpr int match_in_clause(auto x)
  requires(match (P{0, 2}) { case [0, int a] or [int a, 0] => a; case _ => 0; } == 2)
pre(match (P{0, 2}) { case [0, int a] or [int a, 0] => a; case _ => 0; } == x)
{
  return x;
}
static_assert(match_in_clause(2) == 2);

constexpr auto lambda = [](auto x, int (*)[TWO], int y = TWO) { return y; };
static_assert(lambda(1, nullptr) == 2);
constexpr auto with_head = []<int N = TWO>() { return N; };
static_assert(with_head() == 2);

// The code of an explicit specialization is not a template.
template <> constexpr int variable<long> = 1 + TWO;
static_assert(variable<long> == 3);
template <> constexpr int parameter<long>(int (*)[TWO]) { return TWO; }
static_assert(parameter<long>(nullptr) == 2);
