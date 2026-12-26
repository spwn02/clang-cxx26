// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wthread-safety -Wconsumed \
// RUN:   -verify %s

// P2688R6 [stmt.pre]: the body of a generic lambda that holds a case condition
// is not what the lambda that holds it holds. The lambda that holds it is
// analyzed where it is parsed, by the analyses of the flow of the code that
// build the control flow of the function: the thread safety analysis and the
// analysis of the typestate of consumable objects are two of them (see
// cxx29-case-condition-generic-lambda-in-lambda-analysis.cpp).

struct P { int a, b; };
void sink(int);

struct __attribute__((capability("mutex"))) Mutex {
  void lock() __attribute__((acquire_capability()));
  void unlock() __attribute__((release_capability()));
};

class __attribute__((consumable(unconsumed))) Token {
public:
  Token() __attribute__((return_typestate(unconsumed)));
  void consume() __attribute__((callable_when("unconsumed")))
  __attribute__((set_typestate(consumed)));
};

Mutex mu;

void thread_safety(P s) {
  auto l = [=]() {
    mu.unlock(); // expected-warning {{releasing mutex 'mu' that was not held}}
    [&](auto) {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
      }
    }(1);
  };
  l();
}

void consumed(P s) {
  auto l = [=]() {
    Token t;
    t.consume();
    t.consume(); // expected-warning {{invalid invocation of method 'consume' on object 't' while it is in the 'consumed' state}}
    [&](auto) {
      if (case [int w, 0] or [0, int w] = s) {
        sink(w);
      }
    }(1);
  };
  l();
}

void deep(P s) {
  auto outer = [=]() {
    auto middle = [=]() {
      auto inner = [=]() {
        mu.unlock(); // expected-warning {{releasing mutex 'mu' that was not held}}
        Token t;
        t.consume();
        t.consume(); // expected-warning {{invalid invocation of method 'consume' on object 't' while it is in the 'consumed' state}}
        [&](auto) {
          if (case [int w, 0] or [0, int w] = s) {
            sink(w);
          }
        }(1);
      };
      inner();
    };
    middle();
  };
  outer();
}

struct Holder {
  P s;
  void member() {
    auto l = [=, this]() {
      mu.unlock(); // expected-warning {{releasing mutex 'mu' that was not held}}
      [&](auto) {
        if (case [int w, 0] or [0, int w] = s) {
          sink(w);
        }
      }(1);
    };
    l();
  }
};

// The lambda that holds the generic lambda is in the handler of an expanded
// condition: it is parsed once, as the pattern of the lambda that the expansion
// builds for each candidate, and analyzed where it is parsed like the same
// lambda that holds no generic lambda; the lambdas that the expansion builds
// are analyzed as well.
void in_an_expanded_handler(P s, P t) {
  if (case [int v, 0] or [0, int v] = t) {
    auto l = [=]() {
      mu.unlock(); // expected-warning 1+ {{releasing mutex 'mu' that was not held}}
      [&](auto) {
        if (case [int w, 0] or [0, int w] = s) {
          sink(w);
        }
      }(v);
    };
    l();
  }
}
