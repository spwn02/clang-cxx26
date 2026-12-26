// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// P2688R6: a match in a case condition whose chain has an or-pattern, with a
// pack in the pattern of the match and in its guard. The match is expanded when
// the function is parsed, and transformed again for each alternative of the
// or-pattern before it: the elements of the pack are made again for each one,
// and the guard refers to those.

#include <cstdio>

static int opaque(int x) {
  volatile int v = x;
  return v;
}

struct P { int a, b; };
struct T3 { int a, b, c; };
struct T1 { int a; };

int sum_of(P p, T3 t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [3, auto&&... r] if ((0 + ... + r) > v)))
    return 1;
  return 0;
}

// The pack is the whole pattern, in a while condition, with a handler that
// reads it too.
int while_of(P p, T3 t) {
  int n = 0;
  while (case [0, int v] or [int v, 0] = p &&
         match (t, case [auto&&... r] if ((0 + ... + r) > v + n))) {
    ++n;
    if (n == 20) break;
  }
  return n;
}

int for_of(P p, T3 t) {
  int n = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p &&
                  match (t, case [auto&&... r] if ((0 + ... + r) > v + i));
       ++i)
    n += i;
  return n;
}

// Elements next to the pack, more than one pack-guard, one element.
int mixed(P p, T3 t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [int first, auto&&... r] if (first + (0 + ... + r) > v)))
    return 1;
  return 0;
}

int one_element(P p, T1 t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [auto&&... r] if ((0 + ... + r) > v)))
    return 1;
  return 0;
}

// Inside a template: the chain is transformed again by the instantiation.
template <class U> int templated(P p, U t) {
  if (case [0, int v] or [int v, 0] = p &&
      match (t, case [auto&&... r] if ((0 + ... + r) > v)))
    return 1;
  return 0;
}

int main() {
  int bad = 0;
  if (sum_of(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)}) != 1) { std::printf("sum_of(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (sum_of(P{opaque(2), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 1) { std::printf("sum_of(P{opaque(2), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (sum_of(P{opaque(9), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("sum_of(P{opaque(9), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (sum_of(P{opaque(0), opaque(10)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("sum_of(P{opaque(0), opaque(10)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (sum_of(P{opaque(0), opaque(1)}, T3{opaque(4), opaque(4), opaque(5)}) != 0) { std::printf("sum_of(P{opaque(0), opaque(1)}, T3{opaque(4), opaque(4), opaque(5)})\n"); ++bad; }
  if (sum_of(P{opaque(1), opaque(2)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("sum_of(P{opaque(1), opaque(2)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (while_of(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)}) != 11) { std::printf("while_of(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (while_of(P{opaque(4), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 8) { std::printf("while_of(P{opaque(4), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (while_of(P{opaque(40), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("while_of(P{opaque(40), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (for_of(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)}) != 55) { std::printf("for_of(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (for_of(P{opaque(40), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("for_of(P{opaque(40), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (mixed(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)}) != 1) { std::printf("mixed(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (mixed(P{opaque(12), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("mixed(P{opaque(12), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (one_element(P{opaque(0), opaque(1)}, T1{opaque(5)}) != 1) { std::printf("one_element(P{opaque(0), opaque(1)}, T1{opaque(5)})\n"); ++bad; }
  if (one_element(P{opaque(5), opaque(0)}, T1{opaque(5)}) != 0) { std::printf("one_element(P{opaque(5), opaque(0)}, T1{opaque(5)})\n"); ++bad; }
  if (templated(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)}) != 1) { std::printf("templated(P{opaque(0), opaque(1)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (templated(P{opaque(20), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)}) != 0) { std::printf("templated(P{opaque(20), opaque(0)}, T3{opaque(3), opaque(4), opaque(5)})\n"); ++bad; }
  if (templated(P{opaque(2), opaque(0)}, T1{opaque(5)}) != 1) { std::printf("templated(P{opaque(2), opaque(0)}, T1{opaque(5)})\n"); ++bad; }
  return bad;
}
