// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// Whether the predicate of a redeclaration is the predicate of the first
// declaration is decided by profiling both structurally (see
// cxx29-redeclared-contract-predicate-structure.cpp). The same text has to be
// the same predicate wherever the declaration is. A lambda that captures a
// parameter by its capture default ('[&]', '[=]') was not: the capture is
// recorded when the lambda is parsed where the parameter is known to be a
// variable of the function that it is captured from. The specifier of a member
// function template that is declared in its class is parsed with the function
// template (the lambda is in a template: its captures are worked out when it
// is substituted), the one of the out-of-line declaration before the function
// is made, so one had the capture and the other had not, and the definition was
// rejected with 'differs in contract specifier sequence'. An implicit capture
// is derived from the body and the capture default, which are compared: it is
// not part of what the lambda says.
//
// And a generic lambda in the specifier of a function with a parameter that is
// declared 'auto' ('int f(const auto q) pre([&](auto a) {...}(1))') had the
// template parameter of its own at the depth of the 'auto' of the parameter
// (the same type as 'q'), so what the call of it was called with was not
// deduced ('no matching function for call to object of type').

template <class T> concept Any = true;

// One class for each shape, the specifier S written the same for the
// declaration and for the definition.
#define MEMBER_SHAPES(N, S)                                                    \
  struct Plain##N { template <class T> int f(const T q) S; };                  \
  template <class T> int Plain##N::f(const T q) S { return q; }                \
  struct Static##N { template <class T> static int f(const T q) S; };         \
  template <class T> int Static##N::f(const T q) S { return q; }               \
  struct Const##N { template <class T> int f(const T q) const S; };            \
  template <class T> int Const##N::f(const T q) const S { return q; }         \
  struct Noexcept##N { template <class T> int f(const T q) noexcept S; };      \
  template <class T> int Noexcept##N::f(const T q) noexcept S { return q; }    \
  struct Trailing##N { template <class T> auto f(const T q) -> int S; };       \
  template <class T> auto Trailing##N::f(const T q) -> int S { return q; }     \
  struct Pack##N { template <class... T> int f(const int q, T...) S; };        \
  template <class... T> int Pack##N::f(const int q, T...) S { return q; }      \
  struct Requires##N { template <class T> requires true int f(const T q) S; }; \
  template <class T> requires true int Requires##N::f(const T q) S { return q; } \
  struct Constrained##N { template <Any T> int f(const T q) S; };              \
  template <Any T> int Constrained##N::f(const T q) S { return q; }            \
  namespace Ns##N { struct C { template <class T> int f(const T q) S; }; }     \
  template <class T> int Ns##N::C::f(const T q) S { return q; }                \
  struct Op##N { template <class T> int operator()(const T q) S; };            \
  template <class T> int Op##N::operator()(const T q) S { return q; }          \
  struct Abbreviated##N { int f(const auto q) S; };                            \
  int Abbreviated##N::f(const auto q) S { return q; }                          \
  struct Member##N { int f(const int q) S; };                                  \
  int Member##N::f(const int q) S { return q; }                                \
  template <class T> struct OfTemplate##N { int f(const T q) S; };             \
  template <class T> int OfTemplate##N<T>::f(const T q) S { return q; }        \
  template <class T> struct TemplateOfTemplate##N { template <class U> int f(const U q) S; }; \
  template <class T> template <class U> int TemplateOfTemplate##N<T>::f(const U q) S { return q; } \
  template <class T> int Free##N(const T q) S;                                 \
  template <class T> int Free##N(const T q) S { return q; }

#define CONSTRUCTOR_SHAPE(N, S)                                                \
  struct Ctor##N { template <class T> Ctor##N(const T q) S; };                 \
  template <class T> Ctor##N::Ctor##N(const T q) S {}

// A precondition: the capture default, by reference and by copy, with the
// lambda generic and not; a capture that is written.
MEMBER_SHAPES(PreRef, pre([&] { return q > 0; }()))
MEMBER_SHAPES(PreCopy, pre([=] { return q > 0; }()))
MEMBER_SHAPES(PreRefGeneric, pre([&](auto a) { return a + q > 0; }(1)))
MEMBER_SHAPES(PreCopyGeneric, pre([=](auto a) { return a + q > 0; }(1)))
MEMBER_SHAPES(PreRefTemplateHead, pre([&]<class V>(V a) { return a + q > 0; }(1)))
MEMBER_SHAPES(PreCopyTemplateHead, pre([=]<class V>(V a) { return a + q > 0; }(1)))
MEMBER_SHAPES(PreRefRequires, pre([&](auto a) requires true { return a + q > 0; }(1)))
MEMBER_SHAPES(PreWritten, pre([q] { return q > 0; }()))
MEMBER_SHAPES(PreWrittenRef, pre([&q] { return q > 0; }()))
MEMBER_SHAPES(PreInit, pre([x = q] { return x > 0; }()))
MEMBER_SHAPES(PreDefaultAndWritten, pre([&, q] { return q > 0; }()))
MEMBER_SHAPES(PreNested, pre([&] { return [&] { return q > 0; }(); }()))
MEMBER_SHAPES(PreNestedGeneric, pre([&] { return [&](auto a) { return a + q > 0; }(1); }()))
// What the lambda declares, a class, an enumeration or an alias, in a lambda
// that is in a template and in one that is not.
MEMBER_SHAPES(PreLocalEnum, pre([=] { enum E { A, B }; return B > A && q > 0; }()))
MEMBER_SHAPES(PreLocalClass, pre([=] { struct L { int x; }; return L{1}.x > 0 && q > 0; }()))
MEMBER_SHAPES(PreLocalAlias, pre([&] { using I = int; I k = 1; return k > 0 && q > 0; }()))
MEMBER_SHAPES(PreLocalEnumGeneric, pre([&](auto a) { enum E { A, B }; return B > A && a + q > 0; }(1)))
MEMBER_SHAPES(PreLocalClassGeneric, pre([=](auto a) { struct L { int x; }; return L{a}.x > 0 && q > 0; }(1)))
CONSTRUCTOR_SHAPE(PreRef, pre([&] { return q > 0; }()))
CONSTRUCTOR_SHAPE(PreCopy, pre([=] { return q > 0; }()))
CONSTRUCTOR_SHAPE(PreRefGeneric, pre([&](auto a) { return a + q > 0; }(1)))
CONSTRUCTOR_SHAPE(PreCopyGeneric, pre([=](auto a) { return a + q > 0; }(1)))
CONSTRUCTOR_SHAPE(PreWritten, pre([q] { return q > 0; }()))

// A postcondition: the result name that is captured by the capture default,
// and written, and a parameter of the lambda.
MEMBER_SHAPES(PostRef, post(r : [&] { return r > 0; }()))
MEMBER_SHAPES(PostCopy, post(r : [=] { return r > 0; }()))
MEMBER_SHAPES(PostWritten, post(r : [r] { return r > 0; }()))
MEMBER_SHAPES(PostParam, post(r : [&](int a) { return a + r > 0; }(1)))
MEMBER_SHAPES(PostParamCopy, post(r : [=](int a) { return a + r > 0; }(1)))
MEMBER_SHAPES(PostGeneric, post(r : [&](auto a) { return a + r > 0; }(1)))
MEMBER_SHAPES(PostBoth, post(r : [&](auto a) { return a + r + q > 0; }(1)))

// Different: what the lambda says is not the same, whichever of the two declarations has the capture.
struct DifferBody { template <class T> int f(const T q) pre([&] { return q > 0; }()); }; // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int DifferBody::f(const T q) pre([&] { return q > 1; }()) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferDefault { template <class T> int f(const T q) pre([&] { return q > 0; }()); }; // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int DifferDefault::f(const T q) pre([=] { return q > 0; }()) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferWritten { template <class T> int f(const T q) pre([q] { return q > 0; }()); }; // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int DifferWritten::f(const T q) pre([&q] { return q > 0; }()) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferDefaultOrWritten { template <class T> int f(const T q) pre([&] { return q > 0; }()); }; // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int DifferDefaultOrWritten::f(const T q) pre([&q] { return q > 0; }()) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferParameter { template <class T> int f(const T q) pre([&](auto a) { return a + q > 0; }(1)); }; // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int DifferParameter::f(const T q) pre([&](int a) { return a + q > 0; }(1)) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferResult { template <class T> int f(const T q) post(r : [&](int a) { return a + r > 0; }(1)); }; // expected-note {{contract previously specified with a non-equivalent condition}}
template <class T> int DifferResult::f(const T q) post(r : [&](int a) { return a - r > 0; }(1)) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}
struct DifferTerse { int f(const auto q) pre([&](auto a) { return a + q > 0; }(1)); }; // expected-note {{contract previously specified with a non-equivalent condition}}
int DifferTerse::f(const auto q) pre([&](auto a) { return a - q > 0; }(1)) { return q; } // expected-error {{method out-of-line definition differs in contract specifier sequence}} expected-note {{in contract specified here}}

// A function with a parameter that is declared 'auto', a generic lambda in the
// specifier that is called with an argument of another type: the template
// parameters of the lambda are one level in, whatever the function is a member
// of, in a namespace, or has a template head of its own.
template <class T> struct TerseOfTemplate {
  int f(const auto q) pre([&](auto a) { return a + q > 0; }(1.5));
  template <class U> int g(const U p, const auto q) pre([&]<class V>(V a) { return a + p + q > 0; }(1.5));
};
template <class T> int TerseOfTemplate<T>::f(const auto q) pre([&](auto a) { return a + q > 0; }(1.5)) { return q; }
template <class T> template <class U> int TerseOfTemplate<T>::g(const U p, const auto q) pre([&]<class V>(V a) { return a + p + q > 0; }(1.5)) { return q; }
namespace TerseNs {
int two(const auto q, const auto r) pre([&](auto a) { return a + q + r > 0; }(1.5));
}
int TerseNs::two(const auto q, const auto r) pre([&](auto a) { return a + q + r > 0; }(1.5)) { return q; }
int terse_nested(const auto q) pre([&](auto a) { return [&](auto b) { return a + b + q > 0; }(2.5); }(1.5)) { return q; }
int terse_use() {
  return TerseOfTemplate<int>().f(1) + TerseOfTemplate<int>().g(1, 2) + TerseNs::two(1, 2) + terse_nested(1);
}
