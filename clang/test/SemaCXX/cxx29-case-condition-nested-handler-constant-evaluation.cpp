// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A case condition in a lambda, in the handler of an expanded case condition
// (see cxx29-case-condition-nested-handler.cpp), is left for the expansion of
// the outer statement to expand, for each of its candidates. The handler is
// parsed first, and the constant expressions in it that call the lambda (a
// static_assert, the initializer of a constexpr variable, an if constexpr, a
// consteval call, an array bound, a template argument) reached the constant
// evaluator with the statement unexpanded: "not an integral constant
// expression" (#653).

struct P { int a, b; };

template <int N> struct Constant { static constexpr int value = N; };

// ---- a static_assert ----------------------------------------------------------

int static_assertion(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    static_assert(g() == 5);
    return g() + v;
  }
  return -1;
}

// ---- a constexpr variable -----------------------------------------------------

int constexpr_variable(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = []() constexpr {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    constexpr int k = g();
    static_assert(k == 5);
    return k + v;
  }
  return -1;
}

// ---- if constexpr -------------------------------------------------------------

int constexpr_if(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    if constexpr (g() == 5)
      return 100 + v;
    else
      return 200 + v;
  }
  return -1;
}

// ---- a consteval call ----------------------------------------------------------

int consteval_call(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = []() consteval {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    int x = g();
    return x + v;
  }
  return -1;
}

// ---- an array bound -------------------------------------------------------------

int array_bound(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    int array[g()] = {};
    static_assert(sizeof(array) == 5 * sizeof(int));
    return int(sizeof(array) / sizeof(int)) + v;
  }
  return -1;
}

// ---- a template argument --------------------------------------------------------

int template_argument(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    return Constant<g()>::value + v;
  }
  return -1;
}

// ---- in a lambda ----------------------------------------------------------------

int in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto outer = [] {
      auto g = [] {
        P r{1, 5};
        if (case [1, int w] or [int w, 1] = r)
          return w;
        return -2;
      };
      static_assert(g() == 5);
      return Constant<g()>::value;
    };
    return outer() + v;
  }
  return -1;
}

// ---- in a do expression ---------------------------------------------------------

int in_do_expression(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int x = do {
      auto g = [] {
        P r{1, 5};
        if (case [1, int w] or [int w, 1] = r)
          return w;
        return -2;
      };
      static_assert(g() == 5);
      do_return g();
    };
    return x + v;
  }
  return -1;
}

// ---- in a statement expression --------------------------------------------------

int in_statement_expression(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int x = ({
      auto g = [] {
        P r{1, 5};
        if (case [1, int w] or [int w, 1] = r)
          return w;
        return -2;
      };
      static_assert(g() == 5);
      g();
    });
    return x + v;
  }
  return -1;
}

// ---- other statements and deeper nesting ----------------------------------------

int in_while(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    static_assert(g() == 5);
    return g() + v;
  }
  return -1;
}

int in_for(P p) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    static_assert(g() == 5);
    return g() + v + i;
  }
  return -1;
}

// A statement with a case condition in the lambda that is itself in a handler
// of an expanded statement of the lambda.
int two_levels(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r) {
        P s{2, 7};
        if (case [2, int z] or [int z, 2] = s)
          return w * 10 + z;
        return -3;
      }
      return -2;
    };
    static_assert(g() == 57);
    return g() + v;
  }
  return -1;
}

// The pattern and the handler of the candidate that is selected for each
// candidate of the outer statement: the binding of the outer pattern is in the
// lambda through a capture.
int outer_binding_in_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [v] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w + v;
      return -2;
    };
    return g();
  }
  return -1;
}

// ---- a constant expression that is false is still an error -----------------------

int false_assertion(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [] {
      P r{1, 5};
      if (case [1, int w] or [int w, 1] = r)
        return w;
      return -2;
    };
    static_assert(g() == 6); // expected-error {{static assertion failed due to requirement 'g() == 6'}} \
                             // expected-note {{expression evaluates to '5 == 6'}}
    return g() + v;
  }
  return -1;
}
