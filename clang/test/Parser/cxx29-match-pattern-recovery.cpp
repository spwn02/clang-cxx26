// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A declaration pattern's variable that a pattern dropped by error recovery
// left behind used to trip an assertion at the end of the translation unit
// ("Didn't unmark var as having its initializer parsed"). Each form is in its
// own function so that a leak points at the form that leaks.

struct P { int x; };

int f1(P x, int y) {
  return match (x, y) {
    case [auto &&c, nope] => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

int f2(P x, int y) {
  return match (x, y) {
    case [auto &&c, ] => 1; // expected-error {{expected expression}}
    case _ => 0;
  };
}

int f3(P x, int y) {
  return match (x, y) {
    case [auto &&c, 0 +] => 1; // expected-error {{expected expression}}
    case _ => 0;
  };
}

int f4(P x, int y) {
  return match (x, y) {
    case [auto &&c, auto &&d, nope] => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

int f5(P x, int y) {
  return match (x, y) {
    case [[auto &&c], nope] => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

int f6(P x, int y) {
  return match (x, y) {
    case [{auto &&c nope}, 0] => 1; // expected-error {{expected '}'}} expected-note {{to match this '{'}}
    case _ => 0;
  };
}

int f7(P x, int y) {
  return match (x, y) {
    case [auto &&c, {nope}] => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

int f8(P x, int y) {
  return match (x, y) {
    case [auto &&c, nope] => c; // expected-error {{use of undeclared identifier 'nope'}} expected-error {{use of undeclared identifier 'c'}}
    case _ => 0;
  };
}

int f9(P x, int y) {
  return match (x, y) {
    case [auto &&c, nope] if (c) => c; // expected-error {{use of undeclared identifier 'nope'}} expected-error 2 {{use of undeclared identifier 'c'}}
    case _ => 0;
  };
}

int f10(P x, int y) {
  return match (x, y) {
    case [auto &&c, auto &&d] => 1; case [auto &&e, nope] => e; // expected-error {{use of undeclared identifier 'nope'}} expected-error {{use of undeclared identifier 'e'}}
    case _ => 0;
  };
}

int f101(P x) {
  return match (x) {
    case {auto &&c, nope} => 1; // expected-error {{expected '}'}} expected-note {{to match this '{'}}
    case _ => 0;
  };
}

int f102(P x) {
  return match (x) {
    case {auto &&c nope} => 1; // expected-error {{expected '}'}} expected-note {{to match this '{'}}
    case _ => 0;
  };
}

int f103(P x) {
  return match (x) {
    case {int: auto &&c nope} => 1; // expected-error {{expected '}'}} expected-note {{to match this '{'}}
    case _ => 0;
  };
}

int f104(P x) {
  return match (x) {
    case {.x: auto &&c nope} => 1; // expected-error {{expected '}'}} expected-note {{to match this '{'}}
    case _ => 0;
  };
}

int f105(P x) {
  return match (x) {
    case {auto &&c: 0} => 1; // expected-error {{expected a type before ':'}}
    case _ => 0;
  };
}

int f106(P x) {
  return match (x) {
    case (auto &&c nope) => 1; // expected-error {{expected ')'}} expected-note {{to match this '('}}
    case _ => 0;
  };
}

int f107(P x) {
  return match (x) {
    case auto &&c || nope => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

int f108(P x) {
  return match (x) {
    case [auto &&c] || [nope] => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

int f109(P x) {
  return match (x) {
    case [auto &&c] || [auto &&c] || [nope] => 1; // expected-error {{use of undeclared identifier 'nope'}}
    case _ => 0;
  };
}

template <class T> struct S {
  T v;
  template <class U> auto f(U y) {
    return match (v, y) {
      case [auto &&a, nope] => 1; // expected-error {{use of undeclared identifier 'nope'}}
      case _ => 0;
    };
  }
};

bool t1(P x) { return x match [auto &&c, nope]; } // expected-error {{no viable conversion from returned value of type 'P' to function return type 'bool'}} expected-error {{expected ';' after return statement}}
bool t2(int x) { return x match auto &&c || nope; } // expected-error {{expected ';' after return statement}}
