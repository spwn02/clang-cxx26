// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// P2688R6 [stmt.pre]: the handler of a case condition is one statement that is
// compiled for every alternative of the pattern that selects it, and what is
// wrong with it is told. An error that the code of the handler has only when it
// is compiled for the candidates (the member is initialized with a pointer
// where a name of the alternative gives it the type int, and the original has
// the type of a name that is not known yet) was not told: the statement was
// dropped from the function, and the compilation succeeded.

struct P { int a, b; };

int f(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    struct A { decltype(v) x; };
    auto g = [](auto q) { // expected-note {{candidate template ignored: substitution failure [with q:auto = int]}}
      struct C { A a; };
      C c{{&q}}; // expected-error {{cannot initialize a member subobject of type 'decltype(v)' (aka 'int') with an rvalue of type 'int *'}}
      return c.a.x;
    };
    return g(3); // expected-note {{in instantiation of function template specialization 'f(P)::(lambda)::operator()<int>' requested here}} \
                 // expected-error {{no matching function for call to object of type}}
  }
  return -1;
}
