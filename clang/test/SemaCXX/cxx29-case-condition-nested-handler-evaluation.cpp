// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// The conditions in the handler of an expanded one are left for the
// transformation of that handler. The code around such a condition (the
// initializer of a variable, the body of a lambda, a do expression, a
// statement expression) is evaluated while it is parsed, to fold constants and
// to check for overflow: the condition has no state to evaluate yet, so the
// evaluation fails quietly instead of asserting.
struct P { int a, b; };
int sink(int);

int lambda_init(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [q] {
      if (case [1, int w] or [int w, 1] = q)
        return w + 1;
      return -2;
    };
    int x = g();
    return x + v;
  }
  return -1;
}

int lambda_return(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [q] {
      if (case [1, int w] or [int w, 1] = q)
        return w + 1;
      return -2;
    };
    return g() + g() + v;
  }
  return -1;
}

int constexpr_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [q]() constexpr {
      if (case [1, int w] or [int w, 1] = q)
        return w + 1;
      return -2;
    };
    return g() + v;
  }
  return -1;
}

int do_expression(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = do {
      if (case [1, int w] or [int w, 1] = q)
        do_return 8 + w;
      do_return -2;
    };
    return r + v;
  }
  return -1;
}

int do_expression_while(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = do {
      int n = 0;
      while (case [1, int w] or [int w, 1] = q) {
        n += w;
        break;
      }
      do_return n;
    };
    return r + v;
  }
  return -1;
}

int statement_expression(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int r = ({
      int t = 0;
      if (case [1, int w] or [int w, 1] = q)
        t = sink(v + w);
      t;
    });
    return r;
  }
  return -1;
}
