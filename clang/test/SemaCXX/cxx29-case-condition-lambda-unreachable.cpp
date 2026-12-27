// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wunreachable-code -Wunreachable-code-loop-increment -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only \
// RUN:   -Wuninitialized -Wsometimes-uninitialized -Wunreachable-code \
// RUN:   -Wunreachable-code-aggressive -Wreturn-type -Wimplicit-fallthrough \
// RUN:   -Wthread-safety -Wconsumed -Wloop-analysis -verify %s

// P2688R6 [stmt.pre]: the handler of an expanded case condition is
// transformed once for every candidate, and a lambda in it with it. A lambda
// that holds a case condition of its own is parsed as the pattern of those
// transformations, with that condition left as a template has it, and is not
// analyzed as it is parsed: the lambdas that the transformations build are the
// only analysis of it, one for each candidate of the enclosing condition. They
// are template instantiations of the pattern (the pattern is their template),
// but the function that holds them does not depend on template arguments, and
// what the analysis of unreachable code leaves to a template does not apply:
// the code that is dead in a lambda is reported as it is where the statements
// of the enclosing condition are written for each candidate, and told once, at
// the place that it is written at, however many copies there are (see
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

// The lambdas nest: the inner one is built for each candidate of the outer
// condition from the copy of the lambda that holds it. A diagnostic of one that
// is built while the outer lambda is transformed has the note that every
// diagnostic of the code that is built there has.
int nested_lambdas(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto outer = [&] { // expected-note {{while substituting into a lambda expression here}}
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
    auto outer = [&] { // expected-note {{while substituting into a lambda expression here}}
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

// A lambda that holds no condition of its own is in the handler of every
// candidate as well, and is analyzed for each of them, like the statements of
// the handler: the lambda that is parsed in the handler is not analyzed in
// addition to those.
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
