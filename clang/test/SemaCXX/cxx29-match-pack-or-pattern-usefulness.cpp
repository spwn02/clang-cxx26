// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// An arm whose or-pattern has an alternative with a pack (`[0, auto&&... r] or
// [auto&&... r, 2]`) is the union of its alternatives: each alternative is
// expanded for the subject, and the arm covers what they cover. The
// alternative that is not the one that was taken for a candidate was never
// analyzed for it, and its pack stayed as it was written: the arm was taken
// for one that depends on an instantiation, and neither it nor the arms after
// it were checked for exhaustiveness or for redundancy. A match that is not
// exhaustive was accepted, and ran into the end of the match at run time.

struct Agg3 { int a, b, c; };
struct Agg1 { int a; };

// Not exhaustive: nothing covers [1, 0, 1], [1, 0, 0] and [1].
int n1(Agg3 w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 0] => 1; }; } // expected-error {{match expression is not exhaustive; example of a missing case: [1, 0, 1]}}
int n2(Agg3 w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; }; } // expected-error {{match expression is not exhaustive; example of a missing case: [1, 0, 0]}}
int n3(Agg1 w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; }; } // expected-error {{match expression is not exhaustive; example of a missing case: [1]}}

// Exhaustive.
int e1(Agg3 w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; case _ => 3; }; }
int e2(Agg3 w) { return match (w) { case [0, auto&&... r] or [_, auto&&... r] => 1; }; }
int e3(Agg3 w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; case [auto&&... r] => 2; }; }
int e4(Agg1 w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; case [1, auto&&... r] => 2; case [auto&&... r] => 3; }; }
int e5(Agg3 w) { return match (w) { case [0, auto&&... r] or [1, auto&&... r] => 1; case [auto&&... r] => 2; }; }

// Redundant after an arm that covers everything.
int r1(Agg3 w) { return match (w) { case [auto&&... r] => 1; case [0, auto&&... r] or [auto&&... r, 2] => 2; }; } // expected-error {{match case is redundant}}
int r2(Agg3 w) {
  return match (w) {
    case [auto&&... r] => 1;
    case [0, auto&&... r] or [auto&&... r, 2] => 2; // expected-error {{match case is redundant}}
    case _ => 3; // expected-error {{match case is redundant}}
  };
}

// Redundant because an arm before it covers all its alternatives.
int r3(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] => 1;
    case [0, auto&&... r] or [0, 1, auto&&... r] => 2; // expected-error {{match case is redundant}}
    case _ => 3;
  };
}

// An arm that the or-arm before it covers is redundant, one that it does not
// cover is not.
int r4(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 2] => 1;
    case [0, 1, 2] => 2; // expected-error {{match case is redundant}}
    case _ => 3;
  };
}
int u1(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 2] => 1;
    case [1, 1, 1] => 2;
    case _ => 3;
  };
}

// An alternative that covers nothing that the alternative before it does not
// cover.
int a1(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] or [0, 1, auto&&... r] => 1; // expected-error {{or-pattern alternative is redundant}}
    case _ => 3;
  };
}
int a2(Agg3 w) {
  return match (w) {
    case [0, auto&&... r] or [auto&&... r, 5] => 1;
    case [0, auto&&... r] => 2; // expected-error {{match case is redundant}}
    case _ => 3;
  };
}

// The same match where the subject is not known until the instantiation (a
// function template, a generic lambda) is checked for the type it has then.
template <class T> int tk(T w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; case _ => 3; }; }
template <class T> int tn(T w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; }; } // expected-error {{match expression is not exhaustive; example of a missing case: [1, 0, 0]}}
auto gl = [](auto w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; case _ => 3; }; };
auto gn = [](auto w) { return match (w) { case [0, auto&&... r] or [auto&&... r, 2] => 1; }; }; // expected-error {{match expression is not exhaustive; example of a missing case: [1, 0, 0]}}

int use() {
  return tk(Agg3{}) + tk(Agg1{}) + gl(Agg3{}) + gl(Agg1{}) +
         tn(Agg3{}) + // expected-note {{in instantiation of function template specialization 'tn<Agg3>' requested here}}
         gn(Agg3{});  // expected-note {{in instantiation of function template specialization '(lambda)::operator()<Agg3>' requested here}}
}
