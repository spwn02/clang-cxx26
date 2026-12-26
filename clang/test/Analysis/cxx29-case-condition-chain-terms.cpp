// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core,deadcode -verify %s

// P2688R6 [stmt.pre]: the condition of an if statement is a chain of terms, and
// a case condition is a term like any other: it can follow a term that is not
// one, it can follow another case condition, and what follows it can be a
// lambda. The control flow of the statement leaves the chain at the pattern
// test of the last case condition, whichever term the condition ends with: the
// analyzer did not find the term that the branch depends on ("could not resolve
// condition") when the chain did not start with the case condition.
//
// The statements of the handler of an expanded condition (an or-pattern) are
// not children of the nodes that hold them; the analyzer has to find their
// parents all the same (a declaration of a local class with a declarator).

struct P { int a, b; };

int case_after_term(int a, bool b) {
  int *np = nullptr;
  if (b and case 0 = a)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int case_after_two_terms(int a, bool b, bool c) {
  int *np = nullptr;
  if (b and c and case 0 = a)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int two_case_conditions(P p, P q) {
  int *np = nullptr;
  if (case [int v, 0] = p and case [int w, 1] = q)
    return *np + v + w; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int two_case_conditions_and_lambda(P p, P q) {
  int *np = nullptr;
  if (case [int v, 0] = p and case [int w, 1] = q and [&] { return v + w > 0; }())
    return *np + v + w; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int term_case_term(P p, bool b, int k) {
  int *np = nullptr;
  if (b and case [int v, 0] = p and k > 0)
    return *np + v; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int local_class_in_handler(P p) {
  int *np = nullptr;
  if (case [0, int v] or [int v, 0] = p) {
    struct L { int x; } u{v};
    return *np + u.x; // expected-warning {{Dereference of null pointer}}
  }
  return 0;
}

int local_class_in_while_handler(P p) {
  int *np = nullptr;
  while (case [0, int v] or [int v, 0] = p) {
    struct L { int x; } u{v};
    return *np + u.x; // expected-warning {{Dereference of null pointer}}
  }
  return 0;
}

int local_class_in_match_arm(P p) {
  int *np = nullptr;
  match (p) {
    case [0, int v] or [int v, 0] => {
      struct L { int x; } u{v};
      return *np + u.x; // expected-warning {{Dereference of null pointer}}
    }
    case _ => return 0;
  }
}

int local_class_in_match_single_arm(P p) {
  int *np = nullptr;
  match (p) {
    case [0, int v] => {
      struct L { int x; } u{v};
      return *np + u.x; // expected-warning {{Dereference of null pointer}}
    }
    case _ => return 0;
  }
}
