// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wunreachable-code -Wuninitialized -Wreturn-type -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wunreachable-code -Wuninitialized -Wsometimes-uninitialized \
// RUN:   -Wreturn-type -Wimplicit-fallthrough -Wthread-safety -Wconsumed \
// RUN:   -Wloop-analysis -verify %s

// P2688R6 [stmt.pre]: a lambda that is parsed in the handler of a case
// condition that is expanded later is the pattern of the lambdas that the
// expansion builds, one for each candidate, and is not analyzed as it is
// parsed when the case conditions in its own body are not expanded yet: the
// expansion analyzes what it builds. The body of a lambda in that lambda is a
// function of its own, that is analyzed as the call operator of the lambda it
// belongs to (the call operator template of a generic lambda, whose case
// conditions are a template's, at each instantiation): it says nothing on the
// lambda that holds it, which nothing expands and nothing else analyzes, and
// which is analyzed where it is parsed, like the same lambda that holds no
// pattern.

struct P { int a, b; };
void sink(int);

int dead_code(P s, int k) {
  auto l = [=]() -> int {
    if (k) {
      return 1;
      sink(2); // expected-warning {{code will never be executed}}
    }
    [&](auto) {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
      }
    }(1);
    return 0;
  };
  return l();
}

int uninitialized(P s) {
  auto l = [=]() -> int {
    int x; // expected-note {{initialize the variable 'x' to silence this warning}}
    [&](auto) {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
      }
    }(1);
    return x; // expected-warning {{variable 'x' is uninitialized when used here}}
  };
  return l();
}

int return_type(P s) {
  auto l = [=]() -> int {
    [&](auto) {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
      }
    }(1);
  }; // expected-warning {{non-void lambda does not return a value}}
  return l();
}

// Three lambdas deep, and in the member function of a class.
int deep(P s, int k) {
  auto outer = [=]() -> int {
    auto middle = [=]() -> int {
      auto inner = [=]() -> int {
        if (k) {
          return 1;
          sink(3); // expected-warning {{code will never be executed}}
        }
        [&](auto) {
          if (case [int w, 0] or [0, int w] = s) {
            sink(w);
          }
        }(1);
        return 0;
      };
      return inner();
    };
    return middle();
  };
  return outer();
}

int deep_in_the_outer_lambdas(P s) {
  auto outer = [=]() -> int {
    int x; // expected-note {{initialize the variable 'x' to silence this warning}}
    auto middle = [=]() -> int {
      [&](auto) {
        if (case [int w, 0] or [0, int w] = s) {
          sink(w);
        }
      }(1);
      return 0;
    };
    return middle() + x; // expected-warning {{variable 'x' is uninitialized when used here}}
  };
  return outer();
}

struct Holder {
  P s;
  int member(int k) {
    auto l = [=, this]() -> int {
      if (k) {
        return 1;
        sink(4); // expected-warning {{code will never be executed}}
      }
      [&](auto) {
        if (case [int w, 0] or [0, int w] = s) {
          sink(w);
        }
      }(1);
      return 0;
    };
    return l();
  }
};

// The same lambdas that do not hold a generic lambda, and a function that holds
// it, are analyzed where they are parsed.
int without_a_generic_lambda(P s, int k) {
  auto l = [=]() -> int {
    if (k) {
      return 1;
      sink(5); // expected-warning {{code will never be executed}}
    }
    return 0;
  };
  return l();
}

int in_a_function(P s, int k) {
  if (k) {
    return 1;
    sink(6); // expected-warning {{code will never be executed}}
  }
  [&](auto) {
    if (case [int w, 0] or [0, int w] = s) {
      sink(w);
    }
  }(1);
  return 0;
}

// A lambda that holds a case condition of its own, outside any expansion, is
// analyzed where it is parsed: the condition is expanded there.
int nested_non_generic_lambda(P s, int k) {
  auto l = [=]() -> int {
    if (k) {
      return 1;
      sink(7); // expected-warning {{code will never be executed}}
    }
    [&] {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
      }
    }();
    return 0;
  };
  return l();
}

int single_pattern_generic_lambda(P s, int k) {
  auto l = [=]() -> int {
    if (k) {
      return 1;
      sink(8); // expected-warning {{code will never be executed}}
    }
    [&](auto) {
      if (case [int w, 0] = s) {
        sink(w);
      }
    }(1);
    return 0;
  };
  return l();
}

// The lambda in the handler of an expanded condition is the pattern of the
// lambdas that the expansion builds for each candidate, and is analyzed where
// it is parsed, as the same lambda that holds no pattern is: the generic lambda
// in it is not a pattern of the expansion.
int in_an_expanded_handler(P s, P t, int k) {
  if (case [int v, 0] or [0, int v] = t) {
    auto l = [=]() -> int {
      if (k) {
        return 1;
        sink(v + 9); // expected-warning 1+ {{code will never be executed}}
      }
      [&](auto) {
        if (case [int w, 0] or [0, int w] = s) {
          sink(w);
        }
      }(1);
      return 0;
    };
    return l();
  }
  return 0;
}

int in_an_expanded_handler_without_a_generic_lambda(P s, P t, int k) {
  if (case [int v, 0] or [0, int v] = t) {
    auto l = [=]() -> int {
      if (k) {
        return 1;
        sink(v + 10); // expected-warning 1+ {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

// What a lambda that is a pattern holds in its own body is still left to the
// expansion, and the lambdas that the expansion builds are analyzed for each
// candidate.
int in_an_expanded_handler_with_a_condition_of_its_own(P s, P t, int k) {
  if (case [int v, 0] or [0, int v] = t) {
    auto l = [=]() -> int {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
        return 1;
        sink(v + 11); // expected-warning 4 {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int generic_lambda_beside_a_condition_of_the_lambda_itself(P s, P t) {
  if (case [int v, 0] or [0, int v] = t) {
    auto l = [=]() -> int {
      int x; // expected-note 2 {{initialize the variable 'x' to silence this warning}}
      [&](auto) {
        if (case [int w, 0] or [0, int w] = s) {
          sink(w);
        }
      }(1);
      if (case [int u, 0] or [0, int u] = s)
        return x + u + v; // expected-warning 2 {{variable 'x' is uninitialized when used here}}
      return 0;
    };
    return l();
  }
  return 0;
}
