// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A constant of the enclosing function that an expression reads is not
// odr-used, and a lambda without a capture-default may name it. A match that
// is an operand of that expression finishes full-expressions of its own (the
// hidden subject, the bindings, the handlers) and does not decide the use of a
// variable that the rest of the expression names.

struct P { int x, y; };

void operands() {
  constexpr int k = 5;

  auto left = [](auto w) {
    return k + match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; };
  };
  auto right = [](auto w) {
    return match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; } + k;
  };
  auto both = [](auto w) {
    return k * match (w) { case int a if (a > 1) => a; case _ => 1; } + k;
  };
  auto constexpr_match = [](auto w) {
    return k + match constexpr (w) { case int a => a; };
  };
  auto nested = [](auto w) {
    return k + match (w) {
      case int a if (a > 2) => k + match (a) { case 3 => 1; case _ => 2; };
      case _ => 1;
    };
  };
  auto statement = [](auto w) {
    int r = k;
    match (w) {
      case int a if (a > 1) => { r += a + k; }
      case _ => { r += k; }
    }
    return r;
  };
  auto in_condition = [](auto w) {
    if (k > 1 && match (w, case int a))
      return k;
    return 0;
  };
  (void)left(P{1, 2});
  (void)left(3);
  (void)right(P{1, 2});
  (void)both(3);
  (void)constexpr_match(3);
  (void)nested(3);
  (void)statement(3);
  (void)in_condition(3);
}

// The same in a function template.
template <class T> int in_template(T t) {
  constexpr int k = 5;
  auto l = [](auto w) {
    return k + match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; };
  };
  return l(P{1, 2}) + l(t);
}
int use_template = in_template(3);

// A use that is an odr-use is still one: it needs a capture.
void odr_use() {
  constexpr int k = 5; // expected-note {{'k' declared here}}
  auto l = [](auto w) { // expected-note {{lambda expression begins here}} expected-note 2 {{capture 'k' by}} expected-note 2 {{default capture by}}
    return (long)&k + match (w) { case int a if (a > 1) => a; case _ => 1; }; // expected-error {{variable 'k' cannot be implicitly captured in a lambda with no capture-default specified}}
  };
  (void)l(3); // expected-note {{in instantiation of function template specialization 'odr_use()::(lambda)::operator()<int>' requested here}}
}
