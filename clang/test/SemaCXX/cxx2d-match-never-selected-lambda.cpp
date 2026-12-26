// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify=off -Wno-match-case-never-selected %s

// off-no-diagnostics

// -Wmatch-case-never-selected for a match in a generic lambda: the lambda in a
// function template is transformed twice (the instantiation of the function
// template, and the instantiation of the call operator), and a case that the
// first transformation settles is skipped for good, with the reason.

struct Box { int value; };

// The subject does not depend on the lambda, the pattern depends on the
// function template: the instantiation of the function template settles it.
template <class T> int skipped() {
  constexpr Box b{1};
  auto l = [&](auto) {
    return match (b) {
      case T x => 1; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{declaration pattern of type 'int' is not applicable to subject of type 'const Box'}}
      case _ => 2;
    };
  };
  return l(0);
}
int use_skipped = skipped<int>();

template <class T> int skipped_constexpr() {
  constexpr Box b{1};
  auto l = [&](auto) {
    return match constexpr (b) {
      case T x => 1; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{declaration pattern of type 'long' is not applicable to subject of type 'const Box'}}
      case _ => 2;
    };
  };
  return l(0);
}
int use_skipped_constexpr = skipped_constexpr<long>();

// Another instantiation selects the case: dispatch, no warning.
template <class T> int dispatch() {
  constexpr Box b{1};
  auto l = [&](auto) {
    return match (b) {
      case T x => 1;
      case _ => 2;
    };
  };
  return l(0);
}
int use_dispatch = dispatch<int>() + dispatch<Box>();

// A pattern that is not settled by the function template is for the call: the
// subject is a parameter of the lambda, and the case is skipped for an
// argument of another shape.
template <class T> int arity() {
  auto l = [](auto w) {
    return match (w) {
      case [auto &&a, auto &&b] => a + b; // expected-warning {{match case is never selected: its pattern does not apply to the subject in any instantiation}} expected-note {{cannot bind non-class, non-array type 'int'}}
      case _ => -1;
    };
  };
  return l(T{});
}
int use_arity = arity<int>();

// The same lambda called with a subject that has two members selects it.
template <class T> int arity_selected() {
  auto l = [](auto w) {
    return match (w) {
      case [auto &&a, auto &&b] => a + b;
      case _ => -1;
    };
  };
  return l(T{}) + l(Box{});
}
struct Two { int a, b; };
int use_arity_selected = arity_selected<Two>();

// Never instantiated.
template <class T> int unused() {
  constexpr Box b{1};
  auto l = [&](auto) {
    return match (b) {
      case T x => 1;
      case _ => 2;
    };
  };
  return l(0);
}
