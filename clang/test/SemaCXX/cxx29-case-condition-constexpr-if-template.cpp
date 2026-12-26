// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// The condition of an `if constexpr` with a case condition that is built in a
// context that is transformed again (the body of a generic lambda in a
// template, an expansion statement of a template) is not evaluated there: the
// transformation that has the subject and the values evaluates it and selects
// the branch, whatever the pattern. A pattern that declares variables in an
// or-pattern, or a pack, is only completed by that transformation, and
// evaluating it before is not a constant expression.

struct Pair { int a; int b; };

// ---- a generic lambda in a function template --------------------------------

template <class T>
constexpr int lambda_or(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_or(1) == -1);

template <class T>
constexpr int lambda_or_matching(T) {
  constexpr Pair v{0, 7};
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_or_matching(1) == 7);

template <class T>
constexpr int lambda_or_first_alternative(T) {
  constexpr Pair v{9, 0};
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_or_first_alternative(1) == 9);

// Without an else branch: the variable the handler would set stays as it is.
template <class T>
constexpr int lambda_or_no_else(T) {
  constexpr Pair v{4, 5};
  int r = 3;
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { r = a; }
  };
  l(0);
  return r;
}
static_assert(lambda_or_no_else(1) == 3);

template <class T>
constexpr int lambda_or_no_else_matching(T) {
  constexpr Pair v{4, 0};
  int r = 3;
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { r = a; }
  };
  l(0);
  return r;
}
static_assert(lambda_or_no_else_matching(1) == 4);

// A statement after the condition, and a return in only one branch.
template <class T>
constexpr int lambda_or_return_in_then(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    int r = 10;
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    r += 1;
    return r;
  };
  return l(0);
}
static_assert(lambda_or_return_in_then(1) == 11);

// An else-if chain of case conditions.
template <class T>
constexpr int lambda_or_else_if(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else if constexpr (case [int b, 5] or [5, int b] = v) { return b + 100; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_or_else_if(1) == 104);

// The branch that is not selected is not instantiated: it uses a member the
// argument of the lambda does not have.
template <class T>
constexpr int lambda_or_discarded_else(T) {
  constexpr Pair v{0, 7};
  auto l = [&](auto w) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return w.missing; }
  };
  return l(0);
}
static_assert(lambda_or_discarded_else(1) == 7);

template <class T>
constexpr int lambda_or_discarded_then(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto w) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a + w.missing; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_or_discarded_then(1) == -1);

// The lambda is called with different arguments: each call selects again.
template <class T>
constexpr int lambda_or_two_calls(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto x) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a + x; }
    else { return -x; }
  };
  return l(1) * 100 + l(2);
}
static_assert(lambda_or_two_calls(1) == -102);

// A condition that is not a constant expression is still an error, reported
// where the lambda is instantiated.
template <class T>
int lambda_not_constant(T) {
  Pair v{4, 5};
  auto l = [&](auto) {
    if constexpr (case [int first, 0] = v) { return first; } // expected-error {{constexpr if condition is not a constant expression}}
    else { return -1; }
  };
  return l(0);
}
int use_not_constant() { return lambda_not_constant(1); }
// expected-note@* 0+ {{}}

// ---- a pattern that is not an or-pattern ------------------------------------

template <class T>
constexpr int lambda_plain(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [int first, 0] = v) { return first; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_plain(1) == -1);

template <class T>
constexpr int lambda_no_binding(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [4, 5] = v) { return 1; }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_no_binding(1) == 1);

// ---- a lambda that captures this in a class template ------------------------

template <class T, Pair V>
struct Holder {
  int base;
  constexpr int get(T) const {
    auto l = [this](auto) constexpr {
      if constexpr (case [int a, 0] or [0, int a] = V) { return a + base; }
      else { return base - 1; }
    };
    return l(0);
  }
  constexpr int get_no_else(T) const {
    int r = 0;
    auto l = [this, &r](auto) constexpr {
      if constexpr (case [int a, 0] or [0, int a] = V) { r = a + base; }
    };
    l(0);
    return r;
  }
};
static_assert(Holder<int, Pair{4, 5}>{100}.get(0) == 99);
static_assert(Holder<int, Pair{4, 0}>{100}.get(0) == 104);
static_assert(Holder<int, Pair{0, 6}>{100}.get(0) == 106);
static_assert(Holder<int, Pair{4, 5}>{100}.get_no_else(0) == 0);
static_assert(Holder<int, Pair{0, 6}>{100}.get_no_else(0) == 106);

template <class T>
struct StaticHolder {
  static constexpr Pair v{4, 5};
  int base;
  constexpr int get() const {
    auto l = [this](auto) constexpr {
      if constexpr (case [int a, 0] or [0, int a] = v) { return a + base; }
      else { return base - 1; }
    };
    return l(0);
  }
};
static_assert(StaticHolder<int>{100}.get() == 99);

// ---- a subject that is a template argument ----------------------------------

template <Pair V>
constexpr int nttp_lambda() {
  auto l = [](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = V) { return a; }
    else { return -1; }
  };
  return l(0);
}
static_assert(nttp_lambda<Pair{4, 5}>() == -1);
static_assert(nttp_lambda<Pair{4, 0}>() == 4);
static_assert(nttp_lambda<Pair{0, 6}>() == 6);

template <Pair V>
constexpr int nttp_function() {
  if constexpr (case [int a, 0] or [0, int a] = V) { return a; }
  else { return -1; }
}
static_assert(nttp_function<Pair{4, 5}>() == -1);
static_assert(nttp_function<Pair{0, 6}>() == 6);

// ---- an expansion statement over constant values ----------------------------

template <class T>
constexpr int expansion(T) {
  constexpr Pair vs[3] = {{4, 5}, {0, 7}, {9, 0}};
  int s = 0;
  template for (constexpr auto x : vs) {
    if constexpr (case [int a, 0] or [0, int a] = x) { s += a; }
    else { s += 100; }
  }
  return s;
}
static_assert(expansion(1) == 100 + 7 + 9);

template <class T>
constexpr int expansion_no_else(T) {
  constexpr Pair vs[3] = {{4, 5}, {0, 7}, {9, 0}};
  int s = 0;
  template for (constexpr auto x : vs) {
    if constexpr (case [int a, 0] or [0, int a] = x) { s += a; }
  }
  return s;
}
static_assert(expansion_no_else(1) == 7 + 9);

template <class T>
constexpr int expansion_in_lambda(T) {
  auto l = [](auto) constexpr {
    constexpr Pair vs[2] = {{4, 5}, {0, 7}};
    int s = 0;
    template for (constexpr auto x : vs) {
      if constexpr (case [int a, 0] or [0, int a] = x) { s += a; }
      else { s += 100; }
    }
    return s;
  };
  return l(0);
}
static_assert(expansion_in_lambda(1) == 100 + 7);

// ---- a pack ------------------------------------------------------------------

template <class T>
constexpr int lambda_pack(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [auto &&first, auto &&...rest] = v) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_pack(1) == 405);

// A pack in a pattern that does not match.
template <class T>
constexpr int lambda_pack_not_matching(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [auto &&first, 0, auto &&...rest] = v) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_pack_not_matching(1) == -1);

template <class T>
constexpr int lambda_pack_literal(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [4, auto &&...rest] = v) { return (0 + ... + rest); }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_pack_literal(1) == 5);

template <class T>
constexpr int lambda_pack_size(T) {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [auto &&...all] = v) { return int(sizeof...(all)); }
    else { return -1; }
  };
  return l(0);
}
static_assert(lambda_pack_size(1) == 2);

// A pack of a subject that depends on the argument of the lambda.
template <class T>
constexpr int lambda_pack_argument(T) {
  auto l = [](auto w) constexpr {
    if (case [auto &&first, auto &&...rest] = w) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l(Pair{4, 5});
}
static_assert(lambda_pack_argument(1) == 405);

template <class T>
constexpr int lambda_pack_argument_constexpr(T) {
  auto l = []<auto V>() constexpr {
    if constexpr (case [auto &&first, auto &&...rest] = V) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l.template operator()<Pair{4, 5}>();
}
static_assert(lambda_pack_argument_constexpr(1) == 405);

// ---- a context that is not a template ---------------------------------------

constexpr int plain_function(int seed) {
  constexpr Pair v{4, 5};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a + seed; }
  else { return -1 - seed; }
}
static_assert(plain_function(1) == -2);

constexpr int plain_function_matching(int seed) {
  constexpr Pair v{0, 5};
  if constexpr (case [int a, 0] or [0, int a] = v) { return a + seed; }
  else { return -1 - seed; }
}
static_assert(plain_function_matching(1) == 6);

constexpr int plain_lambda() {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return -1; }
  };
  return l(0);
}
static_assert(plain_lambda() == -1);

constexpr int plain_lambda_matching() {
  constexpr Pair v{0, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [int a, 0] or [0, int a] = v) { return a; }
    else { return -1; }
  };
  return l(0);
}
static_assert(plain_lambda_matching() == 5);

constexpr int plain_expansion() {
  constexpr Pair vs[3] = {{4, 5}, {0, 7}, {9, 0}};
  int s = 0;
  template for (constexpr auto x : vs) {
    if constexpr (case [int a, 0] or [0, int a] = x) { s += a; }
    else { s += 100; }
  }
  return s;
}
static_assert(plain_expansion() == 116);

constexpr int plain_pack() {
  constexpr Pair v{4, 5};
  auto l = [&](auto) constexpr {
    if constexpr (case [auto &&first, auto &&...rest] = v) {
      return first * 100 + (0 + ... + rest);
    }
    else { return -1; }
  };
  return l(0);
}
static_assert(plain_pack() == 405);
