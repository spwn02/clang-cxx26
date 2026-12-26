// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// A case condition in a lambda, in the handler of an expanded case condition,
// is expanded for each candidate of the outer one, and the code that the
// handler was parsed with the constant expressions of (a static_assert, a
// constexpr variable, an if constexpr, a consteval call, an array bound, a
// template argument) runs for each of them with the values they computed.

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

// Each function is called with both alternatives of its outer pattern (and the
// value 3 in it) and with a subject that matches neither; the function that
// returns 0 got every result right.

// O0-LABEL: define {{.*}} @use_expressions(
// O2-LABEL: define {{.*}} @use_expressions(
// O2: ret i32 0
extern "C" int use_expressions() {
  int bad = 0;
  bad += static_assertion({0, 3}) != 8;
  bad += static_assertion({3, 0}) != 8;
  bad += static_assertion({1, 1}) != -1;
  bad += constexpr_variable({0, 3}) != 8;
  bad += constexpr_variable({3, 0}) != 8;
  bad += constexpr_variable({1, 1}) != -1;
  bad += constexpr_if({0, 3}) != 103;
  bad += constexpr_if({3, 0}) != 103;
  bad += constexpr_if({1, 1}) != -1;
  bad += consteval_call({0, 3}) != 8;
  bad += consteval_call({3, 0}) != 8;
  bad += consteval_call({1, 1}) != -1;
  bad += array_bound({0, 3}) != 8;
  bad += array_bound({3, 0}) != 8;
  bad += array_bound({1, 1}) != -1;
  bad += template_argument({0, 3}) != 8;
  bad += template_argument({3, 0}) != 8;
  bad += template_argument({1, 1}) != -1;
  return bad;
}

// O0-LABEL: define {{.*}} @use_contexts(
// O2-LABEL: define {{.*}} @use_contexts(
// O2: ret i32 0
extern "C" int use_contexts() {
  int bad = 0;
  bad += in_lambda({0, 3}) != 8;
  bad += in_lambda({3, 0}) != 8;
  bad += in_lambda({1, 1}) != -1;
  bad += in_do_expression({0, 3}) != 8;
  bad += in_do_expression({3, 0}) != 8;
  bad += in_do_expression({1, 1}) != -1;
  bad += in_statement_expression({0, 3}) != 8;
  bad += in_statement_expression({3, 0}) != 8;
  bad += in_statement_expression({1, 1}) != -1;
  return bad;
}

// O0-LABEL: define {{.*}} @use_statements(
// O2-LABEL: define {{.*}} @use_statements(
// O2: ret i32 0
extern "C" int use_statements() {
  int bad = 0;
  bad += in_while({0, 3}) != 8;
  bad += in_while({3, 0}) != 8;
  bad += in_while({1, 1}) != -1;
  bad += in_for({0, 3}) != 8;
  bad += in_for({3, 0}) != 8;
  bad += in_for({1, 1}) != -1;
  bad += two_levels({0, 3}) != 60;
  bad += two_levels({3, 0}) != 60;
  bad += two_levels({1, 1}) != -1;
  bad += outer_binding_in_lambda({0, 3}) != 8;
  bad += outer_binding_in_lambda({3, 0}) != 8;
  bad += outer_binding_in_lambda({1, 1}) != -1;
  return bad;
}
