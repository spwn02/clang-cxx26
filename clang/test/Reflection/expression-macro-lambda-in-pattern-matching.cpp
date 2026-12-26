// RUN: %clang_cc1 %s -std=c++2d -fsyntax-only -fcxx-exceptions -verify

#include "Inputs/token-sequence.h"

// An argument cannot be interpolated into the body of a lambda, wherever the
// lambda is in the expansion: the subject of a match, the subject of a test, the
// handler of an arm, the guard of an arm. The parts of a match and of a test
// are not children of their nodes, and the lambda was not found there: the
// expansion was accepted, and the code generated for the argument that the
// lambda had no capture of crashed the compiler.

struct P { int a, b; };

// The lambda is in the subject of a match.
__macro in_subject(auto&& x) {
  return ^^{ match ([] { return \(x); }()) { case int r => r; } };
}
int a = in_subject!(1);  // expected-error {{an expression argument cannot be interpolated into the body of a lambda}}

// The lambda is in the subject of a test.
__macro in_test_subject(auto&& x) {
  return ^^{ match ([] { return \(x); }(), case 1) };
}
bool b = in_test_subject!(1);  // expected-error {{an expression argument cannot be interpolated into the body of a lambda}}

// The lambda is in the handler of an arm.
__macro in_handler(auto&& x) {
  return ^^{ match (0) { case _ => [] { return \(x); }(); } };
}
int c = in_handler!(1);  // expected-error {{an expression argument cannot be interpolated into the body of a lambda}}

// The lambda is in the guard of an arm.
__macro in_guard(auto&& x) {
  return ^^{ match (0) { case int r if ([] { return \(x); }() > r) => r; case _ => 2; } };
}
int d = in_guard!(1);  // expected-error {{an expression argument cannot be interpolated into the body of a lambda}}

// The lambda holds a match that holds the argument.
__macro nested(auto&& x) {
  return ^^{ [] { return match (0) { case _ => \(x); }; }() };
}
int e = nested!(1);  // expected-error {{an expression argument cannot be interpolated into the body of a lambda}}

// An argument interpolated outside of any lambda is fine, in each part of a match.
__macro plain(auto&& x) {
  return ^^{ match (\(x)) { case int r => r + 1; } };
}
int f = plain!(1);
__macro plain_arm(auto&& x) {
  return ^^{ match (0) { case _ => \(x); } };
}
int g = plain_arm!(2);
