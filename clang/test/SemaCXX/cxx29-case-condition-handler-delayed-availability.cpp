// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wdeprecated-declarations -verify %s

// What is told about the use of a deprecated declaration is told once for the
// copies of the handler of an expanded case condition, wherever the handler
// is. When the handler is in a lambda that initializes a variable, the
// diagnostics of the use are delayed until the declaration of the variable is
// complete, after the copies are made: the use in each copy queued one, and the
// ones of the copies were told as many times as there are copies of the code
// that is in the lambda (and of the lambdas that it is in).

struct P { int x; int y; };

int plain(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    extern int din1(int) __attribute__((deprecated("i"))); // expected-note {{'din1' has been explicitly marked deprecated here}}
    return din1(v); // expected-warning {{'din1' is deprecated: i}}
  }
  return -1;
}

int in_lambda_variable(P p) {
  auto lm = [&] {
    if (case [0, int v] or [int v, 0] = p) {
      extern int din2(int) __attribute__((deprecated("i"))); // expected-note {{'din2' has been explicitly marked deprecated here}}
      return din2(v); // expected-warning {{'din2' is deprecated: i}}
    }
    return -1;
  };
  return lm();
}

int local_variable_in_lambda_variable(P p) {
  auto lm = [&] {
    if (case [0, int v] or [int v, 0] = p) {
      [[deprecated("V")]] int lv = v; // expected-note {{'lv' has been explicitly marked deprecated here}}
      return lv; // expected-warning {{'lv' is deprecated: V}}
    }
    return -1;
  };
  return lm();
}

int local_member_in_lambda_variable(P p) {
  auto lm = [&] {
    if (case [0, int v] or [int v, 0] = p) {
      struct L { [[deprecated("M")]] int m() { return 1; } }; // expected-note {{'m' has been explicitly marked deprecated here}}
      return L{}.m(); // expected-warning {{'m' is deprecated: M}}
    }
    return -1;
  };
  return lm();
}

// Handlers in handlers: the copies of the copies.
int nested_in_lambda_variable(P p, P r) {
  auto lm = [&] {
    if (case [0, int v] or [int v, 0] = p) {
      if (case [0, int w] or [int w, 0] = r) {
        extern int din3(int) __attribute__((deprecated("i"))); // expected-note {{'din3' has been explicitly marked deprecated here}}
        return din3(v + w); // expected-warning {{'din3' is deprecated: i}}
      }
    }
    return -1;
  };
  return lm();
}
