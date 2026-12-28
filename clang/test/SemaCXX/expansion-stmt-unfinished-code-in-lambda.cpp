// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// Code that is being written: an expression in the body of an expansion
// statement in a lambda-expression that an error drops left its captures to the
// next expression of the lambda-expression, and an assertion failed.

struct P { int a, b; };
void use(int = 0);

int operand(P p) {
  int s = 0;
  auto l = [&] {
    template for (auto x : p) {
      s +
    } // expected-error {{expected expression}}
    use();
  };
  l();
  return s;
}

int member(P p) {
  P s{};
  auto l = [&] {
    template for (auto x : p) {
      s.
    } // expected-error {{expected unqualified-id}}
    use(s.a);
  };
  l();
  return s.a;
}

int argument(P p) {
  const int s = 0;
  auto l = [&] {
    template for (auto x : p) {
      use(s x); // expected-error {{expected ')'}} expected-note {{to match this '('}}
    }
    use(s);
  };
  l();
  return s;
}

struct Member {
  int m = 0;
  void f() {
    auto l = [this] {
      template for (auto x : {1, 2}) {
        m +
      } // expected-error {{expected expression}}
      use(m);
    };
    l();
  }
};
