// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A constexpr match in the initializer of a variable template, in a default
// argument and in a default template argument is selected by the
// instantiation, with all its arms: the arms after the selected one still
// make it exhaustive.

// ---- the initializer of a variable template ------------------------------------

template <class T> constexpr int first_arm = match constexpr (4) { case 4 => 1; case _ => 0; };
template <class T> constexpr int middle_arm = match constexpr (4) { case 3 => 2; case 4 => 1; case _ => 0; };
template <class T> constexpr int last_arm = match constexpr (4) { case 3 => 2; case 5 => 3; case _ => 7; };
template <class T> constexpr int binding_arm = match constexpr (4) { case int x => x + 1; };
template <class T> constexpr T typed_arm = match constexpr (4) -> T { case 4 => 1; case _ => 0; };
template <class T> constexpr int wide_arm = match constexpr (4) { case 4 => 1; case 5 => 2; case _ => 0; };

static_assert(first_arm<int> == 1);
static_assert(middle_arm<int> == 1);
static_assert(last_arm<int> == 7);
static_assert(binding_arm<int> == 5);
static_assert(typed_arm<long> == 1);
static_assert(wide_arm<char> == 1);

// A guard, an alternative choice.
template <class T> constexpr int guarded = match constexpr (4) { case int x if (true) => 1; case _ => 0; };
template <class T> constexpr int guard_fails = match constexpr (4) { case 3 => 2; case int x if (false) => 1; case _ => 0; };
template <class T> constexpr int alternatives = match constexpr (4) { case 3 or 4 => 1; case _ => 0; };
static_assert(guarded<int> == 1);
static_assert(guard_fails<int> == 0);
static_assert(alternatives<int> == 1);

// An arm that is not selected is not instantiated.
template <class T> constexpr int unselected = match constexpr (4) { case 4 => 1; case _ => T::missing; };
static_assert(unselected<int> == 1);

// A variable template that names its parameter in the arm that is selected.
template <class T> constexpr int named = match constexpr (4) { case 4 => sizeof(T); case _ => 0; };
static_assert(named<short> == sizeof(short));

// The subject is a constant of the declaration.
struct Pair { int a, b; };
template <class T> constexpr Pair pair_value{1, 2};
template <class T> constexpr int in_pair = match constexpr (pair_value<T>) { case [1, int b] => b; case _ => 0; };
static_assert(in_pair<int> == 2);

// A full specialization is not a template: it is selected where it is written.
template <class T> constexpr int specialized = 0;
template <> constexpr int specialized<int> = match constexpr (4) { case 4 => 1; case _ => 0; };
static_assert(specialized<int> == 1);

// ---- a default argument -------------------------------------------------------

template <class T> constexpr int default_argument(int x = match constexpr (4) { case 4 => 1; case _ => 0; }) {
  return x;
}
static_assert(default_argument<int>() == 1);
static_assert(default_argument<int>(5) == 5);

struct Holder {
  template <class T> static constexpr int member(int x = match constexpr (6) { case 5 => 1; case 6 => 2; case _ => 0; }) {
    return x;
  }
};
static_assert(Holder::member<int>() == 2);

template <class T> struct Member {
  constexpr int call(int x = match constexpr (4) { case 4 => 1; case _ => 0; }) const { return x; }
};
static_assert(Member<int>{}.call() == 1);

// ---- a default template argument ----------------------------------------------

template <class T, int N = match constexpr (4) { case 4 => 1; case _ => 0; }>
struct Argument { static constexpr int value = N; };
static_assert(Argument<int>::value == 1);

template <int N = match constexpr (4) { case 3 => 5; case 4 => 6; case _ => 0; }>
struct First { static constexpr int value = N; };
static_assert(First<>::value == 6);

// ---- members of a class template and a partial specialization ----------------

template <class T> struct Members {
  int m = match constexpr (4) { case 4 => 1; case _ => 0; };
  static constexpr int sm = match constexpr (4) { case 4 => 1; case _ => 0; };
  constexpr int g(int x = match constexpr (4) { case 4 => 1; case _ => 0; }) const { return x; }
};
static_assert(Members<int>{}.m == 1);
static_assert(Members<int>::sm == 1);
static_assert(Members<int>{}.g() == 1);

template <class T> struct Partial { static constexpr int v = 0; };
template <class T> struct Partial<T *> {
  static constexpr int v = match constexpr (4) { case 4 => 1; case _ => 0; };
};
static_assert(Partial<int *>::v == 1);

// ---- outside a template the match is selected where it is written -----------

constexpr int plain = match constexpr (4) { case 4 => 1; case _ => 0; };
static_assert(plain == 1);
