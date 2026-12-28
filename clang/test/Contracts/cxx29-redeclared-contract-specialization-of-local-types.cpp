// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify -verify-ignore-unexpected=note %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify -verify-ignore-unexpected=note %s

// The contract specifier of a function that is redeclared is the same one
// where the predicates are the same text ([dcl.contract.func]), and each
// declaration of a predicate that declares a class (a local class of a
// lambda-expression, a lambda-expression itself) declares a class of its own.
// What names a specialization of a template whose arguments are those classes,
// a function ('use(L{})', 'call(lambda, a)'), or a member of a class
// ('v.size()' of a 'V<L>'), is the specialization of the same template with
// the arguments that are the classes of the same order of declaration: it is
// not the specialization that the first declaration happened to make, and
// the same text was two predicates ('function redeclaration differs in
// contract specifier sequence').

template <class T> bool use(T) { return true; }
template <class T, class U> bool use2(U) { return true; }
template <class F> bool call(F f, int a) { return f(a); }
template <class T> struct V {
  int size() const { return 1; }
  int cap() const { return 2; }
};
struct W {
  template <class T> bool m(T) const { return true; }
};

// A function template that is specialized on a class of the predicate.
int f1(const int q) pre([] { struct L {}; return use(L{}); }());
int f1(const int q) pre([] { struct L {}; return use(L{}); }()) { return q; }

// ... on a class that has other members (the class is told by what it holds,
// not only by where it is).
int f2(const int q) pre([] { struct L { int a; }; return use(L{}); }());
int f2(const int q) pre([] { struct L { int a; }; return use(L{}); }()) { return q; }

// ... on the closure type of a lambda-expression.
int f3(const int q) pre(call([](int x) { return x > 0; }, q));
int f3(const int q) pre(call([](int x) { return x > 0; }, q)) { return q; }

// ... with the arguments that are written.
int f4(const int q) pre([] { struct L {}; return use2<L>(1); }());
int f4(const int q) pre([] { struct L {}; return use2<L>(1); }()) { return q; }

// A member of a specialization of a class template.
int f5(const int q) pre([] { struct L {}; V<L> v; return v.size() > 0; }());
int f5(const int q) pre([] { struct L {}; V<L> v; return v.size() > 0; }()) { return q; }

// A specialization of a member function template.
int f6(const int q) pre([] { struct L {}; W w; return w.m(L{}); }());
int f6(const int q) pre([] { struct L {}; W w; return w.m(L{}); }()) { return q; }

// In the class that has the function.
struct S {
  int m(const int q) pre([] { struct L {}; return use(L{}); }());
};
int S::m(const int q) pre([] { struct L {}; return use(L{}); }()) { return q; }

// What differs is not the same predicate: the class that the specialization is
// of, the arguments that are written, the member that is called, the lambda.
int g1(const int q) pre([] { struct L {}; return use(L{}); }());
int g1(const int q) pre([] { struct M { int x; }; return use(M{}); }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int g2(const int q) pre([] { struct L {}; return use2<L>(1); }());
int g2(const int q) pre([] { struct L {}; return use2<L>(1L); }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int g3(const int q) pre([] { struct L {}; V<L> v; return v.size() > 0; }());
int g3(const int q) pre([] { struct L {}; V<L> v; return v.cap() > 0; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int g4(const int q) pre([] { struct L {}; V<L> v; return v.size() > 0; }());
int g4(const int q) pre([] { struct L {}; V<int> v; return v.size() > 0; }()) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int g5(const int q) pre(call([](int x) { return x > 0; }, q));
int g5(const int q) pre(call([](int x) { return x > 1; }, q)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}

int g6(const int q) pre(use(1));
int g6(const int q) pre(use(1L)) { return q; } // expected-error {{function redeclaration differs in contract specifier sequence}}
