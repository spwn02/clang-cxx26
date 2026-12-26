// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [dcl.contract.func]p3-4: a redeclaration that omits the
// function-contract-specifiers has the ones of the first declaration, which
// for an explicit specialization is the declaration of the specialization
// (not the template: [temp.expl.spec]p12). A violated precondition is not a
// constant expression.

template <class T> constexpr int f(T x) { return 1; }
template <> constexpr int f<long>(long x) pre(x > 5); // expected-error {{contract failed during execution of constexpr function}}
template <> constexpr int f<long>(long x) { return 2; }

static_assert(f<long>(9) == 2);
static_assert(f<int>(3) == 1);
constexpr int violated = f<long>(3); // expected-error {{constexpr variable 'violated' must be initialized by a constant expression}} expected-note {{in call to 'f<long>(3)'}}

template <class T> struct A {
  constexpr int m(T x) { return 1; }
};
template <> constexpr int A<long>::m(long x) pre(x > 5); // expected-error {{contract failed during execution of constexpr function}}
template <> constexpr int A<long>::m(long x) { return 2; }

static_assert(A<long>().m(9) == 2);
static_assert(A<int>().m(3) == 1);
constexpr int violated2 = A<long>().m(3); // expected-error {{constexpr variable 'violated2' must be initialized by a constant expression}} expected-note {{in call to 'A<long>().m(3)'}}

// The precondition of the template is not the one of the specialization.
template <class T> constexpr int p(T x) pre(x > 100) { return 1; } // expected-error {{contract failed during execution of constexpr function}}
template <> constexpr int p<long>(long x) { return 2; }
static_assert(p<long>(3) == 2);
constexpr int violated3 = p<int>(3); // expected-error {{constexpr variable 'violated3' must be initialized by a constant expression}} expected-note {{in call to 'p<int>(3)'}}
