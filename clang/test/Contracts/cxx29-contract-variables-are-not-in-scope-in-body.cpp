// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The body of a do-expression in a contract is a block of its own: what it
// declares is not declared in the body of the function, for a member that is
// defined in its class too ("redefinition of 'v'").

struct Member {
  int f(int q) pre(do {
    int v = 1;
    do_return v > 0;
  }) {
    int v = 2;
    return v;
  }
  int g(int q) pre(do {
    struct S {
      int v;
    };
    do_return S{1}.v > 0;
  }) {
    return S{2}.v; // expected-error {{use of undeclared identifier 'S'}}
  }
};
int f(int q) pre(do {
  int v = 1;
  do_return v > 0;
}) {
  int v = 2;
  return v;
}
