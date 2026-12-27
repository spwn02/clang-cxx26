// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wunreachable-code-fallthrough -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is
// transformed once for every candidate, and a lambda in it with it. The lambda
// that is parsed in the handler is not analyzed as it is parsed: the lambdas
// that the transformations build are the analysis of it, and they hold the
// statements of the lambda that was parsed, with the annotations. An annotation
// that nothing reaches is warned about for them, as it is for the lambda that is
// written in a statement that is not expanded, when that is the only warning
// about annotations that is enabled (the analysis of the labels of a switch
// statement is done for the function that has an annotation).

struct P { int a, b; };

int in_function(P p, int k) {
  if (p.a == 0) {
    auto l = [&] {
      switch (k) {
      case 1:
        return 1;
        [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
      case 2:
        break;
      }
      return 2;
    };
    return l();
  }
  return 0;
}

int in_handler(P p, int k) {
  if (case [0, int w] or [int w, 0] = p) {
    auto l = [&] {
      switch (k) {
      case 1:
        return 1;
        [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
      case 2:
        break;
      }
      return 2;
    };
    return l() + w;
  }
  return 0;
}

int in_handler_not_using_the_binding(P p, int k) {
  if (case [0, int w] or [int w, 0] = p) {
    auto l = [&] {
      switch (k) {
      case 1:
        return 1;
        [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
      case 2:
        break;
      }
      return 2;
    };
    return l();
  }
  return 0;
}

int in_nested_handler(P p, P q, int k) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [0, int w] or [int w, 0] = q) {
      auto l = [&] {
        switch (k) {
        case 1:
          return v;
          [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
        case 2:
          break;
        }
        return w;
      };
      return l();
    }
  }
  return 0;
}

int in_match_arm(P p, int k) {
  return match (p) {
    case [0, int v] or [int v, 0] => [&] {
      switch (k) {
      case 1:
        return v;
        [[fallthrough]]; // expected-warning {{fallthrough annotation in unreachable code}}
      case 2:
        break;
      }
      return 0;
    }();
    case _ => 0;
  };
}
