// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The code of an expansion statement, and the code that follows a case
// condition or an arm of a match with alternatives, is copied for each
// candidate. What a copy gets wrong is not always what the other copies get
// wrong (the type of the variable differs), and each copy tells its own: the
// transformation stopped at the first copy that was invalid, and the errors
// of the others were not told until that one was fixed.

void expansion_statement() {
  template for (auto x : {1, 2.0}) { // expected-note 2 {{in instantiation of expansion statement requested here}}
    x.foo(); // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
  }
}

template <class T> void in_template(T) {
  template for (auto x : {1, 2.0}) { // expected-note 2 {{in instantiation of expansion statement requested here}}
    x.foo(); // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
  }
}
void use_in_template() { in_template(0); }

struct P { int a; double b; };

// The first alternative binds an int, the second a double.
void if_statement(P p) {
  if (case [auto a, 2.0] or [3, auto a] = p) {
    a.foo(); // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
  }
}

void while_statement(P p) {
  while (case [auto a, 2.0] or [3, auto a] = p) {
    a.foo(); // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
    break;
  }
}

void for_statement(P p) {
  for (; case [auto a, 2.0] or [3, auto a] = p;) {
    a.foo(); // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
    break;
  }
}

// The rest of the condition is the code of each candidate too.
void rest_of_condition(P p) {
  if (case [auto a, 2.0] or [3, auto a] = p && a.foo()) { // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
  }
}

void match_arm(P p) {
  match (p) {
    case [auto a, 2.0] or [3, auto a] => {
      a.foo(); // expected-error {{member reference base type 'int' is not a structure or union}} expected-error {{member reference base type 'double' is not a structure or union}}
    }
    case _ => {}
  };
}

// A copy that is valid is not blamed for another one.
void valid_copies(P p) {
  template for (auto x : {1, 2, 3}) {
    int y = x;
    (void)y;
  }
  if (case [auto a, 2.0] or [3, auto a] = p) {
    (void)a;
  }
}
