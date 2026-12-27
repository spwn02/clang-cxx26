// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wunreachable-code -verify %s

// A lambda in the handler of an expanded case condition is analyzed for each
// candidate, and not as it is parsed: the form that is parsed is only the
// pattern of what the expansion builds. That holds when the type of a variable
// that the pattern binds is not known until the expansion (`auto`), and the
// lambda depends on it as it is parsed: the code that is unreachable in it is
// reported, as it is when the variable has a type that is written.

struct P { int a, b; };
void sink(int);

int f_auto(P t) {
  if (case [auto a, 0] or [0, auto a] = t) {
    auto l = [&] {
      return 1;
      sink(2); // expected-warning {{code will never be executed}}
    };
    return l();
  }
  return -1;
}

int f_int(P t) {
  if (case [int a, 0] or [0, int a] = t) {
    auto l = [&] {
      return 1;
      sink(2); // expected-warning {{code will never be executed}}
    };
    return l();
  }
  return -1;
}

// A lambda that uses the variable.
int f_use(P t) {
  if (case [auto a, 0] or [0, auto a] = t) {
    auto l = [&] {
      return a;
      sink(a); // expected-warning {{code will never be executed}}
    };
    return l();
  }
  return -1;
}

// In an arm of a match: whether the arms are copied is not known when the
// lambda is parsed.
int f_match(P t) {
  return match (t) -> int {
    case [auto a, 0] or [0, auto a] => [&] {
      return a;
      sink(3); // expected-warning {{code will never be executed}}
    }();
    case _ => -1;
  };
}

// A statement of the handler, outside the lambda, was always told once.
int f_handler(P t) {
  if (case [auto a, 0] or [0, auto a] = t) {
    return a;
    sink(4); // expected-warning {{code will never be executed}}
  }
  return -1;
}
