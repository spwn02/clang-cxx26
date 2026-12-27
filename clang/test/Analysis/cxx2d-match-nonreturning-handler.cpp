// RUN: %clang_analyze_cc1 -std=c++2d -Wno-unused-value -analyzer-checker=core -verify %s

// P2688R6: the handler of a case of a match expression can be `not return
// expr`, that does not return (control leaves the function through the
// `return`). The block of the control flow graph that holds it has no
// successor, and the analyzer asserted that every block that is not a branch
// has one ("Blocks with no terminator should have at most 1 successor").

int potentially_returns();

int nonreturning_handler(bool value) {
  (void)match (value) -> int {
    case true => not return potentially_returns();
    case false => return 42;
  };
}

int nonreturning_handler_does_not_reach_the_rest(bool value) {
  int *np = nullptr;
  (void)match (value) -> int {
    case true => not return potentially_returns();
    case false => 1;
  };
  return *np; // expected-warning {{Dereference of null pointer}}
}

int nonreturning_handlers_stop_the_path(bool value) {
  int *np = nullptr;
  (void)match (value) -> int {
    case true => not return 0;
    case false => not return 1;
  };
  return *np; // no path reaches this statement
}

int nonreturning_handler_is_explored(bool value) {
  int *np = nullptr;
  (void)match (value) -> int {
    case true => not return *np + 1; // expected-warning {{Dereference of null pointer}}
    case false => not return 1;
  };
}
