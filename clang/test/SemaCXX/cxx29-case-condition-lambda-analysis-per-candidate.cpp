// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wuninitialized -Wunreachable-code \
// RUN:   -Wunreachable-code-aggressive -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is
// transformed once for every candidate, and a lambda in it with it. The lambda
// that is parsed in the handler is only the pattern of those transformations: it
// is not analyzed as it is parsed, and the lambdas that the transformations
// build are the analysis of it, one for each candidate. What an analysis finds
// is told once, at the place that the code is written at, however many
// candidates (and copies of the handlers that hold it) there are: the copies
// are one code (see cxx29-case-condition-copy-diagnostics-once.cpp).

struct P { int a, b; };

// A lambda without a case condition of its own.
int uninitialized_in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      int x; // expected-note {{initialize the variable 'x' to silence this warning}}
      return x; // expected-warning {{variable 'x' is uninitialized when used here}}
    };
    return l() + v;
  }
  return 0;
}

int three_candidates(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    auto l = [&] {
      int x; // expected-note {{initialize the variable 'x' to silence this warning}}
      return x; // expected-warning {{variable 'x' is uninitialized when used here}}
    };
    return l() + v;
  }
  return 0;
}

// The same, in the body of a while and of a for statement.
int in_while(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      int x; // expected-note {{initialize the variable 'x' to silence this warning}}
      return x; // expected-warning {{variable 'x' is uninitialized when used here}}
    };
    return l() + v;
  }
  return 0;
}

int in_for(P p) {
  int s = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    auto l = [&] {
      int x; // expected-note {{initialize the variable 'x' to silence this warning}}
      return x; // expected-warning {{variable 'x' is uninitialized when used here}}
    };
    s += l() + v;
    if (i > 2)
      break;
  }
  return s;
}

// A lambda that holds a case condition of its own, with code that is dead after
// the return in its handler.
int dead_code_in_inner_handler(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      if (case [1, int w] or [int w, 1] = p) {
        return w + v;
        return 2; // expected-warning {{'return' will never be executed}}
      }
      return 3;
    };
    return l();
  }
  return 0;
}

// A lambda in the handler of a case condition that is not expanded is analyzed
// as it is parsed.
int not_expanded(P p) {
  if (case [0, int v] = p) {
    auto l = [&] {
      int x; // expected-note {{initialize the variable 'x' to silence this warning}}
      return x; // expected-warning {{variable 'x' is uninitialized when used here}}
    };
    return l() + v;
  }
  return 0;
}

// A lambda in an arm of a match is analyzed as it is parsed.
int in_match_arm(P p) {
  return match (p) {
    case [0, int v] => [&] {
      int x; // expected-note {{initialize the variable 'x' to silence this warning}}
      return x + v; // expected-warning {{variable 'x' is uninitialized when used here}}
    }();
    case _ => 0;
  };
}

// Handlers that nest: the statement of the inner handler is expanded for every
// candidate of the outer one, 2 * 2 copies of the lambda in it: the warning of
// the one place is told once.
int nested_handlers(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [0, int w] or [int w, 0] = q) {
      auto l = [&] {
        int x; // expected-note {{initialize the variable 'x' to silence this warning}}
        return x; // expected-warning {{variable 'x' is uninitialized when used here}}
      };
      return l() + v + w;
    }
  }
  return 0;
}

// A lambda that holds an expanded statement, in a handler: the lambda of every
// candidate of the outer statement holds the statement expanded for every
// candidate of the inner one, and the lambda in that.
int lambda_with_nested_handler(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] { // expected-note {{while substituting into a lambda expression here}}
      if (case [0, int w] or [int w, 0] = q) {
        auto m = [&] {
          int x; // expected-note {{initialize the variable 'x' to silence this warning}}
          return x; // expected-warning {{variable 'x' is uninitialized when used here}}
        };
        return m() + w;
      }
      return 0;
    };
    return l() + v;
  }
  return 0;
}
