// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6 [stmt.pre]: a case condition whose pattern selects between
// alternatives (an or-pattern with bindings) is expanded into one instantiation
// per candidate, and the code of its handler is transformed once for every
// candidate (see cxx29-case-condition-nested-handler.cpp). A match in that
// handler whose arms have an or-pattern with bindings is expanded where it is
// written, because the type of the match is needed there; the expansion of the
// enclosing condition then transformed the match that was expanded, from its
// instantiations. The instantiation of an arm holds the whole pattern with the
// alternative that it selected, so the alternatives were chosen again for each
// of them: the match reported 'or-pattern alternative is redundant' for
// every alternative once for each candidate of the enclosing condition, and an
// if statement in the arm of such a match in a lambda asserted ('transforming
// an if statement whose case condition was expanded'). The match is now
// transformed from the arms as they were written.

struct P { int a, b; };

// A match expression in the handler of an expanded case condition.
constexpr int in_handler(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    return match (q) {
      case [1, int w] or [int w, 2] => 1000 + v * 10 + w;
      case _ => -1;
    };
  }
  return -2;
}
static_assert(in_handler({0, 3}, {1, 4}) == 1034);
static_assert(in_handler({3, 0}, {1, 4}) == 1034);
static_assert(in_handler({0, 3}, {5, 2}) == 1035);
// Both alternatives of the inner pattern match: the first binds.
static_assert(in_handler({0, 3}, {1, 2}) == 1032);
static_assert(in_handler({0, 3}, {7, 7}) == -1);
static_assert(in_handler({5, 5}, {1, 4}) == -2);
// Both alternatives of the outer pattern match: the first binds.
static_assert(in_handler({0, 0}, {1, 4}) == 1004);

// A match statement in the handler.
constexpr int statement_in_handler(P p, P q) {
  int result = -1;
  if (case [0, int v] or [int v, 0] = p) {
    match (q) {
      case [1, int w] or [int w, 2] => { result = 2000 + v * 10 + w; }
      case _ => { result = -3; }
    }
    return result;
  }
  return -2;
}
static_assert(statement_in_handler({0, 3}, {1, 4}) == 2034);
static_assert(statement_in_handler({3, 0}, {5, 2}) == 2035);
static_assert(statement_in_handler({3, 0}, {7, 7}) == -3);
static_assert(statement_in_handler({5, 5}, {1, 4}) == -2);

// The same in a lambda in the handler.
constexpr int in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto k = [] {
      P r{1, 5};
      return match (r) {
        case [1, int w] or [int w, 1] => w;
        case _ => -2;
      };
    };
    return k() * 10 + v;
  }
  return -1;
}
static_assert(in_lambda({0, 3}) == 53);
static_assert(in_lambda({3, 0}) == 53);
static_assert(in_lambda({9, 9}) == -1);

// A case condition in the arm of a match in a lambda in the handler.
constexpr int condition_in_arm_in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto k = [] {
      P r{1, 5};
      match (r) {
        case [1, int w] or [int w, 1] => {
          if (case [5, int z] or [int z, 5] = r)
            return z + w;
          return -4;
        }
        case _ => return -2;
      }
    };
    return k() + v;
  }
  return 0;
}
static_assert(condition_in_arm_in_lambda({0, 3}) == 9);
static_assert(condition_in_arm_in_lambda({3, 0}) == 9);
static_assert(condition_in_arm_in_lambda({1, 1}) == 0);

// A match two levels down, in an arm of a match.
constexpr int in_arm(P p, P q, P r) {
  return match (p) {
    case [0, int v] or [int v, 0] => match (q) {
      case [1, int w] or [int w, 2] => match (r) {
        case [3, int u] or [int u, 4] => 100 * v + 10 * w + u;
        case _ => -3;
      };
      case _ => -2;
    };
    case _ => -1;
  };
}
static_assert(in_arm({0, 7}, {1, 8}, {3, 9}) == 789);
static_assert(in_arm({7, 0}, {8, 2}, {9, 4}) == 789);
static_assert(in_arm({7, 0}, {8, 2}, {9, 5}) == -3);
static_assert(in_arm({7, 0}, {8, 5}, {9, 4}) == -2);
static_assert(in_arm({7, 5}, {8, 2}, {9, 4}) == -1);

// A match in a handler that is nested in a handler.
constexpr int two_levels(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      return match (r) {
        case [2, int u] or [int u, 2] => 100 * v + 10 * w + u;
        case _ => -3;
      };
    }
    return -2;
  }
  return -1;
}
static_assert(two_levels({0, 7}, {1, 8}, {2, 9}) == 789);
static_assert(two_levels({7, 0}, {8, 1}, {9, 2}) == 789);
static_assert(two_levels({7, 0}, {8, 1}, {9, 9}) == -3);
static_assert(two_levels({7, 0}, {8, 9}, {9, 2}) == -2);
static_assert(two_levels({7, 5}, {8, 1}, {9, 2}) == -1);

// A match in a handler of a template.
template <class T>
constexpr int in_template(T p, T q) {
  if (case [0, int v] or [int v, 0] = p) {
    return match (q) {
      case [1, int w] or [int w, 2] => 1000 + v * 10 + w;
      case _ => -1;
    };
  }
  return -2;
}
static_assert(in_template(P{0, 3}, P{1, 4}) == 1034);
static_assert(in_template(P{3, 0}, P{5, 2}) == 1035);
static_assert(in_template(P{5, 5}, P{1, 4}) == -2);
