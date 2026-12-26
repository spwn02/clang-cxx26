// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-llvm -o /dev/null -verify %s

// The address of a label of a body that is emitted more than once in a
// function (the body of a default argument that the function uses twice, of a
// default member initializer that two constructors use, of a handler that the
// decision tree of a match reaches by two paths) was a block of the first
// emission when the second one was jumped to by the one indirect branch that
// the function has: the module did not verify ("Instruction does not dominate
// all uses!"). It is an error that names the construct, where the address is
// taken, and a note where the body is emitted again. A body that is emitted
// once in a function is as it was (match-hidden-body-label-address-run.cpp runs
// it; the first emission of the label is not diagnosed). Code generation stops
// at the first function that has an error, so the handler of a match that the
// decision tree reaches by two paths is in
// match-hidden-body-label-address-handler-twice.cpp.

int rt(int);

// One emission in each function, and code is generated for them before the
// function that has an error (it stops at the first): no error.
int g(int x = do { void *t[] = { &&C, &&D }; int r = 0; goto *t[rt(0)]; C: r = 1; D: r += 5; do_return r; }) { return x; }
int once_a() { return g(); }
int once_b() { return g(); }
// Once in a function, and the argument is given the second time.
int once_and_given() { return g() + g(7); }

// Twice in one function.
int f(int x = do {
  void *t[] = { &&A, &&B }; // expected-error {{the address of the label 'A' is taken in a body that is emitted more than once in a function}} \
                            // expected-error {{the address of the label 'B' is taken in a body that is emitted more than once in a function}}
  int r = 0;
  goto *t[rt(1)];
A:
  r = 1;
B:
  r += 5;
  do_return r;
}) { return x; }

int twice() { return f() + f(); } // expected-note 2 {{the body is emitted again in this function}}
