// RUN: %clang_cc1 -std=c++29 -fsyntax-only -Wall -Wno-unused-variable -verify %s

// The copies of the handler of a case condition are one statement. What is
// diagnosed of one copy is not a diagnostic of the code that was written:
// the capture of a lambda that uses it is used (the lambda that is in the scope
// of a name that an alternative declares with a placeholder is not checked for
// the uses of its captures until it is copied for a candidate), and the label
// whose address a copy takes is a target of the jump of that copy only.

struct A { int a, b; };

int init_capture_of_a_placeholder(A s) {
  if (case [auto a, 2] or [3, auto a] = s)
    return [c = a] { return c; }();
  return -1;
}

int init_capture_by_reference_of_a_placeholder(A s) {
  if (case [auto a, 2] or [3, auto a] = s)
    return [&c = a] { return c; }();
  return -1;
}

// A capture that is not used is told, once.
int unused_capture_of_a_placeholder(A s) {
  if (case [auto a, 2] or [3, auto a] = s)
    return [c = a] { return 1; }(); // expected-warning {{lambda capture 'c' is not used}}
  return -1;
}

int computed_goto(A p) {
  if (case [0, int v] or [int v, 0] = p) {
    void *targets[] = {&&first, &&second};
    goto *targets[v & 1];
  first:
    return 10;
  second:
    return 20;
  }
  return 0;
}

int computed_goto_in_a_loop(A p) {
  while (case [0, int v] or [int v, 0] = p) {
    void *targets[] = {&&first, &&second};
    goto *targets[v & 1];
  first:
    return 10;
  second:
    return 20;
  }
  return 0;
}

// A jump into a scope that has a variable is still wrong, in the copy.
int computed_goto_into_a_scope(A p) {
  if (case [0, int v] or [int v, 0] = p) {
    void *target = &&inside;
    goto *target; // expected-error {{cannot jump from this indirect goto statement to one of its possible targets}}
    {
      int x = v; // expected-note {{jump bypasses variable initialization}}
    inside: // expected-note {{possible target of indirect goto statement}}
      return x;
    }
  }
  return 0;
}
