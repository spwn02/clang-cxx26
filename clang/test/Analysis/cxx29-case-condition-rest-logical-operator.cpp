// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core -verify %s

// P2688R6 [stmt.pre]: what follows a case condition in the condition of a
// statement can be a logical operator. The control flow of the statement
// evaluates it as a value, to the last term, and branches on that one: the last
// element of the block that ends in the branch is the logical operator and not
// the rightmost leaf of the condition. The analyzer asserted that the element
// is the leaf ("could not resolve condition").

struct P { int a, b; };

bool cnd();

int rest_is_a_disjunction(int k) {
  int *np = nullptr;
  if (case 0 = k and (cnd() or cnd()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_conjunction(int k) {
  int *np = nullptr;
  if (case 0 = k and (cnd() and cnd()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_of_an_or_pattern(int k) {
  int *np = nullptr;
  if (case 0 or 1 = k and (cnd() or cnd()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_of_a_struct_pattern(P p) {
  int *np = nullptr;
  if (case [0, int a] or [int a, 0] = p and (cnd() or cnd()))
    return *np + a; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_of_a_wildcard(int k) {
  int *np = nullptr;
  if (case _ = k and (cnd() or cnd()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_after_a_term(int k) {
  int *np = nullptr;
  if (cnd() and case 0 = k and (cnd() or cnd()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_followed_by_a_term(int k) {
  int *np = nullptr;
  if (case 0 = k and (cnd() or cnd()) and cnd())
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_in_a_while(int k) {
  int *np = nullptr;
  while (case 0 = k and (cnd() or cnd()))
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_is_a_disjunction_in_a_for(int k) {
  int *np = nullptr;
  for (; case 0 = k and (cnd() or cnd());)
    return *np; // expected-warning {{Dereference of null pointer}}
  return 0;
}

int rest_does_not_hold_after_the_statement(int k) {
  int *np = nullptr;
  if (case 0 = k and (cnd() or cnd())) {
  }
  return *np; // expected-warning {{Dereference of null pointer}}
}
