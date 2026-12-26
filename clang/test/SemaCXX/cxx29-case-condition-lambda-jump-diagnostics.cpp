// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is
// transformed once for every candidate, and a lambda in it with it. A jump out
// of or into the scope of a variable in the lambda is reported for the lambda
// of every candidate, like for the statement in the handler: the lambda that
// is parsed with the handler is only the pattern of those lambdas.

struct P { int a, b; };

int lambda_in_handler(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    auto l = [&] {
      goto L; // expected-error 3 {{cannot jump from this goto statement to its label}}
      int k = 3; // expected-note 3 {{jump bypasses variable initialization}}
    L:
      return k;
    };
    return l();
  }
  return 0;
}

int statement_in_handler(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    goto L; // expected-error 3 {{cannot jump from this goto statement to its label}}
    int k = 3; // expected-note 3 {{jump bypasses variable initialization}}
  L:
    return k;
  }
  return 0;
}

// A lambda that is not in a handler that is expanded is checked once.
int lambda_not_expanded(P p) {
  if (case [0, int v] = p) {
    auto l = [&] {
      goto L; // expected-error {{cannot jump from this goto statement to its label}}
      int k = 3; // expected-note {{jump bypasses variable initialization}}
    L:
      return k;
    };
    return l();
  }
  return 0;
}
