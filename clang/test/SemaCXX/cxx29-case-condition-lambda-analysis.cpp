// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wunreachable-code -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wsometimes-uninitialized -Wunreachable-code \
// RUN:   -Wunreachable-code-aggressive -Wreturn-type -Wimplicit-fallthrough \
// RUN:   -Wthread-safety -Wconsumed -Wloop-analysis -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is
// transformed once for every candidate, and a lambda in it with it. The lambda
// is parsed as the pattern of those transformations, with a statement of its
// own whose case condition needs an expansion left as a template has it (the
// condition and the written handler); the transformation expands it. The
// variables that such a statement's pattern declares are the interface
// declarations of its or-patterns, which no statement declares, so
// -Wuninitialized, which tracks the variables a body declares, crashed on the
// lambda when it was built. The transformations are what is analyzed, once per
// candidate of the enclosing condition.

struct P { int a, b; };

int lambda_with_a_condition_in_the_handler(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = []() {
      P q{1, 4};
      if (case [1, int w] or [int w, 1] = q)
        return w;
      return 0;
    };
    return l() + v;
  }
  return -1;
}

int lambda_with_a_loop_in_the_handler(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [=]() {
      P q{1, 4};
      for (int j = 0; case [1, int w] or [int w, 1] = q; ++j) // expected-warning 4 {{loop will run at most once (loop increment never executed)}}
        return w + j + v;
      return 0;
    };
    return l();
  }
  return -1;
}

int lambda_with_a_while_in_the_handler(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    auto l = [&]() {
      P q{1, 4};
      while (case [1, int w] or [int w, 1] = q)
        return w + v;
      return 0;
    };
    return l();
  }
  return -1;
}

int nested_lambdas(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto outer = [&]() {
      auto inner = [&]() {
        P q{1, 4};
        if (case [1, int w] or [int w, 1] = q)
          return w + v;
        return 0;
      };
      return inner();
    };
    return outer();
  }
  return -1;
}

// The instantiations of the lambda are analyzed where the enclosing condition
// expands the handler: an uninitialized variable is reported, with the
// declaration of a lambda that holds an expanded condition too.
int lambda_is_analyzed_per_candidate(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = []() {
      int x;
      return x; // expected-warning 1+ {{variable 'x' is uninitialized when used here}}
                // expected-note@-2 1+ {{initialize the variable 'x' to silence this warning}}
    };
    return l() + v;
  }
  return -1;
}

int lambda_with_a_condition_is_analyzed_per_candidate(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = []() {
      int x;
      P q{1, 4};
      if (case [1, int w] or [int w, 1] = q)
        return w + x; // expected-warning 1+ {{variable 'x' is uninitialized when used here}}
                      // expected-note@-4 1+ {{initialize the variable 'x' to silence this warning}}
      return 0;
    };
    return l() + v;
  }
  return -1;
}

// A lambda outside such a handler is analyzed where it is.
int lambda_at_function_level(P p) {
  auto l = []() {
    int x;
    P q{1, 4};
    if (case [1, int w] or [int w, 1] = q)
      return w + x; // expected-warning {{variable 'x' is uninitialized when used here}}
                    // expected-note@-4 {{initialize the variable 'x' to silence this warning}}
    return 0;
  };
  return l() + p.a;
}

int lambda_with_unreachable_increment(P p) {
  auto l = []() {
    P q{1, 4};
    for (int k = 0; case [1, int w] or [int w, 1] = q; ++k) // expected-warning 2 {{loop will run at most once (loop increment never executed)}}
      return w;
    return 0;
  };
  return l() + p.a;
}

// The lambdas that the enclosing condition builds are the code of its
// candidates, and the only analysis of a lambda that holds a condition of its
// own: dead code is reported in them as it is in the handler, once for every
// candidate of the enclosing condition and of the condition in the lambda (the
// two and the two of a lambda that is written for each, see
// cxx29-case-condition-lambda-unreachable.cpp).
int lambda_in_a_handler_with_unreachable_increment(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = []() {
      P q{1, 4};
      for (int k = 0; case [1, int w] or [int w, 1] = q; ++k) // expected-warning 4 {{loop will run at most once (loop increment never executed)}}
        return w;
      return 0;
    };
    return l() + v;
  }
  return -1;
}
