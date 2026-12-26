// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6 [stmt.pre]: a case condition whose pattern selects between
// alternatives (an or-pattern, a braced alternative, a pack of an inferred
// arity) is expanded into one instantiation per candidate, and the statement
// that holds the condition keeps an empty placeholder for the handler: the
// written handler is in the instantiations. A statement inside the handler of
// another such statement is transformed once for every candidate of the outer
// one, and used to lose its own handler (the inner statement had been expanded
// already, and a transformation does not find the handler of an expanded
// statement): the program compiled and the inner handler never ran. The checks
// below evaluate the functions, so a lost handler is a failed static_assert.

struct P { int a, b; };

// A braced outer statement, a braced inner statement.
constexpr int braced(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return 100 + v * 10 + w;
  }
  return -1;
}
static_assert(braced({0, 3}, {1, 4}) == 134);
static_assert(braced({3, 0}, {4, 1}) == 134);
static_assert(braced({0, 3}, {4, 1}) == 134);
static_assert(braced({5, 5}, {1, 4}) == -1);
static_assert(braced({0, 3}, {5, 5}) == -1);

// No braces around the outer handler.
constexpr int unbraced(P p, P q) {
  if (case [0, int v] or [int v, 0] = p)
    if (case [1, int w] or [int w, 1] = q)
      return 200 + v * 10 + w;
  return -1;
}
static_assert(unbraced({0, 3}, {1, 4}) == 234);
static_assert(unbraced({3, 0}, {4, 1}) == 234);
static_assert(unbraced({5, 5}, {1, 4}) == -1);

// The outer statement is a loop.
constexpr int in_while(P p, P q) {
  int r = -1;
  while (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      r = 300 + v * 10 + w;
      break;
    }
    break;
  }
  return r;
}
static_assert(in_while({0, 3}, {1, 4}) == 334);
static_assert(in_while({3, 0}, {4, 1}) == 334);
static_assert(in_while({0, 3}, {5, 5}) == -1);

constexpr int in_for(P p, P q) {
  int r = -1;
  for (int i = 5; case [0, int v] or [int v, 0] = p; ++i) {
    if (case [1, int w] or [int w, 1] = q) {
      r = 400 + v * 10 + w + i;
      break;
    }
    break;
  }
  return r;
}
static_assert(in_for({0, 3}, {1, 4}) == 439);
static_assert(in_for({3, 0}, {4, 1}) == 439);
static_assert(in_for({0, 3}, {5, 5}) == -1);

// The inner statement is a loop.
constexpr int inner_while(P p, P q) {
  int r = -1;
  if (case [0, int v] or [int v, 0] = p) {
    while (case [1, int w] or [int w, 1] = q) {
      r = 500 + v * 10 + w;
      break;
    }
  }
  return r;
}
static_assert(inner_while({0, 3}, {1, 4}) == 534);
static_assert(inner_while({3, 0}, {4, 1}) == 534);
static_assert(inner_while({0, 3}, {5, 5}) == -1);

constexpr int inner_for(P p, P q) {
  int r = -1;
  if (case [0, int v] or [int v, 0] = p) {
    for (int i = 6; case [1, int w] or [int w, 1] = q; ++i) {
      r = 600 + v * 10 + w + i;
      break;
    }
  }
  return r;
}
static_assert(inner_for({0, 3}, {1, 4}) == 640);
static_assert(inner_for({3, 0}, {4, 1}) == 640);
static_assert(inner_for({0, 3}, {5, 5}) == -1);

// An outer statement whose pattern needs no expansion.
constexpr int plain_outer(P p, P q) {
  if (case [0, int v] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return 800 + v * 10 + w;
  }
  return -1;
}
static_assert(plain_outer({0, 3}, {1, 4}) == 834);
static_assert(plain_outer({0, 3}, {4, 1}) == 834);
static_assert(plain_outer({3, 0}, {1, 4}) == -1);

// The inner statement is in the else branch, which is not part of the handler.
constexpr int in_else(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    return 1;
  } else {
    if (case [1, int w] or [int w, 1] = q)
      return 900 + w;
  }
  return -1;
}
static_assert(in_else({5, 5}, {1, 4}) == 904);
static_assert(in_else({5, 5}, {4, 1}) == 904);
static_assert(in_else({0, 3}, {1, 4}) == 1);
static_assert(in_else({5, 5}, {5, 5}) == -1);

// Three levels.
constexpr int three_levels(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      if (case [2, int x] or [int x, 2] = r)
        return 1000 + v * 100 + w * 10 + x;
    }
  }
  return -1;
}
static_assert(three_levels({0, 3}, {1, 4}, {2, 5}) == 1345);
static_assert(three_levels({3, 0}, {4, 1}, {5, 2}) == 1345);
static_assert(three_levels({3, 0}, {4, 1}, {5, 5}) == -1);
static_assert(three_levels({3, 0}, {5, 5}, {5, 2}) == -1);

// The handler of a match arm that has an or-pattern, and of one that has not.
constexpr int in_match_arm(P p, P q) {
  match (p) {
    case [0, int v] or [int v, 0] => {
      if (case [1, int w] or [int w, 1] = q)
        return 1100 + v * 10 + w;
      return -2;
    }
    case _ => return -1;
  }
}
static_assert(in_match_arm({0, 3}, {1, 4}) == 1134);
static_assert(in_match_arm({3, 0}, {4, 1}) == 1134);
static_assert(in_match_arm({0, 3}, {5, 5}) == -2);
static_assert(in_match_arm({5, 5}, {1, 4}) == -1);

constexpr int in_plain_match_arm(P p, P q) {
  match (p) {
    case [7, int v] => {
      if (case [1, int w] or [int w, 1] = q)
        return 1200 + v * 10 + w;
      return -2;
    }
    case _ => return -1;
  }
}
static_assert(in_plain_match_arm({7, 3}, {1, 4}) == 1234);
static_assert(in_plain_match_arm({7, 3}, {4, 1}) == 1234);
static_assert(in_plain_match_arm({7, 3}, {5, 5}) == -2);
static_assert(in_plain_match_arm({5, 5}, {1, 4}) == -1);

// An arm that follows a plain arm: any arm may be the one that makes the match
// need an expansion.
constexpr int in_later_arm(P p, P q) {
  match (p) {
    case [7, int u] => {
      if (case [1, int w] or [int w, 1] = q)
        return 1300 + u * 10 + w;
      return -2;
    }
    case [0, int v] or [int v, 0] => return 1400 + v;
    case _ => return -1;
  }
}
static_assert(in_later_arm({7, 3}, {1, 4}) == 1334);
static_assert(in_later_arm({7, 3}, {4, 1}) == 1334);
static_assert(in_later_arm({0, 3}, {1, 4}) == 1403);
static_assert(in_later_arm({7, 3}, {5, 5}) == -2);

// if constexpr, as the outer and as the inner statement.
constexpr int constexpr_outer(P q) {
  if constexpr (case [0, int v] or [int v, 0] = P{0, 5}) {
    if (case [1, int w] or [int w, 1] = q)
      return 1600 + v * 10 + w;
  }
  return -1;
}
static_assert(constexpr_outer({1, 4}) == 1654);
static_assert(constexpr_outer({4, 1}) == 1654);
static_assert(constexpr_outer({5, 5}) == -1);

constexpr int constexpr_inner(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    if constexpr (case [1, int w] or [int w, 1] = P{1, 7})
      return 1700 + v * 10 + w;
  }
  return -1;
}
static_assert(constexpr_inner({0, 3}) == 1737);
static_assert(constexpr_inner({3, 0}) == 1737);
static_assert(constexpr_inner({5, 5}) == -1);

// The rest of the condition after the case condition.
constexpr int chains(P p, P q, bool b) {
  if (case [0, int v] or [int v, 0] = p and b) {
    if (case [1, int w] or [int w, 1] = q and v > 0)
      return 1800 + v * 10 + w;
  }
  return -1;
}
static_assert(chains({0, 3}, {1, 4}, true) == 1834);
static_assert(chains({3, 0}, {4, 1}, true) == 1834);
static_assert(chains({0, 3}, {1, 4}, false) == -1);
static_assert(chains({0, 0}, {1, 4}, true) == -1);

// The same in templates, instantiated twice with different types.
struct Q { long a, b; };

template <class T, class U>
constexpr long in_template(T p, U q) {
  if (case [0, decltype(p.a) v] or [decltype(p.a) v, 0] = p) {
    if (case [1, decltype(q.a) w] or [decltype(q.a) w, 1] = q)
      return 2100 + v * 10 + w;
  }
  return -1;
}
static_assert(in_template(P{0, 3}, P{1, 4}) == 2134);
static_assert(in_template(Q{3, 0}, Q{4, 1}) == 2134);
static_assert(in_template(P{3, 0}, Q{1, 4}) == 2134);
static_assert(in_template(P{5, 5}, Q{1, 4}) == -1);

// A statement in a template that does not depend on the template parameter,
// inside the handler of one that does.
template <class T>
constexpr long independent_inner(T p, P q) {
  if (case [0, decltype(p.a) v] or [decltype(p.a) v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q)
      return 2200 + v * 10 + w;
  }
  return -1;
}
static_assert(independent_inner(P{0, 3}, P{1, 4}) == 2234);
static_assert(independent_inner(Q{3, 0}, P{4, 1}) == 2234);
static_assert(independent_inner(Q{3, 5}, P{4, 1}) == -1);
