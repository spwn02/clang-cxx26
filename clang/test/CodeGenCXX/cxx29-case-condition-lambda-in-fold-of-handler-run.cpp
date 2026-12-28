// RUN: %clangxx -std=c++29 -O0 %s -o %t0
// RUN: %t0 | FileCheck %s
// RUN: %clangxx -std=c++29 -O2 %s -o %t2
// RUN: %t2 | FileCheck %s

// P2688R6: the handler of a case condition, or of an arm of a match, in a
// template has a lambda-expression in a pack expansion. The handler is
// transformed for its candidate, and the lambda-expression for each element of
// the pack: that was an assertion for the second element, whose closure type
// was the second one for the lambda-expression in the scope of the handler
// (also with one alternative in the pattern).

extern "C" int printf(const char *, ...);
struct P { int a, b; };

// How many times it was called for the closure type.
template <class F> int once(F) {
  static int n = 0;
  return ++n;
}

template <class... T> int one_alternative(P p, T... xs) {
  int r = 0;
  if (case [int x, 1] = p) {
    ((r = r * 10 + [xs, x] { return xs + x; }()), ...);
  }
  return r;
}

template <class... T> int alternatives(P p, T... xs) {
  if (case [int x, 1] or [1, int x] = p)
    return (0 + ... + [&](auto y) { return xs * y + x; }(xs));
  return -1;
}

template <class... T> int in_match(P p, T... xs) {
  return match (p) {
    case [int x, 1] or [1, int x] => (x + ... + [xs] { return xs; }());
    case _ => (0 + ... + [xs] { return xs * xs; }());
  };
}

int sum(auto... fs) { return (0 + ... + fs()); }
template <class... T> int as_arguments(P p, T... xs) {
  if (case [int x, 1] or [1, int x] = p)
    return sum([xs, x] { return xs * x; }...);
  return -1;
}

// Each element has a closure type, which the copies of the handler share.
template <class... T> int types(P p, T... xs) {
  int r = 0;
  if (case [int x, 1] or [1, int x] = p) {
    ((r = r * 10 + once([xs] { return xs; })), ...);
  }
  return r;
}

template <class... T> long statics(P p, T... xs) {
  long r = 0;
  if (case [int x, 1] or [1, int x] = p) {
    ((r = r * 100 + [&] { static int n = sizeof(xs); return n++; }()), ...);
  }
  return r;
}

template <class... T> struct List {};

// The pattern of an expansion in the pattern of another.
template <class... T, class... U> int nested(P p, List<U...>, T... xs) {
  int r = 0;
  if (case [int x, 1] or [1, int x] = p) {
    ((r = r * 10 + (sizeof(U) + (0 + ... + (once([] { return 1; }) + 0 * xs)))),
     ...);
  }
  return r;
}

int main() {
  // CHECK: 67 0
  printf("%d %d\n", one_alternative({5, 1}, 1, 2), one_alternative({1, 5}, 1, 2));
  // CHECK: 23 23 -1
  printf("%d %d %d\n", alternatives({5, 1}, 2, 3), alternatives({1, 5}, 2, 3), alternatives({2, 5}, 2, 3));
  // CHECK: 10 10 13
  printf("%d %d %d\n", in_match({5, 1}, 2, 3), in_match({1, 5}, 2, 3), in_match({2, 5}, 2, 3));
  // CHECK: 25 25
  printf("%d %d\n", as_arguments({5, 1}, 2, 3), as_arguments({1, 5}, 2, 3));
  // CHECK: 11 22 33
  printf("%d %d %d\n", types({5, 1}, 1, 2), types({1, 5}, 1, 2), types({5, 1}, 1, 2));
  // CHECK: 408 509 804
  printf("%ld %ld %ld\n", statics({5, 1}, 1, 2L), statics({1, 5}, 1, 2L), statics({1, 5}, 1L, 2));
  // CHECK: 36 58
  printf("%d %d\n", nested({5, 1}, List<char, int>(), 1, 2), nested({1, 5}, List<char, int>(), 1, 2));
}
