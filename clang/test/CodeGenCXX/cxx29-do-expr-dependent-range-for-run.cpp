// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A do-expression that holds a range-based 'for' over a range that depends on a
// template parameter is instantiated, run, and gives the value that is
// computed by hand (it was rejected at its definition as falling off its end).
// See SemaCXX/cxx29-do-expr-dependent-range-for.cpp for the diagnostics.

#include <stdio.h>

static int failed = 0;
#define EXPECT(CALL, VALUE)                                                   \
  do {                                                                        \
    auto Got = (CALL);                                                        \
    if (!(Got == (VALUE))) {                                                  \
      ++failed;                                                               \
      printf("FAIL line %d: %s: got %g, wanted %g\n", __LINE__, #CALL,        \
             (double)Got, (double)(VALUE));                                   \
    }                                                                         \
  } while (0)

struct Pair2 {
  int v[2] = {1, 2};
  const int *begin() const { return v; }
  const int *end() const { return v + 2; }
};
struct Empty {
  const int *begin() const { return nullptr; }
  const int *end() const { return nullptr; }
};
struct Iter {
  int i;
  int operator*() const { return i; }
  Iter &operator++() { ++i; return *this; }
  bool operator!=(Iter o) const { return i != o.i; }
};
struct Iota {
  int n;
  Iter begin() const { return {0}; }
  Iter end() const { return {n}; }
};

// 'do_return' after the loop.
template <class T> int sum(T &r) {
  return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
}
// 'do_return' in the loop, and after it.
template <class T> int first_even(T &r) {
  return do -> int {
    for (auto &&t : r) {
      if (t % 2 == 0)
        do_return t;
    }
    do_return -1;
  };
}
// Nested loops.
template <class T> int sum2(T &rr) {
  return do -> int {
    int s = 0;
    for (auto &&row : rr)
      for (auto &&t : row)
        s += t;
    do_return s;
  };
}
template <class T> int find_in_rows(T &rr, int v) {
  return do -> int {
    int row = 0;
    for (auto &&r : rr) {
      for (auto &&t : r) {
        if (t == v)
          do_return row;
      }
      ++row;
    }
    do_return -1;
  };
}
// 'break' and 'continue' of the loop.
template <class T> int sum_until(T &r, int stop) {
  return do -> int {
    int s = 0;
    for (auto &&t : r) {
      if (t == stop)
        break;
      if (t < 0)
        continue;
      s += t;
    }
    do_return s;
  };
}
// 'for' and 'while' with a condition that depends on the template.
template <class T> int count_down(T v) {
  return do -> int { int n = 0; while (v > 0) { --v; ++n; } do_return n; };
}
template <class T> int count_up(T v) {
  return do -> int { int n = 0; for (T i = 0; i < v; ++i) ++n; do_return n; };
}
// A deduced result type that depends on the template.
template <class T> auto sum_t(T (&a)[3]) {
  return do { T s = 0; for (auto &&t : a) s += t; do_return s; };
}
// A member of a class template, a generic lambda, a lambda in a template.
template <class T> struct Box {
  T r;
  int sum() const {
    return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
  }
};
auto generic_sum = [](auto &&r) {
  return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
};
template <class T> int lambda_sum(T r) {
  auto l = [&r] {
    return do -> int { int s = 0; for (auto &&t : r) s += t; do_return s; };
  };
  return l();
}

int main() {
  int a[4] = {1, 2, 3, 4};
  Pair2 p;
  Empty e;
  Iota iota{5};
  EXPECT(sum(a), 10);
  EXPECT(sum(p), 3);
  EXPECT(sum(e), 0);
  EXPECT(sum(iota), 0 + 1 + 2 + 3 + 4);

  int odd[3] = {1, 3, 5};
  EXPECT(first_even(a), 2);
  EXPECT(first_even(odd), -1);
  EXPECT(first_even(iota), 0);
  EXPECT(first_even(e), -1);

  int m[2][3] = {{1, 2, 3}, {4, 5, 6}};
  EXPECT(sum2(m), 21);
  EXPECT(find_in_rows(m, 5), 1);
  EXPECT(find_in_rows(m, 3), 0);
  EXPECT(find_in_rows(m, 7), -1);

  int mixed[6] = {1, -2, 3, 9, 5, 6};
  EXPECT(sum_until(mixed, 9), 4);       // 1 + 3: -2 skipped, the loop ends at 9
  EXPECT(sum_until(mixed, 100), 24);   // 1 + 3 + 9 + 5 + 6 (-2 skipped)

  EXPECT(count_down(5), 5);
  EXPECT(count_down(0), 0);
  EXPECT(count_down(-3L), 0);
  EXPECT(count_up(7L), 7);
  EXPECT(count_up((short)3), 3);

  double d[3] = {1.5, 2.5, 3.0};
  EXPECT(sum_t(d), 7.0);
  int ia[3] = {4, 5, 6};
  EXPECT(sum_t(ia), 15);

  Box<Pair2> b;
  EXPECT(b.sum(), 3);
  EXPECT(generic_sum(a), 10);
  EXPECT(generic_sum(iota), 10);
  EXPECT(lambda_sum(p), 3);

  return failed;
}
