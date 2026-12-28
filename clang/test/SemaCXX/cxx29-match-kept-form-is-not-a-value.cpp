// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// A match that the instantiation of a template makes (its arms and the
// alternatives of its or-patterns are chosen then) is not a value where the
// template is written, also when nothing in it depends on a template
// parameter: the check of the initializer of a constexpr variable, the
// evaluation of a static data member, of an array bound, of an enumerator, of
// the condition of `if constexpr` and of a static_assert in a template do not
// evaluate it before. The partial specialization of a variable template (the
// first case below) was rejected with "constexpr variable 'v<T *>' must be
// initialized by a constant expression". The values are computed by hand:
// with `P{3, 0}` the first alternative `[0, int a]` fails on 3, the second
// binds a = 3.
struct P { int a, b; };

namespace partial_specialization_of_variable_template {
template <class T> constexpr int v = 0;
template <class T> constexpr int v<T *> = match constexpr (P{3, 0}) -> int {
  case [0, int a] or [int a, 0] => a;
  case _ => 4;
};
static_assert(v<int *> == 3);
static_assert(v<int> == 0);
} // namespace partial_specialization_of_variable_template

namespace primary_variable_template {
template <class T> constexpr int v = match constexpr (P{2, 1}) -> int {
  case [0, int a] or [int a, 0] => a;
  case _ => 4;
};
static_assert(v<int> == 4);
} // namespace primary_variable_template

namespace static_data_member {
template <class T> struct S {
  static constexpr int v = match constexpr (P{0, 5}) -> int {
    case [0, int a] or [int a, 0] => a;
    case _ => 4;
  };
};
static_assert(S<int>::v == 5);

template <class T> struct U {
  static constexpr int w = match (P{6, 0}) -> int {
    case [0, int a] or [int a, 0] => a;
    case _ => 4;
  };
};
static_assert(U<int>::w == 6);

template <class T> struct Out { static const int v; };
template <class T> constexpr int Out<T>::v = match (P{0, 7}) -> int {
  case [0, int a] or [int a, 0] => a;
  case _ => 4;
};
static_assert(Out<int>::v == 7);

template <class T> struct Base { static constexpr int v = 0; };
template <class T> struct Base<T *> {
  static constexpr int v = match (P{0, 8}) -> int {
    case [0, int a] or [int a, 0] => a;
    case _ => 4;
  };
};
static_assert(Base<int *>::v == 8);
} // namespace static_data_member

namespace in_a_template_body {
template <class T> constexpr int local() {
  constexpr int k = match (P{0, 9}) -> int {
    case [0, int a] or [int a, 0] => a;
    case _ => 4;
  };
  return k;
}
static_assert(local<int>() == 9);

template <class T> constexpr int constexpr_if(T) {
  if constexpr (match (P{0, 1}) -> bool {
                  case [0, int a] or [int a, 0] => a == 1;
                  case _ => false;
                })
    return 1;
  else
    return 2;
}
static_assert(constexpr_if(0) == 1);

template <class T> struct Sizes {
  static_assert(match (P{0, 1}) -> bool {
    case [0, int a] or [int a, 0] => a == 1;
    case _ => false;
  });
  enum { E = match (P{0, 1}) -> int { case [0, int a] or [int a, 0] => a + 10; case _ => 4; } };
  char c[match (P{0, 1}) -> int { case [0, int a] or [int a, 0] => a + 1; case _ => 4; }];
};
static_assert(Sizes<int>::E == 11);
static_assert(sizeof(Sizes<int>) == 2);

template <class T>
using Array = int[match (P{0, 1}) -> int { case [0, int a] or [int a, 0] => a + 1; case _ => 4; }];
static_assert(sizeof(Array<int>) == 2 * sizeof(int));
} // namespace in_a_template_body
