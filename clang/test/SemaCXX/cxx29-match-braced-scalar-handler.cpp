// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A handler that is a braced-init-list initializes the result of the match, as
// the operand of a return statement does the result of a function: braces
// around a scalar result are as suspicious there as they are here.

struct Pt { int x, y; };

int scalar() {
  return match (3) -> int { case _ => {1}; }; // expected-warning {{braces around scalar initializer}}
}

long in_declaration() {
  long l = match (3) -> long {
    case 3 => {4}; // expected-warning {{braces around scalar initializer}}
    case _ => {5}; // expected-warning {{braces around scalar initializer}}
  };
  return l;
}

Pt aggregate() {
  return match (3) -> Pt { case 3 => {1, 2}; case _ => {}; };
}

int plain_expression() {
  return match (3) -> int { case _ => 1; };
}

// A template is not warned about at its instantiation.
template <class T> T in_template() {
  return match (3) -> T { case _ => {1}; };
}
int use_in_template = in_template<int>();
