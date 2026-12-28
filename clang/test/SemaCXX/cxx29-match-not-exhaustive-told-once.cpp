// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The match whose subject and patterns do not depend on the template that
// holds it is checked for coverage where it is written, and the instantiation
// of the template does not tell what that told once more: "match expression
// is not exhaustive" was reported where the lambda or the function template is
// written and again by its instantiation (3 times for a generic lambda in a
// function template). A subject that depends on the template is checked by the
// instantiation, for each specialization.
int generic_lambda() {
  auto l = [](auto) {
    return match (4) -> int { // expected-error {{match expression is not exhaustive; example of a missing case: 0}}
      case 4 => 1;
    };
  };
  return l(1);
}

template <class T> int function_template(T) {
  return match (4) -> int { // expected-error {{match expression is not exhaustive; example of a missing case: 0}}
    case 4 => 1;
  };
}
int use_function_template = function_template(1);

template <class T> int lambda_in_function_template() {
  auto l = [](auto) {
    return match (4) -> int { // expected-error {{match expression is not exhaustive; example of a missing case: 0}}
      case 4 => 1;
    };
  };
  return l(1);
}
int use_lambda_in_function_template = lambda_in_function_template<int>();

// The subject depends on the template: each specialization is checked.
template <class T> int dependent_subject(T t) {
  return match (t) -> int { // expected-error {{match expression is not exhaustive; example of a missing case: 0}}
    case 4 => 1;
  };
}
int use_dependent_subject = dependent_subject(1); // expected-note {{in instantiation of function template specialization 'dependent_subject<int>' requested here}}
