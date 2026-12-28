// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s
// expected-no-diagnostics

// The two predicates of a redeclared function that are a chain of overloaded
// operators ('a + a + a ...') are compared by what each operator resolves to,
// and that is not looked up for an operator that has a type of the
// predicate's own under it: whether it has one was asked of each operator for
// all of the operators under it, and the work was the square of the length of
// the chain. A chain of four thousand operators is a tenth of a second, not
// ten times that.

struct A { int v; };
A operator+(A, A);
A operator+(A, int);

#define ADD4(x) x + x + x + x
#define ADD16(x) ADD4(ADD4(x))
#define ADD64(x) ADD4(ADD16(x))
#define ADD256(x) ADD16(ADD16(x))
#define ADD1024(x) ADD4(ADD256(x))
#define ADD4096(x) ADD4(ADD1024(x))

int f(const A a) pre((ADD4096(a) + 1).v > 0);
int f(const A a) pre((ADD4096(a) + 1).v > 0) { return 0; }

// The chain that has a class of the predicate under each operator.
int g(const A a) pre([&] { struct L { int v; }; return (ADD1024(a)).v + sizeof(L) > 0; }());
int g(const A a) pre([&] { struct L { int v; }; return (ADD1024(a)).v + sizeof(L) > 0; }()) { return 0; }
