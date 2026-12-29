// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wunreachable-code -Wunreachable-code-loop-increment -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wsometimes-uninitialized -Wunreachable-code \
// RUN:   -Wunreachable-code-aggressive -Wreturn-type -Wimplicit-fallthrough \
// RUN:   -Wthread-safety -Wconsumed -Wloop-analysis -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is
// transformed once for every candidate. A lambda in it that depends on no name
// without a type is one lambda for all of them, and a case condition that the
// lambda holds is expanded in it as in any other lambda. The code that is dead
// in a lambda is reported as it is where the statements of the enclosing
// condition are written for each candidate, and told once, at the place that it
// is written at, however many copies there are (see
// cxx29-case-condition-copy-diagnostics-once.cpp).

struct P { int a, b; };

int if_in_if(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        return v + w;
        q.a = 9; // expected-warning {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int if_in_if_by_hand(P p, P q) {
  if (case [0, int v] = p) {
    auto l = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        return v + w;
        q.a = 9; // expected-warning {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  if (case [int v, 0] = p) {
    auto l = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        return v + w;
        q.a = 9; // expected-warning {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int if_in_while(P p, P q) {
  while (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        return v + w;
        q.a = 9; // expected-warning {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int if_in_for(P p, P q) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) { // expected-warning {{loop will run at most once (loop increment never executed)}}
    auto l = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        return v + w + i;
        q.a = 9; // expected-warning {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int while_in_if(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      while (case [0, int w] or [int w, 0] = q) {
        return v + w;
        q.a = 9; // expected-warning {{code will never be executed}}
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int for_in_if(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      for (int k = 0; case [0, int w] or [int w, 0] = q; ++k) // expected-warning {{loop will run at most once (loop increment never executed)}}
        return v + w;
      return 0;
    };
    return l();
  }
  return 0;
}

int for_in_for(P p, P q) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) { // expected-warning {{loop will run at most once (loop increment never executed)}}
    auto l = [&] {
      for (int k = 0; case [0, int w] or [int w, 0] = q; ++k) // expected-warning {{loop will run at most once (loop increment never executed)}}
        return v + w + i;
      return 0;
    };
    return l();
  }
  return 0;
}

int for_in_for_by_hand(P p, P q) {
  for (int i = 0; case [0, int v] = p; ++i) { // expected-warning {{loop will run at most once (loop increment never executed)}}
    auto l = [&] {
      for (int k = 0; case [0, int w] or [int w, 0] = q; ++k) // expected-warning {{loop will run at most once (loop increment never executed)}}
        return v + w + i;
      return 0;
    };
    return l();
  }
  for (int i = 0; case [int v, 0] = p; ++i) { // expected-warning {{loop will run at most once (loop increment never executed)}}
    auto l = [&] {
      for (int k = 0; case [0, int w] or [int w, 0] = q; ++k) // expected-warning {{loop will run at most once (loop increment never executed)}}
        return v + w + i;
      return 0;
    };
    return l();
  }
  return 0;
}

// The lambdas nest: the outer one is one lambda for all candidates, and the
// inner one is as well. No diagnostic has a note about a substitution.
int nested_lambdas(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto outer = [&] {
      auto inner = [&] {
        if (case [0, int w] or [int w, 0] = q) {
          return v + w;
          q.a = 9; // expected-warning {{code will never be executed}}
        }
        return 0;
      };
      return inner();
    };
    return outer();
  }
  return 0;
}

int three_levels(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    auto outer = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        auto inner = [&] {
          if (case [0, int u] or [int u, 0] = r) {
            return v + w + u;
            r.a = 9; // expected-warning {{code will never be executed}}
          }
          return 0;
        };
        return inner();
      }
      return 0;
    };
    return outer();
  }
  return 0;
}

// A lambda that holds no condition of its own.
int lambda_without_a_condition(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      return v;
      q.a = 9; // expected-warning {{code will never be executed}}
    };
    return l();
  }
  return 0;
}

// What a template leaves to its instantiations is still left: the lambdas that
// the instantiation and the expansion build are not analyzed for dead code.
template <class T>
int in_a_template(P p, P q, T t) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&] {
      if (case [0, int w] or [int w, 0] = q) {
        return v + w + t;
        q.a = 9;
      }
      return 0;
    };
    return l();
  }
  return 0;
}

int use_in_a_template(P p, P q) { return in_a_template(p, q, 1); }
