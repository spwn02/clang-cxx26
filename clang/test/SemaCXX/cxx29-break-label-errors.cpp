// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

void f(int n) {
  a: f(n);
  break a; // expected-error {{'break' label does not name an enclosing loop or 'switch'}}
  while (n) {
    continue b; // expected-error {{'continue' label does not name an enclosing loop}}
  }
  s: switch (n) { case 1: continue s; } // expected-error {{label of 'continue' refers to a switch statement}}
  l: if (n) { while (n) break l; } // expected-error {{'break' label does not name an enclosing loop or 'switch'}}
  p: while (n) { q: f(n); break q; } // expected-error {{'break' label does not name an enclosing loop or 'switch'}}
}

void gotos() {
  a: for (;;) { goto a; } // expected-error {{'goto' to label 'a', which is defined more than once in this function}} \
                          // expected-note {{label 'a' is defined here}}
  a: for (;;) { }         // expected-note {{label 'a' is defined here}}
}

void lambdas() {
  o: for (;;) {
    auto l = [] { break o; }; // expected-error {{'break' label does not name an enclosing loop or 'switch'}}
    (void)l;
  }
}
