// RUN: %clang_cc1 -std=c++2d -triple x86_64-unknown-linux-gnu -emit-llvm -o /dev/null -verify %s

// The address of a label in the handler of a match expression that the decision
// tree of the match reaches by two paths ([0, v] and [v, 5] are two paths to
// one handler, which is emitted once for each of them): the labels of the
// emissions are one set of destinations of the one indirect branch of the
// function, which was a jump from a path to the blocks of another.
// (match-hidden-body-label-address-emitted-twice.cpp has the default
// arguments.)

struct Pair { int a; int b; };
Pair mk(int, int);
int h(int k) { // expected-note {{the body is emitted again in this function}}
  return match (mk(k, k + 1)) -> int {
    case [0, int v] or [int v, 5] => do {
      void *t[] = { &&E }; // expected-error {{the address of the label 'E' is taken in a body that is emitted more than once in a function}}
      goto *t[0];
    E:
      do_return v;
    };
    case _ => 4;
  };
}
