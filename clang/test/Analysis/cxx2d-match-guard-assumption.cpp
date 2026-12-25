// RUN: %clang_analyze_cc1 -std=c++2d -analyzer-checker=core,deadcode -verify %s

// The guard of a case ('case P if (cond)') is a branch of the path-sensitive
// engine: the arm is taken on the paths where the condition holds, and the
// next case on the paths where it does not. Before, both were taken without
// the condition, so what the guard excludes was explored and reported.

struct Pair { int a; int b; };
struct Link { int *ptr; int tag; };

int guard_excludes_zero(Pair v) {
  return match (v) {
    case [int a, int b] if (b != 0) => a / b; // no warning: b is not zero here
    case _ => 0;
  };
}

int guard_excludes_zero_scalar(int d) {
  return match (d) {
    case int x if (x != 0) => 10 / x; // no warning
    case _ => 0;
  };
}

int guard_excludes_null(Link v) {
  return match (v) {
    case [int *ptr, int] if (ptr != nullptr) => *ptr; // no warning
    case _ => 0;
  };
}

int guard_without_pattern_variable(int *p) {
  return match (p) {
    case _ if (p != nullptr) => *p; // no warning
    case _ => 0;
  };
}

int guard_with_and(int *p) {
  return match (p) {
    case _ if (p != nullptr && *p > 0) => *p; // no warning
    case _ => 0;
  };
}

int guard_with_or(int *p) {
  return match (p) {
    case _ if (p == nullptr || *p == 0) => 0; // no warning
    case _ => *p; // no warning
  };
}

// The cases after a guard see that it did not hold.
int next_case_sees_guard_false(int *p) {
  return match (p) {
    case _ if (p != nullptr) => 0;
    case _ => *p; // expected-warning {{Dereference of null pointer}}
  };
}

// Negative controls: a real defect in an arm whose guard allows it still
// warns.
int guard_allows_zero(Pair v) {
  return match (v) {
    case [int a, int b] if (b == 0) => a / b; // expected-warning {{Division by zero}}
    case _ => 0;
  };
}

int guard_allows_null(int *p) {
  return match (p) {
    case _ if (p == nullptr) => *p; // expected-warning {{Dereference of null pointer}}
    case _ => 0;
  };
}

int guard_on_other_variable(int *p, int flag) {
  return match (flag) {
    case int f if (f > 0) => *p + 1; // no warning: p is unknown
    case _ => 0;
  };
}

// The guards of a statement match and of a match with several arms.
void statement_match(int *p, int &out) {
  match (p) {
    case _ if (p != nullptr) => { out = *p; } // no warning
    case _ => { out = 0; }
  }
}

int second_guard_after_first(int d) {
  return match (d) {
    case int x if (x == 0) => 0;
    case int x if (x != 0) => 10 / x; // no warning
    case _ => 1;
  };
}
