// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A do-expression that is not in a function (an initializer at namespace
// scope, a default member initializer, a default argument) declares its labels
// in the scope of a function of its own, as the function context that holds its
// variables is: it asserted at the first label ("Not in a function?"). The jumps
// in it are checked where the body ends, as there is no function body after
// it. The run test is
// CodeGenCXX/PatternMatching/match-default-initializer-variables-run.cpp.

int rt(int);

int forward = do { int t = rt(1); goto L; t = 100; L: do_return t + 1; };

int backward = do {
  int t = rt(1);
again:
  t += 1;
  if (t < 5)
    goto again;
  do_return t;
};

// A jump out of a nested scope, to a label of the body.
int out_of_loop = do {
  int s = 0;
  for (int i = 0; i < 5; ++i) {
    if (i == 3)
      goto done;
    s += i;
  }
done:
  do_return s;
};

// Two bodies have the labels of their own.
int first_body = do { goto L; L: do_return 1; };
int second_body = do { goto L; L: do_return 2; };

struct Member {
  int m = do { int t = rt(5); goto L; t = 100; L: do_return t * 2; };
};

int with_default_argument(int a = do { goto L; L: do_return 3; }) { return a; }

template <class T>
T variable_template = do { T t = T(rt(4)); goto L; t = T(); L: do_return t; };
int use_variable_template = variable_template<int>;

// A jump over the initialization of a variable, and a label that is not there.
int bypasses_initialization = do {
  goto L; // expected-error {{cannot jump from this goto statement to its label}}
  int x = rt(1); // expected-note {{jump bypasses variable initialization}}
L:
  do_return x;
};

int undeclared_label = do {
  goto NoSuch; // expected-error {{use of undeclared label 'NoSuch'}}
  do_return 1;
};

struct BadMember {
  int m = do {
    goto L; // expected-error {{cannot jump from this goto statement to its label}}
    int x = rt(1); // expected-note {{jump bypasses variable initialization}}
  L:
    do_return x;
  };
};
