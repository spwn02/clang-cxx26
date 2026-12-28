// RUN: %check_clang_tidy -std=c++29 %s bugprone-unchecked-optional-access %t -- -- -I %S/Inputs/unchecked-optional-access

// The object that a do-expression (P2806) or a match (P2688) is, is initialized
// by the operands of the `do_return` statements and by the handlers.

#include "absl/types/optional.h"

struct P { int a, b; };
struct Q { P p; absl::optional<int> o; };
bool cnd();
void sink(int);

void in_expansion_do(P p) {
  template for (auto e : p) {
    P q = do -> P { do_return P{e, 2}; };
    sink(q.a);
  }
}

void in_expansion_match(P p) {
  template for (auto e : p) {
    P q = match (e) -> P { case 0 => P{1, 2}; case _ => p; };
    sink(q.a);
  }
}

int do_result(const absl::optional<int> &o, P p) {
  P q = do -> P {
    if (cnd())
      do_return P{1, 2};
    P inner = do -> P { do_return cnd() ? P{3, 4} : P{5, 6}; };
    do_return inner;
  };
  if (o)
    return *o + q.a;
  return *o;
  // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value
}

int match_result(const absl::optional<int> &o, P p) {
  P q = match (p) -> P {
    case [0, _] => P{1, 2};
    case [int x, 1] or [1, int x] => P{x, x};
    case _ => !return *o;
    // CHECK-MESSAGES: :[[@LINE-1]]:24: warning: unchecked access to optional value
  };
  return o ? *o + q.a : 0;
}

int nested_objects(const absl::optional<int> &o, int i) {
  Q q{do { do_return P{i, i}; }, match (i) { case 0 => o; case _ => absl::optional<int>(); }};
  P r = P{match (i) { case 0 => 1; case _ => 2; }, do { P z{1, 2}; do_return z.b; }};
  return *o + q.p.a + r.b;
  // CHECK-MESSAGES: :[[@LINE-1]]:11: warning: unchecked access to optional value
}

P returned(const absl::optional<int> &o, int i) {
  sink(*o);
  // CHECK-MESSAGES: :[[@LINE-1]]:9: warning: unchecked access to optional value
  if (i)
    return do { do_return P{i, 1}; };
  return match (i) { case 1 => P{1, 1}; case _ => P{2, 2}; };
}
