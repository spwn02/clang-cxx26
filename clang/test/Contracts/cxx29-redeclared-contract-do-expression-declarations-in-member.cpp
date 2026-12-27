// RUN: %clang_cc1 -std=c++2d -fsyntax-only -verify %s

// A class, an enumeration or an alias that a do-expression in the specifier of a
// declaration declares is the same one when the declaration is written again
// with the same text (see cxx29-redeclared-contract-predicate-structure.cpp):
// what is declared is compared by what it holds and the order it is declared
// in. A member function that is declared in its class has the specifier parsed
// when the function is, and the declaration is in the function (the body of a
// do-expression is hidden when there is no function to be in: the specifier of
// a declaration that is made after it, an out-of-line one); the one was not
// taken for what the predicate declares, and the redeclaration was rejected
// with 'differs in contract specifier sequence'.

template <class T> concept Any = true;

#define DECLARATIONS(N, S)                                                     \
  struct Member##N { int f(const int q) S; };                                  \
  int Member##N::f(const int q) S { return q; }                                \
  struct Static##N { static int f(const int q) S; };                           \
  int Static##N::f(const int q) S { return q; }                                \
  struct Const##N { int f(const int q) const S; };                             \
  int Const##N::f(const int q) const S { return q; }                           \
  struct Template##N { template <class T> int f(const T q) S; };              \
  template <class T> int Template##N::f(const T q) S { return q; }            \
  struct Constrained##N { template <Any T> int f(const T q) S; };              \
  template <Any T> int Constrained##N::f(const T q) S { return q; }            \
  struct Terse##N { int f(const auto q) S; };                                  \
  int Terse##N::f(const auto q) S { return q; }                                \
  namespace Ns##N { struct C { int f(const int q) S; }; }                      \
  int Ns##N::C::f(const int q) S { return q; }                                 \
  template <class T> struct OfTemplate##N { int f(const T q) S; };             \
  template <class T> int OfTemplate##N<T>::f(const T q) S { return q; }        \
  template <class T> struct TemplateOfTemplate##N { template <class U> int f(const U q) S; }; \
  template <class T> template <class U> int TemplateOfTemplate##N<T>::f(const U q) S { return q; } \
  struct Op##N { int operator()(const int q) S; };                             \
  int Op##N::operator()(const int q) S { return q; }                           \
  int Free##N(const int q) S;                                                  \
  int Free##N(const int q) S { return q; }                                     \
  template <class T> int FreeTemplate##N(const T q) S;                         \
  template <class T> int FreeTemplate##N(const T q) S { return q; }

#define CONSTRUCTOR(N, S)                                                      \
  struct Ctor##N { Ctor##N(const int q) S; };                                  \
  Ctor##N::Ctor##N(const int q) S {}                                           \
  struct CtorTemplate##N { template <class T> CtorTemplate##N(const T q) S; }; \
  template <class T> CtorTemplate##N::CtorTemplate##N(const T q) S {}

DECLARATIONS(Enum, pre(do { enum E { A, B }; do_return B > A && q > 0; }))
DECLARATIONS(ScopedEnum, pre(do { enum class E { A, B }; do_return E::B != E::A && q > 0; }))
DECLARATIONS(Class, pre(do { struct L { int x; }; do_return L{q}.x > 0; }))
DECLARATIONS(ClassMember, pre(do { struct L { int x; int g() const { return x; } }; do_return L{q}.g() > 0; }))
DECLARATIONS(ClassStatic, pre(do { struct L { static int g() { return 1; } }; do_return L::g() > 0 && q > 0; }))
DECLARATIONS(ClassNested, pre(do { struct L { struct M { int y; }; M m; }; do_return L{{q}}.m.y > 0; }))
DECLARATIONS(Alias, pre(do { using I = int; I k = q; do_return k > 0; }))
DECLARATIONS(Typedef, pre(do { typedef int I; I k = q; do_return k > 0; }))
DECLARATIONS(Several, pre(do { enum E { A }; struct L { int x; }; using I = int; I k = L{q}.x; do_return A == 0 && k > 0; }))
DECLARATIONS(Lambda, pre([=] { enum E { A, B }; struct L { int x; }; return B > A && L{q}.x > 0; }()))
DECLARATIONS(DoInLambda, pre([=] { return do { enum E { A, B }; do_return B > A && q > 0; }; }()))
DECLARATIONS(Post, post(r : do { enum E { A, B }; do_return B > A && r > 0; }))
CONSTRUCTOR(Enum, pre(do { enum E { A, B }; do_return B > A && q > 0; }))
CONSTRUCTOR(Class, pre(do { struct L { int x; int g() const { return x; } }; do_return L{q}.g() > 0; }))
CONSTRUCTOR(Alias, pre(do { using I = int; I k = q; do_return k > 0; }))

// Different: what is declared is not the same (the enumerators, the member, the
// type of the member, the underlying type of the alias).
struct DifferEnum { int f(const int q) pre(do { enum E { A, B }; do_return B > A && q > 0; }); }; // expected-note {{contract previously specified with a non-equivalent condition}}
int DifferEnum::f(const int q) pre(do { enum E { A, C }; do_return C > A && q > 0; }) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferClass { int f(const int q) pre(do { struct L { int x; }; do_return L{q}.x > 0; }); }; // expected-note {{contract previously specified with a non-equivalent condition}}
int DifferClass::f(const int q) pre(do { struct L { long x; }; do_return L{q}.x > 0; }) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferAlias { int f(const int q) pre(do { using I = int; I k = q; do_return k > 0; }); }; // expected-note {{contract previously specified with a non-equivalent condition}}
int DifferAlias::f(const int q) pre(do { using I = long; I k = q; do_return k > 0; }) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferBody { int f(const int q) pre(do { enum E { A, B }; do_return B > A && q > 0; }); }; // expected-note {{contract previously specified with a non-equivalent condition}}
int DifferBody::f(const int q) pre(do { enum E { A, B }; do_return B > A && q > 1; }) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
