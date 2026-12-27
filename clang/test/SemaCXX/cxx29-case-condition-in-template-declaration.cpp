// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A case condition with alternatives (`or`) in a do-expression that is written
// in the declaration of a template (not in its body: the trailing return type,
// the requires-clause, the default template argument, the noexcept-specifier,
// the initializer of a variable template, an alias template, a concept) is
// instantiated with the arguments of the template, as it is in a body. The
// context there is not dependent (a do-expression has a function context of
// its own, hidden, whose parents are not templates), and the condition was
// expanded where it was written: the instantiation transformed the expansion
// (an assertion; without assertions the handler was dropped).
//
// The subject is `p`, which does not depend on the template parameter.

// expected-no-diagnostics

struct P { int a, b; };

// The first alternative matches, with a = 2 (the second does not: its second
// element is 2, not 0).
#define FIRST_ALTERNATIVE_VALUE                                                \
  do {                                                                         \
    P p{0, 2};                                                                 \
    if (case [0, int a] or [int a, 0] = p) {                                   \
      do_return a;                                                             \
    }                                                                          \
    do_return -1;                                                              \
  }

template <class T>
auto trailing(T) -> decltype(FIRST_ALTERNATIVE_VALUE) { return 0; }
static_assert(__is_same(decltype(trailing(1)), int));

template <class T>
  requires (do {
    P p{0, 2};
    if (case [0, int a] or [int a, 0] = p) { do_return a == 2; }
    do_return false;
  })
constexpr int constrained(T) { return 1; }
static_assert(constrained(1) == 1);

template <class T>
  requires (do {
    P p{0, 2};
    if (case [0, int a] or [int a, 0] = p) { do_return a == 3; }
    do_return false;
  })
constexpr int constrained2(T) { return 1; }
template <class T> constexpr int constrained2(T, int = 0) { return 2; }
static_assert(constrained2(1) == 2); // the first one is not satisfied

template <class T, int N = (FIRST_ALTERNATIVE_VALUE)>
constexpr int defaulted(T) { return N; }
static_assert(defaulted(1) == 2);

template <class T>
constexpr int exception_specified(T) noexcept(do {
  P p{0, 2};
  if (case [0, int a] or [int a, 0] = p) { do_return a == 2; }
  do_return false;
}) { return 3; }
static_assert(noexcept(exception_specified(1)));

template <class T>
constexpr int variable_template = (FIRST_ALTERNATIVE_VALUE) + sizeof(T);
static_assert(variable_template<char> == 3);

template <class T>
using Alias = decltype(FIRST_ALTERNATIVE_VALUE);
static_assert(__is_same(Alias<int>, int));

template <class T>
concept Satisfied = (do {
  P p{0, 2};
  if (case [0, int a] or [int a, 0] = p) { do_return a == 2; }
  do_return false;
});
static_assert(Satisfied<int>);

// The other statements that have a case condition.
template <class T>
auto in_while(T) -> decltype(do {
  P p{0, 2};
  while (case [0, int a] or [int a, 0] = p) { do_return a; }
  do_return -1;
}) { return 0; }
static_assert(__is_same(decltype(in_while(1)), int));

// A template that is explicitly specialized declares nothing: the code in the
// specialization is not instantiated.
template <class T> constexpr int specialized = 0;
template <> constexpr int specialized<int> = (FIRST_ALTERNATIVE_VALUE);
static_assert(specialized<int> == 2);
