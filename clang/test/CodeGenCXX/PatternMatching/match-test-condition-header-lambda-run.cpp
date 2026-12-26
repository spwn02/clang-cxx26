// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// P2688R6 [stmt.pre]: a case condition with an or-pattern is expanded into a
// condition for each candidate, and the statements that are written in the
// condition (the subject, the terms that follow the pattern, the increment of
// a for statement) are transformed for every one of them. A lambda in them,
// that holds a case condition of its own, is such a statement: the condition in
// the lambda is expanded where it is written, and the expansion of the
// enclosing condition transforms the lambda (with the condition expanded) again.
// Each function is run at -O0 and at -O2 with arguments that tell the
// alternatives apart; the values are computed by hand:
//   [0, int v] or [int v, 0]  : a == 0 gives v = b, otherwise b == 0 gives v = a
//   [1, int w] or [int w, 1]  : a == 1 gives w = b, otherwise b == 1 gives w = a
//   [3, int z] or [int z, 3]  : a == 3 gives z = b, otherwise b == 3 gives z = a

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

// A lambda that reads a binding of the pattern, in the term that follows it.
static int capture(P p) {
  if (case [0, int v] or [int v, 0] = p and [&] { return v > 0; }())
    return 10 + v;
  return -1;
}

// The same, in a while and in a for statement: the lambda is part of the
// condition that is evaluated again for every iteration.
static int capture_while(P p) {
  int n = 0, s = 0;
  while (case [0, int v] or [int v, 0] = p and [&] { return v > 0 && n++ < 3; }())
    s += v;
  return s * 100 + n;
}

static int capture_for(P p) {
  int s = 0, i = 0;
  for (i = 0; case [0, int v] or [int v, 0] = p and [&] { return v + i < 20; }(); i += v)
    s += i;
  return s * 100 + i;
}

// The lambda holds a case condition of its own.
static int continuation(P p, P q) {
  int r = 0;
  if (case [0, int v] or [int v, 0] = p and
      (r = [&] {
         if (case [1, int w] or [int w, 1] = q) {
           return w;
         }
         return v;
       }()) > 0)
    return r;
  return -1;
}

// The lambda is in the increment of a for statement.
static int increment(P p, P q) {
  int n = 0, s = 0;
  for (int i = 0; case [0, int v] or [int v, 0] = p;
       i += [&] {
         if (case [1, int w] or [int w, 1] = q)
           return w;
         return 1;
       }()) {
    s += i + v;
    if (++n >= 3)
      break;
  }
  return n * 1000 + s;
}

// The lambda is in the subject.
static int subject(P q) {
  if (case [1, int v] or [int v, 1] = [&] {
        if (case [3, int z] or [int z, 3] = q)
          return P{z, 1};
        return P{9, 9};
      }())
    return v;
  return -2;
}

static int subject_while(P q) {
  int n = 0;
  while (case [1, int v] or [int v, 1] = [&] {
           if (case [3, int z] or [int z, 3] = q)
             return P{z, 1};
           return P{9, 9};
         }()) {
    if (++n > 2)
      break;
  }
  return n;
}

static int subject_for(P q) {
  int n = 0;
  for (; case [1, int v] or [int v, 1] = [&] {
           if (case [3, int z] or [int z, 3] = q)
             return P{z, 1};
           return P{9, 9};
         }();) {
    if (++n > 2)
      break;
  }
  return n;
}

// The lambda is a term before the pattern.
static int before(P p, P q) {
  if ([&] {
        if (case [1, int w] or [int w, 1] = q)
          return true;
        return false;
      }() and
      case [0, int v] or [int v, 0] = p)
    return v;
  return -1;
}

// The subject is a statement expression.
static int stmt_expr(P q) {
  if (case [1, int v] or [int v, 1] = ({
        P r{9, 9};
        if (case [3, int z] or [int z, 3] = q)
          r = P{z, 1};
        r;
      }))
    return v;
  return -2;
}

// The subject of a match is a lambda that holds a case condition.
static int match_subject(P q) {
  return match ([&] {
    if (case [3, int z] or [int z, 3] = q)
      return P{z, 1};
    return P{9, 9};
  }()) {
    case [1, int v] or [int v, 1] => v;
    case _ => -2;
  };
}

// The lambda holds a match.
static int match_in_lambda(P p, P q) {
  if (case [1, int v] or [int v, 1] = p and [&] {
        return match (q) {
          case [3, int z] or [int z, 3] => z;
          case _ => 9;
        };
      }() > 0)
    return v;
  return -2;
}

// A match in the handler of a case condition that is expanded: the subject of
// the match is a lambda that holds a case condition.
static int match_subject_in_handler(P p, P q) {
  int acc = 0;
  if (case [0, int k] or [int k, 0] = p) {
    acc += match ([&] {
      if (case [3, int z] or [int z, 3] = q)
        return P{z, k};
      return P{9, 9};
    }()) {
      case [int a, 9] or [9, int a] => a + 100;
      case [int a, int b] => a + b + 1000;
    };
  }
  return acc;
}

int main() {
  CHECK(capture(ld({0, 5})), 15);
  CHECK(capture(ld({7, 0})), 17);
  CHECK(capture(ld({3, 4})), -1);
  CHECK(capture(ld({0, -2})), -1);

  // The lambda holds n++ < 3: the body runs three times, and n is 4 at the end.
  CHECK(capture_while(ld({0, 5})), 1504);
  CHECK(capture_while(ld({7, 0})), 2104);
  CHECK(capture_while(ld({1, 1})), 0);
  CHECK(capture_while(ld({0, -2})), 0);

  // v + i < 20 with i += v: v = 5 runs for i = 0, 5, 10 (s = 15, i = 15 at the
  // end), v = 6 for i = 0, 6, 12 (s = 18, i = 18).
  CHECK(capture_for(ld({0, 5})), 1515);
  CHECK(capture_for(ld({6, 0})), 1818);
  CHECK(capture_for(ld({1, 1})), 0);

  // The lambda gives w when q has a 1, and v otherwise.
  CHECK(continuation(ld({0, 5}), ld({1, 9})), 9);
  CHECK(continuation(ld({0, 5}), ld({4, 1})), 4);
  CHECK(continuation(ld({0, 5}), ld({7, 7})), 5);
  CHECK(continuation(ld({6, 0}), ld({1, 2})), 2);
  CHECK(continuation(ld({0, -3}), ld({7, 7})), -1);
  CHECK(continuation(ld({1, 1}), ld({1, 2})), -1);

  // i grows by w (or by 1) after each pass, three passes; s adds i + v.
  //   p = {0, 5}, q = {1, 2}: v = 5, w = 2: i = 0, 2, 4: 5 + 7 + 9 = 21
  //   p = {0, 5}, q = {9, 9}: v = 5, step 1: i = 0, 1, 2: 5 + 6 + 7 = 18
  //   p = {0, 5}, q = {4, 1}: v = 5, w = 4: i = 0, 4, 8: 5 + 9 + 13 = 27
  //   p = {7, 0}, q = {9, 9}: v = 7, step 1: i = 0, 1, 2: 7 + 8 + 9 = 24
  CHECK(increment(ld({0, 5}), ld({1, 2})), 3021);
  CHECK(increment(ld({0, 5}), ld({9, 9})), 3018);
  CHECK(increment(ld({0, 5}), ld({4, 1})), 3027);
  CHECK(increment(ld({7, 0}), ld({9, 9})), 3024);
  CHECK(increment(ld({3, 3}), ld({9, 9})), 0);

  // The subject is {z, 1} for the z of q, and {9, 9} when q has no 3.
  CHECK(subject(ld({3, 5})), 5);
  CHECK(subject(ld({6, 3})), 6);
  CHECK(subject(ld({0, 0})), -2);
  CHECK(subject_while(ld({3, 5})), 3);
  CHECK(subject_while(ld({0, 0})), 0);
  CHECK(subject_for(ld({3, 5})), 3);
  CHECK(subject_for(ld({0, 0})), 0);

  CHECK(before(ld({0, 8}), ld({1, 0})), 8);
  CHECK(before(ld({6, 0}), ld({4, 1})), 6);
  CHECK(before(ld({6, 0}), ld({4, 4})), -1);
  CHECK(before(ld({5, 5}), ld({1, 1})), -1);

  CHECK(stmt_expr(ld({3, 5})), 5);
  CHECK(stmt_expr(ld({8, 3})), 8);
  CHECK(stmt_expr(ld({0, 0})), -2);

  CHECK(match_subject(ld({3, 5})), 5);
  CHECK(match_subject(ld({0, 0})), -2);

  // The match gives z when q has a 3 and 9 otherwise, both above 0.
  CHECK(match_in_lambda(ld({1, 4}), ld({3, 7})), 4);
  CHECK(match_in_lambda(ld({4, 1}), ld({0, 0})), 4);
  CHECK(match_in_lambda(ld({2, 2}), ld({3, 7})), -2);

  // k is 5 and z is 4: the subject is {4, 5}, and the second arm gives 4 + 5.
  CHECK(match_subject_in_handler(ld({0, 5}), ld({3, 4})), 1009);
  // k is 7 and z is 4 (from the second alternative): {4, 7}.
  CHECK(match_subject_in_handler(ld({7, 0}), ld({4, 3})), 1011);
  // No 3 in q: the subject is {9, 9}, and the first arm gives 9 + 100.
  CHECK(match_subject_in_handler(ld({0, 0}), ld({0, 0})), 109);
  CHECK(match_subject_in_handler(ld({5, 5}), ld({3, 4})), 0);

  if (Failures) {
    printf("%d failures\n", Failures);
    return 1;
  }
  return 0;
}
