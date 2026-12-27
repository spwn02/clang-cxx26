// RUN: %clang_cc1 %s -std=c++2d -fsyntax-only -fcxx-exceptions -verify

#include "Inputs/token-sequence.h"

// An interpolated argument is evaluated where it is written, so a macro that
// writes it twice evaluates it twice. The arms of a match, the candidates of
// an expanded case condition and the branches of an if statement are
// alternatives of one another, and the count is that of the alternative that
// evaluates the argument the most; what runs whichever alternative runs (the
// subject, the guard of an arm that was tried before the one that is selected,
// the code after the statement) counts as it is written. The parts of a match
// were not counted at all while they were in an alternative, so a match whose
// subject and arm, or guard and arm, or two uses in an arm, evaluated an
// argument twice was accepted.

int next();
struct P { int a, b; };

// The subject and the arm: the arm that runs evaluates it after the subject.
__macro subject_and_arm(auto&& x) {
  return ^^{ match (\(x)) { case int r => r + \(x); } };
}
int a1 = subject_and_arm!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// Two uses in one arm.
__macro two_in_arm(auto&& x) {
  return ^^{ match (0) { case int r => \(x) + \(x); } };
}
int a2 = two_in_arm!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// One use in each arm: only one arm runs.
__macro one_per_arm(auto&& x) {
  return ^^{ match (0) { case 0 => \(x); case _ => \(x); } };
}
int a3 = one_per_arm!(next());

// The guard and the arm that it guards.
__macro guard_and_arm(auto&& x) {
  return ^^{ match (0) { case int r if (r > \(x)) => \(x); case _ => 0; } };
}
int a4 = guard_and_arm!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// The guard of an arm that fails, and the arm that runs after it.
__macro guard_and_later_arm(auto&& x) {
  return ^^{ match (0) { case int r if (r > \(x)) => 1; case _ => \(x); } };
}
int a5 = guard_and_later_arm!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// The guards of two arms, and no use in a handler: each path evaluates one or
// two guards, and the second path evaluates both.
__macro two_guards(auto&& x) {
  return ^^{ match (0) { case int r if (r > \(x)) => 1; case int r if (r < \(x)) => 2; case _ => 3; } };
}
int a6 = two_guards!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// A use in the handler of each arm, and none in a guard: the handlers of the
// arms that precede the arm that runs are not run.
__macro handlers_only(auto&& x) {
  return ^^{ match (0) { case 0 => \(x) + 1; case 1 => \(x) + 2; case _ => \(x) + 3; } };
}
int a7 = handlers_only!(next());

// A test, and its subject with the rest of the expression.
__macro test_and_rest(auto&& x) {
  return ^^{ match (\(x), case 0) && \(x) };
}
bool a8 = test_and_rest!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// The handler of a case condition and the statements after it.
__macro handler_and_after(auto&& x) {
  return ^^{ do { int r = 0; if (case [0, int v] or [int v, 0] = P{1, 0}) { r = \(x); } r += \(x); do_return r; } };
}
int a9 = handler_and_after!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// The handler of an or-pattern that is written twice.
__macro handler_twice(auto&& x) {
  return ^^{ do { int r = 0; if (case [0, int v] or [int v, 0] = P{1, 0}) { r = \(x) + \(x); } do_return r; } };
}
int a10 = handler_twice!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// The handler and the else branch of a case condition: alternatives.
__macro handler_and_else(auto&& x) {
  return ^^{ do { int r = 0; if (case [0, int v] or [int v, 0] = P{1, 0}) { r = \(x); } else { r += \(x); } do_return r; } };
}
int a11 = handler_and_else!(next());

// The branches of an if statement are alternatives of one another too, and
// what is before and after the statement counts.
__macro branches(auto&& x) {
  return ^^{ do { int r = 0; if (r == 0) { r = \(x); } else { r = \(x); } do_return r; } };
}
int a12 = branches!(next());
__macro branch_and_after(auto&& x) {
  return ^^{ do { int r = 0; if (r == 0) { r = \(x); } r += \(x); do_return r; } };
}
int a13 = branch_and_after!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}
__macro condition_and_branch(auto&& x) {
  return ^^{ do { int r = 0; if (\(x) == 0) { r = \(x); } do_return r; } };
}
int a14 = condition_and_branch!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}

// The handler of a case condition with one candidate is counted once: not as
// the written handler and again as the one of the candidate.
__macro single_handler(auto&& x) {
  return ^^{ do { int r = 0; if (case [0, int v] = P{0, 1}) { r = \(x); } do_return r; } };
}
int a15 = single_handler!(next());
__macro single_handler_and_else(auto&& x) {
  return ^^{ do { int r = 0; if (case [0, int v] = P{0, 1}) { r = \(x); } else { r += \(x); } do_return r; } };
}
int a16 = single_handler_and_else!(next());
__macro single_handler_twice(auto&& x) {
  return ^^{ do { int r = 0; if (case [0, int v] = P{0, 1}) { r = \(x) + \(x); } do_return r; } };
}
int a17 = single_handler_twice!(next());  // expected-error {{expansion of expression macro would evaluate this argument more than once}}
