// RUN: %clangxx -std=c++20 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++20 -O2 %s -o %t
// RUN: %t

// A lambda in a requires-expression of the requires-clause of a function
// template that names a parameter of the function (SemaTemplate/
// requires-expression-lambda-function-parameter.cpp): the constraint is checked
// for the arguments of each call, and decides which function is called.

// The constrained template is more constrained than the other one, and is
// called for the arguments that satisfy it: those that have the size of an int.
template <class S> int pick(S &&s) requires requires { [] { return sizeof(s); }; } && (sizeof(s) == 4) {
  return 1;
}
template <class S> int pick(S &&s) { return 2; }

template <class S> int call(S &&s) requires requires { [] { return sizeof(s); }(); } && (sizeof(S) == 8) {
  return 3;
}
template <class S> int call(S &&s) { return 4; }

struct M {
  template <class S> int f(S &&s) requires requires { [] { return sizeof(s); }; } && (sizeof(decltype(s)) == 2) {
    return 5;
  }
  template <class S> int f(S &&s) { return 6; }
};

template <class T> struct A {
  template <class S> int g(S &&s) requires requires { [] { return sizeof(s) + sizeof(T); }; } && (sizeof(T) == 1) {
    return 7;
  }
  template <class S> int g(S &&s) { return 8; }
};

int main() {
  int i = 0;
  long l = 0;
  short sh = 0;
  if (pick(i) != 1)      // sizeof(int&) is 4
    return 1;
  if (pick(l) != 2)      // sizeof(long&) is 8
    return 2;
  if (call(l) != 3)      // sizeof(long&) is 8
    return 3;
  if (call(i) != 4)
    return 4;
  M m;
  if (m.f(sh) != 5)      // sizeof(short&) is 2
    return 5;
  if (m.f(i) != 6)
    return 6;
  A<char> ac;
  A<int> ai;
  if (ac.g(i) != 7)      // sizeof(char) is 1
    return 7;
  if (ai.g(i) != 8)
    return 8;
  return 0;
}
