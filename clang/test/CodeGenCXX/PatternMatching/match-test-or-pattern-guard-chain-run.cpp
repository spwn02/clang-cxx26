// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A `match (...)` test that is a term of the condition of an if, while or for
// statement, with an or-pattern that has bindings and a guard, next to a case
// condition whose or-pattern selects between alternatives (see
// SemaCXX/cxx29-match-test-or-pattern-guard-retransform.cpp for the AST side).
// The test is expanded where it is written, and the expansion of the statement
// transforms it again for each candidate of the case condition: the guard of
// every candidate has to name the declarations of that candidate. Each
// function is run at -O0 and at -O2 with the arguments that tell the
// alternatives apart; the values are computed by hand:
//   [0, int v] or [int v, 0]  : a == 0 gives v = b, otherwise b == 0 gives v = a
//   [1, int w] or [int w, 2]  : a == 1 gives w = b, otherwise b == 2 gives w = a
//   [3, int u] or [int u, 4]  : a == 3 gives u = b, otherwise b == 4 gives u = a
// The first alternative that matches is the one that is used, and a guard that
// fails does not try the next alternative.

#include <stdio.h>

struct P { int a, b; };

// The arguments are read through volatile objects: nothing is folded away.
static P ld(P x) {
  volatile int a = x.a, b = x.b;
  return P{a, b};
}

static int Failures = 0;
#define CHECK(Call, Expected)                                                  \
  do {                                                                         \
    int Got = (Call);                                                          \
    if (Got != (Expected)) {                                                   \
      ++Failures;                                                              \
      printf("line %d: %s is %d, expected %d\n", __LINE__, #Call, Got,         \
             (Expected));                                                      \
    }                                                                          \
  } while (0)


// The guard names the binding of the test only.
static int own(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w == 9)))
    return 1000 + v;
  return -1;
}

// The guard names the bindings of the test and of the case condition.
static int both(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w > v)))
    return 1000 + v;
  return -1;
}

// The guard names the binding of the case condition only.
static int outer_only(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (v > 5)))
    return 1000 + v;
  return -1;
}

// The guard has a declaration of its own, from a binding of the test.
static int guard_init(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (int k = w * 2 + v; k > 20)))
    return 1000 + v;
  return -1;
}

// The test first.
static int first(P p, P q) {
  if (match (q, case [1, int w] or [int w, 2] if (w == 9)) &&
      case [0, int v] or [int v, 0] = p)
    return 1000 + v;
  return -1;
}

// Two tests, after the case condition, and one on each side of it.
static int two(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w == 9)) &&
      match (r, case [3, int u] or [int u, 4] if (u > v)))
    return 1000 + v;
  return -1;
}

static int middle(P p, P q, P r) {
  if (match (q, case [1, int w] or [int w, 2] if (w == 9)) &&
      case [0, int v] or [int v, 0] = p &&
      match (r, case [3, int u] or [int u, 4] if (u > v)))
    return 1000 + v;
  return -1;
}

// An else-if condition.
static int else_if(P p, P q) {
  if (p.a == 99)
    return 99;
  else if (case [0, int v] or [int v, 0] = p &&
           match (q, case [1, int w] or [int w, 2] if (w > v)))
    return 1000 + v;
  else
    return -1;
}

// The continuation of a while and of a for statement.
static int while_alt1(P q) {  // v is 0, 1, 2 (the first alternative)
  int n = 0;
  P p{0, 0};
  while (case [0, int v] or [int v, 0] = p &&
         match (q, case [1, int w] or [int w, 2] if (w > v))) {
    n += v;
    ++p.b;
  }
  return n;
}

static int while_alt2(P q) {  // v is 5, 6, 7, 8 (the second alternative)
  int n = 0;
  P p{5, 0};
  while (case [0, int v] or [int v, 0] = p &&
         match (q, case [1, int w] or [int w, 2] if (w > v))) {
    n += v;
    ++p.a;
  }
  return n;
}

static int for_both(P q) {  // v is 0 (first), 1, 2 (second)
  int n = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = P{i, 0} &&
                  match (q, case [1, int w] or [int w, 2] if (w > v));
       ++i)
    n += v;
  return n;
}

// A binding that is declared `auto`: the declaration of the alternative that a
// candidate does not choose has no type to compare in the guard.
static int with_auto(P p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, auto w] or [auto w, 2] if (w > v)))
    return 1000 + v;
  return -1;
}

// In a lambda, in the handler of another case condition, and in a template
// (the template is instantiated from the test that the parser did not expand).
static int in_lambda(P p, P q) {
  auto l = [&](P pp) {
    if (case [0, int v] or [int v, 0] = pp &&
        match (q, case [1, int w] or [int w, 2] if (w > v)))
      return 1000 + v;
    return -1;
  };
  return l(p);
}

static int in_generic_lambda(P p, P q) {
  auto l = [&](auto pp) {
    if (case [0, int v] or [int v, 0] = pp &&
        match (q, case [1, int w] or [int w, 2] if (w > v)))
      return 1000 + v;
    return -1;
  };
  return l(p);
}

static int in_handler(P p, P q, P r) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [&](P pp) {
      if (case [1, int x] or [int x, 1] = pp &&
          match (q, case [1, int w] or [int w, 2] if (w > v)))
        return x * 100 + v;
      return -1;
    };
    return l(r);
  }
  return -2;
}

template <class T>
static int in_template(T p, P q) {
  if (case [0, int v] or [int v, 0] = p &&
      match (q, case [1, int w] or [int w, 2] if (w > v)))
    return 1000 + v;
  return -1;
}

// A generic lambda of a template: the test is instantiated twice, the second
// time from the instantiation of the first.
template <class T>
static int in_template_lambda(T t, P q) {
  auto l = [&](auto pp) {
    if (case [0, int v] or [int v, 0] = pp &&
        match (q, case [1, int w] or [int w, 2] if (w > v)))
      return 1000 + v;
    return -1;
  };
  return l(t);
}

// Two bindings of the test, and an or-pattern inside a decomposition next to a
// binding that has no alternative.
struct T { int a, b, c; };
struct R { int a; P p; };
//   [0, int s, int u] or [int s, int u, 0]  : a == 0 gives (b, c), else c == 0 gives (a, b)
//   [int a, [1, int b] or [int b, 2]]       : the member p is [1, b] or [b, 2]

static int two_names(P p, T t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [0, int s, int u] or [int s, int u, 0] if (s * 10 + u > v)))
    return 1000 + v;
  return -1;
}

static int nested_or(P p, R r) {
  if (case [0, int v] or [int v, 0] = p &&
      match (r, case [int a, [1, int b] or [int b, 2]] if (a + b > v)))
    return 1000 + v;
  return -1;
}

int main() {
  // own
  CHECK(own(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(own(ld(P{0, 5}), ld(P{9, 2})), 1005);
  CHECK(own(ld(P{7, 0}), ld(P{1, 9})), 1007);
  CHECK(own(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(own(ld(P{0, 5}), ld(P{1, 3})), -1);
  CHECK(own(ld(P{7, 0}), ld(P{3, 2})), -1);
  CHECK(own(ld(P{7, 0}), ld(P{1, 2})), -1);
  CHECK(own(ld(P{3, 4}), ld(P{1, 9})), -1);
  CHECK(own(ld(P{0, 5}), ld(P{4, 4})), -1);
  // both: the guard names w and v
  CHECK(both(ld(P{0, 5}), ld(P{1, 6})), 1005);
  CHECK(both(ld(P{7, 0}), ld(P{1, 6})), -1);
  CHECK(both(ld(P{7, 0}), ld(P{6, 2})), -1);
  CHECK(both(ld(P{7, 0}), ld(P{8, 2})), 1007);
  CHECK(both(ld(P{0, 5}), ld(P{8, 2})), 1005);
  CHECK(both(ld(P{0, 5}), ld(P{1, 4})), -1);
  // outer_only
  CHECK(outer_only(ld(P{0, 5}), ld(P{1, 3})), -1);
  CHECK(outer_only(ld(P{7, 0}), ld(P{1, 3})), 1007);
  CHECK(outer_only(ld(P{7, 0}), ld(P{3, 2})), 1007);
  CHECK(outer_only(ld(P{7, 0}), ld(P{4, 4})), -1);
  // guard_init
  CHECK(guard_init(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(guard_init(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(guard_init(ld(P{0, 5}), ld(P{1, 7})), -1);
  CHECK(guard_init(ld(P{7, 0}), ld(P{6, 2})), -1);
  // first
  CHECK(first(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(first(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(first(ld(P{7, 0}), ld(P{1, 3})), -1);
  CHECK(first(ld(P{3, 4}), ld(P{1, 9})), -1);
  // two
  CHECK(two(ld(P{0, 5}), ld(P{1, 9}), ld(P{3, 6})), 1005);
  CHECK(two(ld(P{7, 0}), ld(P{9, 2}), ld(P{8, 4})), 1007);
  CHECK(two(ld(P{7, 0}), ld(P{9, 2}), ld(P{6, 4})), -1);
  CHECK(two(ld(P{0, 5}), ld(P{9, 2}), ld(P{6, 4})), 1005);
  CHECK(two(ld(P{0, 5}), ld(P{1, 3}), ld(P{3, 6})), -1);
  // middle
  CHECK(middle(ld(P{0, 5}), ld(P{1, 9}), ld(P{3, 6})), 1005);
  CHECK(middle(ld(P{7, 0}), ld(P{9, 2}), ld(P{6, 4})), -1);
  CHECK(middle(ld(P{7, 0}), ld(P{9, 2}), ld(P{8, 4})), 1007);
  CHECK(middle(ld(P{7, 0}), ld(P{1, 2}), ld(P{8, 4})), -1);
  // else_if
  CHECK(else_if(ld(P{99, 0}), ld(P{1, 9})), 99);
  CHECK(else_if(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(else_if(ld(P{7, 0}), ld(P{1, 9})), 1007);
  CHECK(else_if(ld(P{7, 0}), ld(P{1, 6})), -1);
  // loops
  CHECK(while_alt1(ld(P{1, 3})), 3);
  CHECK(while_alt1(ld(P{3, 2})), 3);
  CHECK(while_alt1(ld(P{1, 1})), 0);
  CHECK(while_alt2(ld(P{1, 9})), 26);
  CHECK(while_alt2(ld(P{9, 2})), 26);
  CHECK(while_alt2(ld(P{1, 6})), 5);
  CHECK(for_both(ld(P{1, 3})), 3);
  CHECK(for_both(ld(P{4, 2})), 6);
  CHECK(for_both(ld(P{1, 0})), 0);
  // an auto binding
  CHECK(with_auto(ld(P{0, 5}), ld(P{1, 6})), 1005);
  CHECK(with_auto(ld(P{7, 0}), ld(P{1, 6})), -1);
  CHECK(with_auto(ld(P{7, 0}), ld(P{8, 2})), 1007);
  CHECK(with_auto(ld(P{0, 5}), ld(P{4, 2})), -1);
  // lambdas, templates
  CHECK(in_lambda(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(in_lambda(ld(P{7, 0}), ld(P{1, 6})), -1);
  CHECK(in_lambda(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(in_lambda(ld(P{0, 5}), ld(P{4, 2})), -1);
  CHECK(in_generic_lambda(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(in_generic_lambda(ld(P{7, 0}), ld(P{1, 6})), -1);
  CHECK(in_generic_lambda(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(in_generic_lambda(ld(P{0, 5}), ld(P{4, 2})), -1);
  CHECK(in_template(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(in_template(ld(P{7, 0}), ld(P{1, 6})), -1);
  CHECK(in_template(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(in_template(ld(P{0, 5}), ld(P{4, 2})), -1);
  CHECK(in_template_lambda(ld(P{0, 5}), ld(P{1, 9})), 1005);
  CHECK(in_template_lambda(ld(P{7, 0}), ld(P{1, 6})), -1);
  CHECK(in_template_lambda(ld(P{7, 0}), ld(P{9, 2})), 1007);
  CHECK(in_template_lambda(ld(P{0, 5}), ld(P{4, 2})), -1);
  // in the handler of another case condition
  CHECK(in_handler(ld(P{0, 5}), ld(P{1, 9}), ld(P{1, 3})), 305);
  CHECK(in_handler(ld(P{7, 0}), ld(P{1, 9}), ld(P{4, 1})), 407);
  CHECK(in_handler(ld(P{7, 0}), ld(P{1, 6}), ld(P{1, 3})), -1);
  CHECK(in_handler(ld(P{3, 4}), ld(P{1, 9}), ld(P{1, 3})), -2);
  // two bindings, an or-pattern inside a decomposition
  CHECK(two_names(ld(P{0, 5}), T{0, 6, 0}), 1005);
  CHECK(two_names(ld(P{0, 5}), T{4, 9, 0}), 1005);
  CHECK(two_names(ld(P{7, 0}), T{0, 0, 3}), -1);
  CHECK(two_names(ld(P{7, 0}), T{0, 1, 0}), 1007);
  CHECK(two_names(ld(P{7, 0}), T{1, 2, 3}), -1);
  CHECK(nested_or(ld(P{0, 5}), R{1, P{1, 6}}), 1005);
  CHECK(nested_or(ld(P{0, 5}), R{1, P{6, 2}}), 1005);
  CHECK(nested_or(ld(P{7, 0}), R{1, P{1, 6}}), -1);
  CHECK(nested_or(ld(P{7, 0}), R{2, P{1, 6}}), 1007);
  CHECK(nested_or(ld(P{7, 0}), R{2, P{5, 5}}), -1);
  if (Failures)
    printf("%d failures\n", Failures);
  return Failures != 0;
}
