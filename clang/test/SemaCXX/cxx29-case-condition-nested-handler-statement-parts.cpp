// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify -Wunreachable-code -Wunused-label %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is transformed
// once for every candidate, and a statement in it whose case condition is
// expanded as well is left the way a template has it until then. A statement of
// that kind that is part of a constant expression in the handler (a lambda with
// it, called by a static_assert) is expanded where it is written, and goes back
// to what was written before the enclosing condition expands the handler. All
// of the statement goes back: the else branch, the init-statement, the
// condition and what is in them (a lambda, a match), not the handler only.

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

// ---- a jump into the handler is still diagnosed

int into_the_handler_of_a_statement_in_a_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [](P r) {
      goto in; // expected-error 1+ {{cannot jump from this goto statement to its label}}
      if (case [1, int w] or [int w, 1] = r) { // expected-note 1+ {{jump enters a statement controlled by a pattern condition}}
      in:
        return w + 3;
      }
      return -2;
    };
    return g(q) + 0 * v;
  }
  return -1;
}

int into_the_handler_of_a_statement_in_a_plain_lambda(P q) {
  auto g = [](P r) {
    goto in; // expected-error {{cannot jump from this goto statement to its label}}
    if (case [1, int w] or [int w, 1] = r) { // expected-note {{jump enters a statement controlled by a pattern condition}}
    in:
      return w + 3;
    }
    return -2;
  };
  return g(q);
}
