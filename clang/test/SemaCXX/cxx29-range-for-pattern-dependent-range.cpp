// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// expected-no-diagnostics

// A pattern range-for declares a hidden variable that the range-for statement
// initializes with each element, and filters its body with a pattern condition
// on it (`for (case P : range)` is `for (auto &&__match_element : range) if
// (case P = __match_element) body`). The hidden variable has no initializer in
// the written statement. When the range is dependent the loop is instantiated,
// and the instantiation of the hidden variable used to be rejected: "declaration
// of variable '__match_element1' with deduced type 'auto &&' requires an
// initializer", because the variable was not marked as a for-range declaration,
// whose initializer the instantiated range-for statement supplies. The same loop
// with a concrete range was accepted.

struct P { int x; int y; };
struct IntRange { int *begin(); int *end(); };
struct PairRange { P *begin(); P *end(); };

// ---- concrete ranges: accepted before and after ----------------------------

int concrete(IntRange r, PairRange p) {
  int sum = 0;
  for (case auto &&t : r) sum += t;
  for (case [auto x, auto y] : p) sum += x + y;
  return sum;
}

// ---- dependent ranges, each form in its own template -----------------------

template <class T> void forwarding_binding(T r) {
  for (case auto &&t : r) { (void)t; }
}

template <class T> int by_value_binding(T r) {
  int sum = 0;
  for (case int t : r) sum += t;
  return sum;
}

template <class T> int structured_pattern(T r) {
  int sum = 0;
  for (case [auto x, auto y] : r) sum += x + y;
  return sum;
}

template <class T> int nested_loops(T r) {
  int sum = 0;
  for (case auto &&a : r)
    for (case auto &&b : r)
      sum += a + b;
  return sum;
}

template <class T> int dependent_pattern_type(T r) {
  int sum = 0;
  for (case typename T::value_type t : r) sum += t;
  return sum;
}

struct IntList : IntRange { using value_type = int; };

void instantiate(IntRange i, PairRange p, IntList l) {
  forwarding_binding(i);
  forwarding_binding(p);
  (void)by_value_binding(i);
  (void)structured_pattern(p);
  (void)nested_loops(i);
  (void)dependent_pattern_type(l);
}
