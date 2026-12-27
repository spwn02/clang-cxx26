// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wfor-loop-analysis -verify %s

// A lambda in the handler of an expanded case condition is written once. The
// warnings about its code are told once, however many case conditions the
// handler is in, each of them expanded for its candidates: the copies of the
// handler that the expansion of the outer condition makes contain the
// expansion that the inner one had already made, and its warnings were told
// before the outer copies (with the diagnostics of the inner expansion
// suppressed, as the outer one tells them). The warning told then took the
// place of the one that is not suppressed, and the loop went unreported.

struct P { int a, b; };
void sink(int);

int depth1(P p, int k) {
  if (case [0, int v] or [int v, 0] = p)
    return [&] { // expected-note {{while substituting into a lambda expression here}}
      for (int i = 0; i < 3; ++k) // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
        sink(i);
      return v;
    }();
  return -1;
}

int depth2(P p, P q, int k) {
  if (case [0, int v] or [int v, 0] = p)
    if (case [0, int w] or [int w, 0] = q)
      return [&] { // expected-note {{while substituting into a lambda expression here}}
        for (int i = 0; i < 3; ++k) // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
          sink(i);
        return v + w;
      }();
  return -1;
}

int depth3(P p, P q, P r, int k) {
  if (case [0, int v] or [int v, 0] = p)
    if (case [0, int w] or [int w, 0] = q)
      if (case [0, int x] or [int x, 0] = r)
        return [&] { // expected-note {{while substituting into a lambda expression here}}
          for (int i = 0; i < 3; ++k) // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
            sink(i);
          return v + w + x;
        }();
  return -1;
}

// A lambda in a lambda.
int lambda_in_lambda(P p, P q, int k) {
  if (case [0, int v] or [int v, 0] = p)
    if (case [0, int w] or [int w, 0] = q)
      return [&] { // expected-note {{while substituting into a lambda expression here}}
        return [&] { // expected-note {{while substituting into a lambda expression here}}
          for (int i = 0; i < 3; ++k) // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
            sink(i);
          return v + w;
        }();
      }();
  return -1;
}

// The handler of the outer condition holds the inner one.
int nested_in_handler(P p, P q, int k) {
  while (case [0, int v] or [int v, 0] = p) {
    if (case [0, int w] or [int w, 0] = q) {
      auto l = [&] { // expected-note {{while substituting into a lambda expression here}}
        for (int i = 0; i < 3; ++k) // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
          sink(i);
        return v + w;
      };
      return l();
    }
    return 0;
  }
  return -1;
}

// An arm of a match.
int in_arm(P p, P q, int k) {
  return match (p) {
    case [0, int v] or [int v, 0] =>
      match (q) {
        case [0, int w] or [int w, 0] => [&] {
          for (int i = 0; i < 3; ++k) // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
            sink(i);
          return v + w;
        }();
        case _ => -2;
      };
    case _ => -1;
  };
}
