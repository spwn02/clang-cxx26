// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A braced alternative pattern (`{int &v}`) projects one of the states that
// the type of the subject has (the object that a pointer points to, the value
// of an optional-like type); in a function that is not a template the pattern
// of a case condition is checked against the type of its subject, and a type
// that has no state that the pattern matches is an error. In a template the
// condition is checked when the template is instantiated, and in the body of
// an expansion statement when it is expanded, once the type of the subject is
// known; the condition that could not be checked there was dropped without a
// diagnostic (a statement that has a handler that is never run).

long x = 3;

int not_a_template(long *p) {
  int s = 0;
  if (case {int &v} = p) // expected-error {{braced alternative pattern does not match any projectable state of 'long *'}}
    s += 1;
  return s;
}

template <class T>
int in_template(T p) {
  int s = 0;
  if (case {int &v} = p) // expected-error {{braced alternative pattern does not match any projectable state of 'long *'}}
    s += v;
  return s;
}
int use_in_template() { return in_template(&x); } // expected-note {{in instantiation of function template specialization 'in_template<long *>' requested here}}

// The state is one that the pattern matches.
int matching_state(int *p) {
  int s = 0;
  if (case {int &v} = p)
    s += v;
  return s;
}
template <class T>
int in_template_matching(T p) {
  int s = 0;
  if (case {int &v} = p)
    s += v;
  return s;
}
int use_matching() {
  int i = 1;
  return in_template_matching(&i) + matching_state(&i);
}

// In the body of an expansion statement.
int in_expansion() {
  int s = 0;
  template for (auto q : {&x}) { // expected-note {{in instantiation of expansion statement requested here}}
    if (case {int &v} = q) // expected-error {{braced alternative pattern does not match any projectable state of 'long *'}}
      s += v;
  }
  return s;
}

int in_expansion_matching() {
  int i = 1;
  int s = 0;
  template for (auto q : {&i}) {
    if (case {int &v} = q)
      s += v;
  }
  return s;
}

// In a loop.
template <class T>
int in_loop(T p) {
  int s = 0;
  while (case {int &v} = p) { // expected-error {{braced alternative pattern does not match any projectable state of 'long *'}}
    s += v;
    break;
  }
  return s;
}
int use_in_loop() { return in_loop(&x); } // expected-note {{in instantiation of function template specialization 'in_loop<long *>' requested here}}

// An or-pattern that no alternative of which matches is an error in a
// template as it is outside of one.
template <class T>
int or_in_template(T p) {
  int s = 0;
  if (case {int &v} or {int &v} = p) // expected-error {{braced alternative pattern does not match any projectable state of 'long *'}}
    s += v;
  return s;
}
int use_or_in_template() { return or_in_template(&x); } // expected-note {{in instantiation of function template specialization 'or_in_template<long *>' requested here}}
