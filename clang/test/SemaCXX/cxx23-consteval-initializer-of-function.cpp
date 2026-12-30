// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s

// An immediate call in the initializer of a function, which is an error: this
// crashed, because the initializer was taken for one of a variable.
consteval int one() { return 1; }
int f()(one()); // expected-error {{illegal initializer (only variables can be initialized)}}
int g(int x)(one() + one()); // expected-error {{illegal initializer (only variables can be initialized)}}
