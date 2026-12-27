// RUN: %clang_cc1 -std=c++2d -fsyntax-only -Wfor-loop-analysis -verify %s

// P2688R6 [stmt.pre]: -Wfor-loop-analysis looks at the condition of a for
// statement whose condition holds a case condition, expanded or not, like at
// the condition of any other for statement. The variables of the condition are
// those it names, in the subject of the case condition and in its guard.

struct P { int a, b; };
void sink(int);

// A condition with a case condition.
void plain_unchanged(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [0, int v] = t; ++k) // expected-warning {{variables 'i' and 't' used in loop condition not modified in loop body}}
    sink(v);
}
void plain_incremented(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [0, int v] = t; ++i)
    sink(v);
}
void plain_body_changes_counter(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [0, int v] = t; ++k) {
    sink(v);
    i = 5;
  }
}
void plain_body_changes_subject(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [0, int v] = t; ++k) {
    t.a = 2;
    sink(v);
  }
}
void plain_pattern_first(P t) {
  int k = 0;
  for (int i = 0; case [0, int v] = t and i < v; ++k) // expected-warning {{variables 't' and 'i' used in loop condition not modified in loop body}}
    sink(v);
}
void plain_integer_subject(int tt) {
  int k = 0;
  for (int i = 0; i < 3 and case 0 = tt; ++k) // expected-warning {{variables 'i' and 'tt' used in loop condition not modified in loop body}}
    sink(i);
}
void plain_integer_subject_changed(int tt) {
  int k = 0;
  for (int i = 0; i < 3 and case 0 = tt; ++k) {
    tt = 1;
    sink(i);
  }
}
// A binding that is a reference changes the subject through the handler.
void plain_reference_binding(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [int &v, 0] = t; ++k) {
    v = 1;
    sink(i);
  }
}

// An or-pattern expands the statement: the loop is written once and is
// reported once.
void expanded_unchanged(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [0, int v] or [int v, 0] = t; ++k) // expected-warning {{variables 'i' and 't' used in loop condition not modified in loop body}}
    sink(v);
}
void expanded_incremented(P t) {
  int k = 0;
  for (int i = 0; i < 3 and case [0, int v] or [int v, 0] = t; ++i)
    sink(v);
}
void expanded_pattern_first(P t) {
  int k = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = t and i < v; ++k) // expected-warning {{variables 't' and 'i' used in loop condition not modified in loop body}}
    sink(v);
}

// A for statement in the handler of an expanded statement is written once and
// is expanded for every candidate: it is reported once, for the place that it
// is written at (see cxx29-case-condition-handler-duplicate-diagnostics.cpp).
int handler_twin(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    for (int i = 0; i < 10;) { // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
      int j = 0;
      j++;
    }
    return 1;
  }
  return 0;
}
int handler_lambda(P p) {
  if (case [0, int v] or [int v, 0] or [3, int v] = p) {
    auto l = [&] { // expected-note {{while substituting into a lambda expression here}}
      for (int i = 0; i < 10;) { // expected-warning {{variable 'i' used in loop condition not modified in loop body}}
        int j = 0;
        j++;
      }
      return 1;
    };
    return l();
  }
  return 0;
}
