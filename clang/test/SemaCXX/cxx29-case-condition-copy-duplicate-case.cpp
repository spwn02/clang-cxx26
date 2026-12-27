// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// P2688R6 [stmt.pre]: a label of a switch statement in the handler of an
// expanded case condition is in each copy of the handler, and the labels of the
// copies have the value that the one that is written has: the switch statement
// tells that a value is the same as that of another label once, for the place
// that the label is written at, however many copies there are.

struct P { int a, b; };

int in_switch(P p, int k) {
  switch (k) {
  case 1:
    if (case [0, int v] or [int v, 0] = p) {
    case 1: // expected-error {{duplicate case value '1'}}
      return v; // expected-note@-3 {{previous case defined here}}
    }
  }
  return 0;
}

int in_switch_three_candidates(P p, int k) {
  switch (k) {
  case 1:
    if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    case 1: // expected-error {{duplicate case value '1'}}
      return v; // expected-note@-3 {{previous case defined here}}
    }
  }
  return 0;
}

int nested(P p, P q, int k) {
  switch (k) {
  case 1:
    if (case [0, int v] or [int v, 0] = p) {
      if (case [0, int w] or [int w, 0] = q) {
      case 1: // expected-error {{duplicate case value '1'}}
        return v + w; // expected-note@-4 {{previous case defined here}}
      }
    }
  }
  return 0;
}
