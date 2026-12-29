// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// The redeclaration of a function with a contract specifier that has a
// lambda-expression, in a function template or in a class template (the
// declaration in the body of the function, the friend), is the declaration the
// first one is: the lambda-expression of a template is the same text, built
// in a dependent context (its call is a call of an unresolved name, its
// closure type has no members that the compiler declares, and its call
// operator has the return type that is not deduced, nor is constexpr, yet).
// It was not the same predicate as the one of a function that is not in a
// template.

int bs(int f) pre([&] { return f > 0; }());
int cs(int f) pre([f] { return f > 0; }());
int ds(int f) pre([&](int x) -> bool { return x > f; }(0));
int es(int f) pre([](int x) constexpr { return x > 0; }(f));
int fs(int f) pre([](int x) { return x > 0; }(f));

// The declaration repeats the specifier ...
template <class U> int c1(U q) {
  int bs(int a) pre([&] { return a > 0; }());
  return bs(int(q));
}
template <class U> int c2(U q) {
  int cs(int a) pre([a] { return a > 0; }());
  return cs(int(q));
}
// ... or does not (the specifier of the first declaration is the one of the
// function that is declared again, in the instantiation too).
template <class U> int c3(U q) {
  int bs(int a);
  int ds(int a);
  return bs(int(q)) + ds(int(q));
}
template <class U> int c4(U q) {
  int ds(int a) pre([&](int x) -> bool { return x > a; }(0));
  return ds(int(q));
}

// The keyword constexpr of a lambda-expression that does not capture is told
// from its absence (the call operator is constexpr when it can be, where the
// closure type is not dependent, and the keyword is what a template has).
template <class U> int c7(U q) {
  int es(int a) pre([](int x) constexpr { return x > 0; }(a));
  int fs(int a) pre([](int x) { return x > 0; }(a));
  return es(int(q)) + fs(int(q));
}

// A friend that repeats it.
template <class U> struct Box {
  friend int bs(int a) pre([&] { return a > 0; }());
  friend int ds(int a) pre([&](int x) -> bool { return x > a; }(0));
};

// The text that is not the same is not the same predicate (which is told when
// the template is instantiated: what a lambda in it is depends on that).
template <class U> int c5(U q) {
  int bs(int a) pre([&] { return a > 1; }()); // expected-error {{function redeclaration differs in contract specifier sequence}}
  return bs(int(q));
}
template <class U> int c6(U q) {
  int ds(int a) pre([&](int x) -> bool { return x >= a; }(0)); // expected-error {{function redeclaration differs in contract specifier sequence}}
  return ds(int(q));
}
template <class U> int c8(U q) {
  int es(int a) pre([](int x) { return x > 0; }(a)); // expected-error {{function redeclaration differs in contract specifier sequence}}
  int fs(int a) pre([](int x) constexpr { return x > 0; }(a)); // expected-error {{function redeclaration differs in contract specifier sequence}}
  return es(int(q)) + fs(int(q));
}
template <class U> struct Other {
  friend int bs(int a) pre([&] { return a < 0; }()); // expected-error {{function redeclaration differs in contract specifier sequence}}
};

int use() {
  Box<int> b;
  Other<int> o;
  (void)b;
  (void)o;
  return c1(1) + c2(5) + c3(2) + c4(3) + c7(1) + c5(1) + c6(1) + c8(1);
}
