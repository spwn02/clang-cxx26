// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wno-unused-value -verify %s

// P2688R6 [stmt.pre]: the name of a binding that an or-pattern declares is in
// scope in the rest of the case condition, and the subject of the case
// condition is not: the binding is not initialized when the subject is
// evaluated. A name that is corrected to such a binding (a typo), and a name
// that refers to it, are errors in the subject, like for a pattern without an
// or-pattern, in a handler that is expanded as well.

struct P { int a, b; };

void typo_corrected_to_binding(P s) {
  if (case [2, int v66] or [0, int v66] = P{v61, 1}) { // expected-error {{use of undeclared identifier 'v61'; did you mean 'v66'?}} expected-note {{'v66' declared here}} expected-error {{pattern binding 'v66' cannot be used in its own subject initializer}}
  }
}

void named_binding(P s) {
  if (case [2, int v66] or [0, int v66] = P{v66, 1}) { // expected-error {{pattern binding 'v66' cannot be used in its own subject initializer}}
  }
}

void named_binding_single(P s) {
  if (case [2, int v66] = P{v66, 1}) { // expected-error {{pattern binding 'v66' cannot be used in its own subject initializer}}
  }
}

void in_expanded_handler(P s) {
  while (case [0, int v2] or [2, int v2] = s) {
    if (case [2, int v66] or [0, int v66] = P{v67, 1}) { // expected-error {{use of undeclared identifier 'v67'; did you mean 'v66'?}} expected-note {{'v66' declared here}} expected-error {{pattern binding 'v66' cannot be used in its own subject initializer}}
    }
  }
}

// The nest of the report: a generic lambda with the conditions nested in a
// handler, and a subject that is not declared.
void in_lambda_in_expanded_handler(P s) {
  while (case [0, int v2] or [2, int v2] = s) {
    [](auto x) {
      if (case [0, int v61] = Qq{1, 2}) { // expected-error {{use of undeclared identifier 'Qq'}}
        if (case [2, int v66] or [0, int v66] = P{v61, 1}) { // expected-error {{use of undeclared identifier 'v61'; did you mean 'v66'?}} expected-note {{'v66' declared here}} expected-error {{pattern binding 'v66' cannot be used in its own subject initializer}}
        }
      }
    };
  }
}

// An or-pattern whose binding is used in the next condition of the chain is
// fine: the binding is initialized then.
int chain(P s) {
  if (case [2, int v] or [0, int v] = s and case [int w, 1] = P{v, 1})
    return v + w;
  return 0;
}
