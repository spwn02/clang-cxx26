// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// An arm whose or-pattern has no alternative that applies to the subject is an
// error where the subject is known: the arm cannot match anything, and the
// alternatives declare names that its handler uses. Only a match that is kept
// for a later transformation (the body of a generic lambda of a template, a
// subject that depends on a template parameter) leaves the choice of the
// alternative to that transformation, and skips the arm of the alternatives
// that do not apply (with -Wmatch-case-never-selected). The skip was made for
// every match that has an or-pattern with a binding, and the arm of a plain
// function was dropped without a diagnostic.

struct Pair { int a, b; };

int plain(int p) {
  return match (p) {
    case [int a, 0] or [0, int a] => a; // expected-error {{braced alternative pattern does not match any projectable state of 'int'}}
    case _ => 2;
  };
}

// The specific error, not 'not exhaustive': there is no catch-all arm.
int no_catch_all(int p) {
  return match (p) {
    case [int a, 0] or [0, int a] => a; // expected-error {{braced alternative pattern does not match any projectable state of 'int'}}
  };
}

// A subject of known type in a template: the instantiation has no alternative
// to choose either.
template <class T> int known_subject(T) {
  int p = 3;
  return match (p) {
    case [int a, 0] or [0, int a] => a; // expected-error {{braced alternative pattern does not match any projectable state of 'int'}}
    case _ => 2;
  };
}
int use_known() { return known_subject(0); } // expected-note {{in instantiation of function template specialization 'known_subject<int>' requested here}}

// A subject that depends on the template parameter: the arm is skipped.
template <class T> int dependent_subject(T p) {
  return match (p) {
    case [int a, 0] or [0, int a] => a; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{cannot bind non-class, non-array type 'int'}}
    case _ => 2;
  };
}
int use_dependent() { return dependent_subject(7); }

// The body of a generic lambda is transformed again with the argument.
template <class T> int lambda_subject(T) {
  auto l = [](auto w) {
    return match (w) {
      case [int a, 0] or [0, int a] => a; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{cannot bind non-class, non-array type 'int'}}
      case _ => 2;
    };
  };
  return l(7);
}
int use_lambda() { return lambda_subject(0); }

// The arm applies to a subject that it fits: no diagnostic.
int fits(Pair p) {
  return match (p) {
    case [int a, 0] or [0, int a] => a;
    case _ => 2;
  };
}

// The condition form of a case condition has the error too.
int condition(int p) {
  if (case [int a, 0] or [0, int a] = p) // expected-error {{braced alternative pattern does not match any projectable state of 'int'}}
    return a;
  return 2;
}
