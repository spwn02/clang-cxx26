// RUN: %clangxx -std=c++2d -O0 %s -o %t.O0
// RUN: %t.O0 | FileCheck %s
// RUN: %clangxx -std=c++2d -O2 %s -o %t.O2
// RUN: %t.O2 | FileCheck %s

// The statements of a handler of an expanded case condition that are expanded
// where they are written (so that a constant expression of the handler can use
// them) are transformed with the handler for each candidate of the condition,
// from what was written: the else branch, the init-statement, the condition and
// what these hold are those of the written statement. The functions return
// what the standard says they do, for both alternatives of the condition of the
// handler.

#include <stdio.h>

struct P { int a, b; };

// ---- else branches

int else_if(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) { return v + w; }
    else if (case [2, int w] or [int w, 2] = q) { return v + w + 10; }
    return -2;
  }
  return -1;
}

int else_chain(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) return v + w;
    else if (case [2, int w] or [int w, 2] = q) return v + w + 10;
    else if (case [3, int w] or [int w, 3] = q) return v + w + 20;
    else return -3;
  }
  return -1;
}

int else_block(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) { return v + w; }
    else { if (case [2, int w] or [int w, 2] = q) return v + w + 10; }
    return -2;
  }
  return -1;
}

int else_while(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int u] or [int u, 1] = q) { return u; }
    else while (case [2, int w] or [int w, 2] = q) { return v + w + 10; }
    return -2;
  }
  return -1;
}

int else_for(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int u] or [int u, 1] = q) { return u; }
    else for (int i = 0; case [2, int w] or [int w, 2] = q; ++i) {
      if (v > 100) continue;
      return v + w + 10 + i;
    }
    return -2;
  }
  return -1;
}

int else_of_while(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int n = 0;
    while (case [1, int u] or [int u, 1] = P{n, q.b}) {
      if (case [2, int w] or [int w, 2] = q) { return v + w; }
      else if (case [3, int w] or [int w, 3] = q) { return v + w + 10; }
      if (++n > 2) break;
    }
    return -2;
  }
  return -1;
}

// ---- init-statements and conditions that hold a lambda

int init_lambda_if(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (auto l = [](P r) { if (case [1, int w] or [int w, 1] = r) return w; return -5; };
        case [3, int z] or [int z, 3] = q) {
      return v + z + l(q);
    }
    return -2;
  }
  return -1;
}

int init_lambda_for(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    for (auto l = [](P r) { if (case [1, int w] or [int w, 1] = r) return w; return -5; };
         case [3, int z] or [int z, 3] = q;) {
      return v + z + l(q);
    }
    return -2;
  }
  return -1;
}

int init_lambda_plain(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (auto l = [](P r) { if (case [1, int w] or [int w, 1] = r) return w; return -5; };
        l(q) > 0) {
      return v + l(q);
    }
    switch (auto l = [](P r) { if (case [1, int w] or [int w, 1] = r) return w; return -5; }; l(q)) {
    case 3: return v + 30;
    default: return -2;
    }
  }
  return -1;
}

int lambda_in_condition(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = [&] { if (case [3, int z] or [int z, 3] = q) return P{z, 1}; return P{9, 9}; }()) {
      return v + w;
    }
    return -2;
  }
  return -1;
}

int lambda_in_condition_variable(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (int k = [&] { if (case [3, int z] or [int z, 3] = q) return z + 1; return 0; }()) {
      return v + k;
    }
    while (int k = [&] { if (case [2, int z] or [int z, 2] = q) return z + 5; return 0; }()) {
      return v + k;
    }
    return -2;
  }
  return -1;
}

int lambda_in_declaration(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int k = [&] { if (case [3, int z] or [int z, 3] = q) return z + 1; else if (case [2, int z] or [int z, 2] = q) return z + 7; return 0; }();
    do {
      if (case [1, int w] or [int w, 1] = q) { return v + k + w; }
    } while (false);
    return v + k;
  }
  return -1;
}

int range_for_body(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    int total = 0;
    int values[] = {1, 2, 3};
    for (int x : values) {
      if (case [1, int w] or [int w, 1] = q) { total += w + x; }
      else if (case [2, int w] or [int w, 2] = q) { total += w + x + 10; }
    }
    return v + total;
  }
  return -1;
}

int plain_case_between(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [int a, int b] = q) {
      if (case [1, int w] or [int w, 1] = q) { return v + w + a; }
      else if (case [2, int w] or [int w, 2] = q) { return v + w + 10; }
    }
    return -2;
  }
  return -1;
}

// ---- the same inside a lambda that the handler holds

int else_in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      if (case [1, int w] or [int w, 1] = r) { return w; }
      else if (case [2, int w] or [int w, 2] = r) { return w + 10; }
      else while (case [3, int w] or [int w, 3] = r) { return w + 20; }
      return -3;
    };
    return g(q) + v;
  }
  return -1;
}

int init_in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      if (auto l = [](P s) { if (case [1, int w] or [int w, 1] = s) return w; return -5; };
          case [3, int z] or [int z, 3] = r) {
        return z + l(r);
      }
      return -3;
    };
    return g(q) + v;
  }
  return -1;
}

// ---- constant expressions in the handler that call such code

int constant_in_handler(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    constexpr auto g = [](P r) {
      if (case [1, int w] or [int w, 1] = r) { return w; }
      else if (case [2, int w] or [int w, 2] = r) { return w + 10; }
      return -3;
    };
    static_assert(g(P{1, 4}) == 4);
    static_assert(g(P{2, 5}) == 15);
    constexpr int k = g(P{0, 2});
    static_assert(k == 10);
    if (case [3, int z] or [int z, 3] = q) { return v + z + g(q); }
    else if (case [4, int z] or [int z, 4] = q) { return v + z + k; }
    return -2;
  }
  return -1;
}

// ---- jumps in the handler of a statement in a lambda in a handler

int goto_in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      if (case [1, int w] or [int w, 1] = r) {
        goto d;
      d:
        return w + 3;
      }
      return -2;
    };
    return g(q) + 0 * v;
  }
  return -1;
}

int goto_in_lambda_else(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      if (case [1, int w] or [int w, 1] = r) {
        return w;
      } else if (case [2, int w] or [int w, 2] = r) {
        goto d;
      d:
        return w + 3;
      } else while (case [3, int w] or [int w, 3] = r) {
        goto e;
      e:
        return w + 4;
      }
      return -2;
    };
    return g(q) + 0 * v;
  }
  return -1;
}

int label_before_statement_in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      int n = 0;
      if (r.a > 100) goto skip;
      n = 1;
    skip:
      if (case [1, int w] or [int w, 1] = r) { return w + n; }
      return -2;
    };
    return g(q) + 0 * v;
  }
  return -1;
}

int jump_out_of_lambda_statement(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      if (case [1, int w] or [int w, 1] = r) {
        goto out;
      }
      return -2;
    out:
      return 5;
    };
    return g(q) + 0 * v;
  }
  return -1;
}

static void report(const char *name, int (*f)(P, P)) {
  static const P ps[][2] = {{{0, 5}, {1, 4}}, {{5, 0}, {2, 0}}, {{0, 5}, {3, 1}}, {{0, 5}, {0, 3}},
                            {{0, 5}, {9, 9}}, {{1, 1}, {1, 1}}, {{0, 5}, {4, 2}}, {{0, 5}, {2, 2}}};
  printf("%s:", name);
  for (const auto &c : ps)
    printf(" %d", f(c[0], c[1]));
  printf("\n");
}

int main() {
  report("else_if", else_if);
  report("else_chain", else_chain);
  report("else_block", else_block);
  report("else_while", else_while);
  report("else_for", else_for);
  report("else_of_while", else_of_while);
  report("init_lambda_if", init_lambda_if);
  report("init_lambda_for", init_lambda_for);
  report("init_lambda_plain", init_lambda_plain);
  report("lambda_in_condition", lambda_in_condition);
  report("lambda_in_condition_variable", lambda_in_condition_variable);
  report("lambda_in_declaration", lambda_in_declaration);
  report("range_for_body", range_for_body);
  report("plain_case_between", plain_case_between);
  report("else_in_lambda", else_in_lambda);
  report("init_in_lambda", init_in_lambda);
  report("constant_in_handler", constant_in_handler);
  report("goto_in_lambda", goto_in_lambda);
  report("goto_in_lambda_else", goto_in_lambda_else);
  report("label_before_statement_in_lambda", label_before_statement_in_lambda);
  report("jump_out_of_lambda_statement", jump_out_of_lambda_statement);
  return 0;
}

// CHECK: else_if: 9 15 8 -2 -2 -1 19 17
// CHECK: else_chain: 9 15 8 25 -3 -1 19 17
// CHECK: else_block: 9 15 8 -2 -2 -1 19 17
// CHECK: else_while: 4 15 3 -2 -2 -1 19 17
// CHECK: else_for: 4 15 3 -2 -2 -1 19 17
// CHECK: else_of_while: -2 -2 16 -2 -2 -1 -2 -2
// CHECK: init_lambda_if: -2 -2 9 0 -2 -1 -2 -2
// CHECK: init_lambda_for: -2 -2 9 0 -2 -1 -2 -2
// CHECK: init_lambda_plain: 9 -2 8 -2 -2 -1 -2 -2
// CHECK: lambda_in_condition: -2 -2 6 5 -2 -1 -2 -2
// CHECK: lambda_in_condition_variable: -2 10 7 6 -2 -1 14 12
// CHECK: lambda_in_declaration: 9 12 10 6 5 -1 16 14
// CHECK: range_for_body: 23 41 20 5 5 -1 53 47
// CHECK: plain_case_between: 10 15 11 -2 -2 -1 19 17
// CHECK: else_in_lambda: 9 15 8 25 2 -1 19 17
// CHECK: init_in_lambda: 2 2 9 0 2 -1 2 2
// CHECK: constant_in_handler: 16 -2 9 2 -2 -1 17 -2
// CHECK: goto_in_lambda: 7 -2 6 -2 -2 -1 -2 -2
// CHECK: goto_in_lambda_else: 4 3 3 4 -2 -1 7 5
// CHECK: label_before_statement_in_lambda: 5 -2 4 -2 -2 -1 -2 -2
// CHECK: jump_out_of_lambda_statement: 5 -2 5 -2 -2 -1 -2 -2
