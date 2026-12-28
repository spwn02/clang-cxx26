// RUN: %clang_cc1 -std=c++23 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The constraint-logical-or-expression of a requires-clause is an unevaluated
// operand ([temp.pre]p9), and the name of a non-static data member can be used
// in an unevaluated operand ([expr.prim.id.general]p4) without an object. An
// explicit object member function has no 'this' ([expr.prim.this]p4 forbids it
// in its declaration), and such a name does not use one, so the declaration
//
//   template <class Self> int f(this Self &&) requires (sizeof(v) > 0);
//
// is well-formed, as it is for a static member function
// (static-member-declaration-data-member.cpp). It is the satisfaction of the
// constraint that has no object: its atomic constraint is evaluated as a
// constant expression ([temp.constr.atomic]p3), and a name that denotes a
// non-static data member is not one, for any member function: sizeof(v) is, v is
// not. A use that calls a member function or names 'this' is diagnosed where it
// is written.

struct S {
  int v = 1;
  static constexpr int sv = 1;
  constexpr bool ok() const { return true; }

  template <class Self> int a(this Self &&) requires (sizeof(v) > 0);
  template <class Self> int b(this Self &&) requires (sv > 0);
  template <class Self> int c(this Self &&) requires (sizeof(v) > 0) && (sv > 0);
  template <class Self> auto d(this Self &&) -> decltype(v + 1);
  // The declaration is well-formed; its constraint is not a constant expression
  // when it is checked (see below).
  template <class Self> int e(this Self &&) requires (v > 0); // #e

  template <class Self> int f(this Self &&) requires (this->v > 0); // expected-error {{invalid use of 'this' in a function with an explicit object parameter}}
  template <class Self> int g(this Self &&) noexcept(v > 0); // expected-error {{invalid use of member 'v' in explicit object member function}}
  template <class Self> int h(this Self &&) noexcept(noexcept(v > 0));
  template <class Self> int i(this Self &&, int x = v); // expected-error {{invalid use of non-static data member 'v'}}
};

template <class Self> int S::a(this Self &&) requires (sizeof(v) > 0) { return 1; }
template <class Self> int S::b(this Self &&) requires (sv > 0) { return 2; }
template <class Self> int S::c(this Self &&) requires (sizeof(v) > 0) && (sv > 0) { return 3; }
template <class Self> auto S::d(this Self &&) -> decltype(v + 1) { return 4; }

template <class T>
struct Boxed {
  T v;
  int a(this Boxed &) requires (sizeof(v) > 1);
  template <class Self> int b(this Self &&) requires (sizeof(v) > 1);
  int c(this Boxed &) requires (v > 0);
};

int use() {
  S s;
  Boxed<int> b;
  Boxed<char> bc;
  (void)bc;
  return s.a() + s.b() + s.c() + s.d() + b.a() + b.b();
}

int unsatisfied() {
  S s;
  return s.e(); // expected-error@#e {{substitution into constraint expression resulted in a non-constant expression}} \
                // expected-note@#e {{implicit use of 'this' pointer is only allowed within the evaluation of a call to a 'constexpr' member function}} \
                // expected-note {{while checking constraint satisfaction for template 'e<S &>' required here}} \
                // expected-note {{while substituting deduced template arguments into function template 'e' [with Self = S &]}} \
                // expected-error {{no matching member function for call to 'e'}} \
                // expected-note@#e {{candidate template ignored: failed template argument deduction}}
}
