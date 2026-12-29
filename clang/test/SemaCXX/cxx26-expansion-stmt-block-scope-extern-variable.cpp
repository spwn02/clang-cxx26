// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// A block-scope declaration in an expansion statement declares the variable of the
// namespace, as in any other block.
int a = 4;
void a1() { template for (auto u : {1, 2}) { extern int a; a = u; } }
void a2() { extern int a; }
extern int a;

extern int b;
void b1() { template for (auto u : {1}) { extern int b; } }
int b = 4;

namespace N {
extern int c;
void c1() { template for (auto u : {1}) { extern int c; } }
int c = 3;
}

int d;
void d1() {
  template for (auto u : {1}) { extern int d; }
  template for (auto u : {1}) { template for (auto v : {1}) { extern int d; } }
  { extern int d; }
  extern int d;
}

template <class T> void e1() { template for (auto u : {1}) { extern int a; a = 1; } }
template void e1<int>();

static int s;
void s1() {
  template for (auto u : {1}) {
    extern int s; // expected-note {{previous declaration is here}}
    extern long s; // expected-error {{redeclaration of 's' with a different type: 'long' vs 'int'}}
  }
}
