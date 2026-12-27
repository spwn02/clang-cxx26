// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// What is wrong with a `if constexpr (case ...)` is wrong once, where it is
// written: the condition was checked by the transformation of the case
// condition that makes it a condition, and checked again as the condition of
// the statement it is the chain of, and a `template for` makes a copy of the
// body for each element of the list, which told the same error each time.

// The subject is the parameter of a generic lambda: the instantiation of the
// call operator tells it, once.
constexpr int in_generic_lambda(int v) {
  auto l = [](auto w) { // expected-note {{declared here}}
    if constexpr (case 4 = w) // expected-error {{constexpr if condition is not a constant expression}} \
                              // expected-note {{function parameter 'w' with unknown value cannot be used in a constant expression}}
      return 1;
    else
      return 2;
  };
  return l(v); // expected-note {{in instantiation of function template specialization 'in_generic_lambda(int)::(lambda)::operator()<int>' requested here}}
}

// The body of a `template for` is copied for each of its two elements.
template <class T> int in_expansion(T v) { // expected-note {{declared here}}
  int s = 0;
  template for (auto x : {1, 2}) { // expected-note {{in instantiation of expansion statement requested here}}
    if constexpr (case 4 = v) // expected-error {{constexpr if condition is not a constant expression}} \
                              // expected-note {{function parameter 'v' with unknown value cannot be used in a constant expression}}
      s += x;
    else
      s += 2;
  }
  return s;
}
int use_in_expansion(int v) { return in_expansion(v); } // expected-note {{in instantiation of function template specialization 'in_expansion<int>' requested here}}

// A condition that is not a constant because of the element is the same text
// for each of them, and is told once as well (the list does not depend on the
// template, the body is copied where the template is defined).
template <class T> int element_condition(T) {
  int s = 0;
  template for (auto x : {1, 2}) { // expected-note {{in instantiation of expansion statement requested here}} \
                                   // expected-note {{declared here}}
    if constexpr (x == 1) // expected-error {{constexpr if condition is not a constant expression}} \
                          // expected-note {{read of non-const variable 'x' is not allowed in a constant expression}}
      s += 1;
  }
  return s;
}
int use_element_condition() { return element_condition(0); }

// The arm of a `match constexpr` that has an or-pattern is tested once for each
// alternative of the pattern (each is a candidate that the arm is transformed
// for), and a candidate that is not valid does not stop the others from telling
// what they get wrong. What is wrong with the condition of the arm is the same
// for all of them: told once, as `if constexpr (case ...)` tells it. The
// subject is not a constant, so no arm can be selected.
struct Pair { int a, b; };
constexpr int two_alternatives(Pair w) { // expected-note {{declared here}}
  return match constexpr (w) { // expected-error {{constexpr if condition is not a constant expression}}
    case [0, int a] or [int a, 0] => a; // expected-note {{function parameter 'w' with unknown value cannot be used in a constant expression}}
    case _ => -1;
  };
}
constexpr int three_alternatives(Pair w) { // expected-note {{declared here}}
  return match constexpr (w) { // expected-error {{constexpr if condition is not a constant expression}}
    case [0, int a] or [int a, 0] or [1, int a] => a; // expected-note {{function parameter 'w' with unknown value cannot be used in a constant expression}}
    case _ => -1;
  };
}
// The arm that is not valid is the first one, and the arms after it are not
// tested (as before): one error for the match.
constexpr int two_arms(Pair w) { // expected-note {{declared here}}
  return match constexpr (w) { // expected-error {{constexpr if condition is not a constant expression}}
    case [0, int a] or [int a, 0] => a; // expected-note {{function parameter 'w' with unknown value cannot be used in a constant expression}}
    case [1, int a] or [int a, 1] => a;
    case _ => -1;
  };
}
