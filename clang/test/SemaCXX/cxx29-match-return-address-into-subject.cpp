// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The address (or reference) that a handler returns into the subject of a
// match: the variable that holds the subject has no name, and the warning said
// "local variable ''" and, when the pattern bound a reference to part of it,
// had no location either. It tells the temporary that the subject is, where
// the subject is.
struct Q { int a, b; };

const int *named(int *) { return nullptr; }

// A variable of the pattern that is its own object has a name.
const int *copy() {
  return match (Q{1, 2}) -> const int * {
    case [int a, int b] => &b; // expected-warning {{address of stack memory associated with local variable 'b' returned}}
  };
}

const int *reference_into_subject() {
  return match (Q{1, 2}) -> const int * { // expected-warning {{returning address of local temporary object}}
    case [auto &&a, auto &&b] => &b; // expected-note {{binding reference variable here}}
  };
}

const int *const_reference_into_subject() {
  return match (Q{1, 2}) -> const int * { // expected-warning {{returning address of local temporary object}}
    case [const auto &a, const auto &b] => &b; // expected-note {{binding reference variable here}}
  };
}

const int &returned_reference() {
  return match (Q{1, 2}) -> const int & { // expected-warning {{returning reference to local temporary object}}
    case [auto &&a, auto &&b] => b; // expected-note {{binding reference variable here}}
  };
}

// The subject that is a parameter: the address is into the caller's object,
// not what the function returns the address of... it is the parameter's.
const int *parameter(Q q) {
  return match (q) -> const int * {
    case [auto &&a, auto &&b] => &b; // expected-note {{binding reference variable here}}
  };
} // expected-warning@-3 {{address of stack memory associated with parameter 'q' returned}}
