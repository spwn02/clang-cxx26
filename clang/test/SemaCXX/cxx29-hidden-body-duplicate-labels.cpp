// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A 'goto' to a label that is defined more than once in the function is
// ill-formed (P3568R4), known when the function ends. A body that is not in a
// function (a do-expression, a match expression at namespace scope, in a
// default argument, in a variable template) is one function as well: its
// function scope is finished after the scope of its labels, as that of a
// function body is.

int rt(int);

// At namespace scope.
int a = do {
  goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
  L: do_return 1; // expected-note {{label 'L' is defined here}}
  L: do_return 2; // expected-note {{label 'L' is defined here}}
};
int b = do {
  int t = rt(1);
  goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
  L: do_return do { // expected-note {{label 'L' is defined here}}
    int u = t;
    goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
    L: do_return u + 10; // expected-note {{label 'L' is defined here}}
  };
};

// In a match.
int c = match (rt(1)) -> int {
  case int q => do {
    goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
    L: do_return q; // expected-note {{label 'L' is defined here}}
    L: do_return q + 1; // expected-note {{label 'L' is defined here}}
  };
};

// In a default argument.
int f(int d = do {
  goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
  L: do_return 1; // expected-note {{label 'L' is defined here}}
  L: do_return 2; // expected-note {{label 'L' is defined here}}
}) { return d; }
int g(int d = match (rt(1)) -> int {
  case int q => do {
    goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
    L: do_return q; // expected-note {{label 'L' is defined here}}
    L: do_return q + 1; // expected-note {{label 'L' is defined here}}
  };
}) { return d; }

// In a variable template.
template <class T> T v = do {
  goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
  L: do_return T(1); // expected-note {{label 'L' is defined here}}
  L: do_return T(2); // expected-note {{label 'L' is defined here}}
};

// In a default member initializer.
struct S {
  int m = do {
    goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
    L: do_return 1; // expected-note {{label 'L' is defined here}}
    L: do_return 2; // expected-note {{label 'L' is defined here}}
  };
};

// In a function (the same diagnostic, and the function holds the labels of the
// body as it did).
int fn() {
  return do {
    goto L; // expected-error {{'goto' to label 'L', which is defined more than once in this function}}
    L: do_return 1; // expected-note {{label 'L' is defined here}}
    L: do_return 2; // expected-note {{label 'L' is defined here}}
  };
}

// What is accepted: a label that is defined twice and never jumped to, labels of
// two bodies that have the same name.
int ok1 = do { L: do_return 1; L: do_return 2; };
int ok2 = do { goto L; L: do_return 1; };
int ok3 = do { goto L; L: do_return 2; };
int ok4(int d = do { goto L; L: do_return 1; }) { return d; }
int ok5(int d = do { goto L; L: do_return 2; }) { return d; }
template <class T> T ok6 = do { goto L; L: do_return T(1); };
