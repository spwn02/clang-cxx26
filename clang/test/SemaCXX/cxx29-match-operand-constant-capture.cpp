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

// ---- an immediate function context and a constant evaluated operand -----------

// A consteval lambda, an `if consteval` branch and a constant expression are
// constant evaluated contexts: the constant is read there too, and the match
// does not decide its use before the rest of the expression is known.

consteval int five() { return 5; }

void immediate_contexts() {
  constexpr int k = 5;

  constexpr auto in_consteval = [](auto w) consteval {
    return k + match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; };
  };
  constexpr auto consteval_right = [](auto w) consteval {
    return match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; } + k;
  };
  constexpr auto consteval_guard = [](auto w) consteval {
    return k * match (w) { case int a if (a > 1) => a; case _ => 1; } + k;
  };
  constexpr auto in_if_consteval = [](auto w) {
    if consteval {
      return k + match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; };
    } else {
      return 0;
    }
  };
  constexpr auto in_if_not_consteval = [](auto w) {
    if !consteval {
      return 0;
    } else {
      return k + match (w) { case [auto &&a, auto &&b] => a + b; case _ => 1; };
    }
  };
  constexpr auto nested_consteval = [](auto w) consteval {
    return k + match (w) {
      case int a if (a > 2) => k + match (a) { case 3 => 1; case _ => 2; };
      case _ => 1;
    };
  };
  constexpr auto with_immediate_call = [](auto w) consteval {
    return k + match (w) { case int a => a + five(); };
  };
  static_assert(in_consteval(P{1, 2}) == 8);
  static_assert(in_consteval(3) == 6);
  static_assert(consteval_right(P{1, 2}) == 8);
  static_assert(consteval_guard(3) == 20);
  static_assert(in_if_consteval(P{1, 2}) == 8);
  static_assert(in_if_not_consteval(P{1, 2}) == 8);
  static_assert(nested_consteval(3) == 11);
  static_assert(with_immediate_call(1) == 11);
}

// A constant evaluated operand of a generic lambda.
void constant_contexts() {
  constexpr int k = 5;
  auto in_static_assert = [](auto w) {
    static_assert(k + match (sizeof(w)) { case 4 => 1; case _ => 2; } == 6);
    return 0;
  };
  auto in_array_bound = [](auto w) {
    char buffer[k + match (sizeof(w)) { case 4 => 1; case _ => 2; }];
    return sizeof(buffer);
  };
  auto in_template_argument = [](auto w) {
    return __is_same(char[k + match (sizeof(w)) { case 4 => 1; case _ => 2; }], char[6]);
  };
  auto in_noexcept = [](auto w) noexcept(k + match (sizeof(w)) { case 4 => 1; case _ => 2; } == 6) { return 0; };
  (void)in_static_assert(1);
  (void)in_array_bound(1);
  (void)in_template_argument(1);
  (void)in_noexcept(1);
}

// A use that is an odr-use is still one.
void odr_use_in_if_consteval() {
  constexpr int k = 5; // expected-note {{'k' declared here}}
  auto l = [](auto w) { // expected-note {{lambda expression begins here}} expected-note 2 {{capture 'k' by}} expected-note 2 {{default capture by}}
    if consteval {
      return (long)&k + match (w) { case int a if (a > 1) => a; case _ => 1; }; // expected-error {{variable 'k' cannot be implicitly captured in a lambda with no capture-default specified}}
    } else {
      return 0L;
    }
  };
  (void)l(3); // expected-note {{in instantiation of function template specialization 'odr_use_in_if_consteval()::(lambda)::operator()<int>' requested here}}
}
