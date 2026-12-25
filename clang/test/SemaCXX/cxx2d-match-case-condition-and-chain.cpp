// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// P2688R6 [stmt.pre] (a pattern condition): a condition may be a conjunction of
// operands, some of which are case conditions. While such a condition is parsed,
// a case condition whose or-pattern declares variables has not yet been
// expanded into its candidates, so the checks that run at the end of the
// condition (the unsequenced-operation check folds the operands of `and`) must
// not evaluate the pattern: its decomposition state does not exist yet. The
// evaluator used to assert ("expected decomposition pattern state"). Each form
// is in its own function so that a regression names the form that broke.

struct Pair { int first; int second; };
struct Nest { Pair inner; int other; };

int and_after(Pair pair, bool b) {
  if (case [0, int v] or [int v, 0] = pair and b)
    return v;
  return 0;
}

int and_before(Pair pair, bool b) {
  if (b and case [0, int v] or [int v, 0] = pair)
    return v;
  return 0;
}

int and_both(Pair pair, Pair other, bool b) {
  if (case [0, int v] or [int v, 0] = pair and case [int w, _] = other and b)
    return v + w;
  return 0;
}

int and_twice(Pair pair, bool b) {
  if (case [0, int v] or [int v, 0] = pair and b and b)
    return v;
  return 0;
}

int nested_decomposition(Nest nest, bool b) {
  if (case [[0, int v] or [int v, 0], _] = nest and b)
    return 1;
  return 0;
}

int while_loop(Pair pair, bool b) {
  while (case [0, int v] or [int v, 0] = pair and b)
    return v;
  return 0;
}

int for_loop(Pair pair, bool b) {
  for (; case [0, int v] or [int v, 0] = pair and b;)
    return v;
  return 0;
}

int constexpr_if() {
  if constexpr (case [0, int v] or [int v, 0] = Pair{0, 1} and true)
    return v;
  return 0;
}

template <class T> int in_template(T pair, bool b) {
  if (case [0, int v] or [int v, 0] = pair and b)
    return v;
  return 0;
}
int instantiate(Pair p) { return in_template(p, true); }
