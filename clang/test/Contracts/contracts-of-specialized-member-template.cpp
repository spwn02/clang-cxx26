// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [temp.expl.spec]p12: the function-contract-specifiers of a template have no
// effect on an explicit specialization, also of a member that is a template
// itself. It has those of its own first declaration.

template <class T> struct A {
  template <class U> constexpr int with(U u) pre(u > 0); // #primary
  template <class U> constexpr int omits(U u) pre(u > 0);
  template <class U> constexpr int none(U u);
  template <class U> constexpr int later(U u) pre(u > 0);
  template <class U> constexpr int differs(U u) pre(u > 0);
};
template <class T> template <class U> constexpr int A<T>::with(U u) { return u; }

template <> template <class U> constexpr int A<char>::with(U u) pre(u > 5); // #with
template <> template <class U> constexpr int A<char>::with(U v) { return v; }
static_assert(A<char>().with(6) == 6);
static_assert(A<int>().with(1) == 1);
constexpr int e1 = A<char>().with(5); // expected-error {{constexpr variable 'e1' must be initialized by a constant expression}}
// expected-note@-1 {{in call to 'A<char>().with<int>(5)'}}
// expected-error@#with {{contract failed during execution of constexpr function}}
constexpr int e2 = A<int>().with(0); // expected-error {{constexpr variable 'e2' must be initialized by a constant expression}}
// expected-note@-1 {{in call to 'A<int>().with<int>(0)'}}
// expected-error@#primary {{contract failed during execution of constexpr function}}

template <> template <class U> constexpr int A<char>::omits(U u) { return u; }
static_assert(A<char>().omits(-1) == -1);

template <> template <class U> constexpr int A<char>::none(U u) post(r : r > 5) { return u; } // #none
template <> template <> constexpr int A<char>::none<long>(long u) pre(u > 7) { return u; } // #none-long
static_assert(A<char>().none(6) == 6);
static_assert(A<char>().none(8L) == 8);
constexpr int e3 = A<char>().none(5); // expected-error {{constexpr variable 'e3' must be initialized by a constant expression}}
// expected-note@-1 {{in call to 'A<char>().none<int>(5)'}}
// expected-error@#none {{contract failed during execution of constexpr function}}
constexpr int e4 = A<char>().none(6L); // expected-error {{constexpr variable 'e4' must be initialized by a constant expression}}
// expected-note@-1 {{in call to 'A<char>().none<long>(6)'}}
// expected-error@#none-long {{contract failed during execution of constexpr function}}

template <> template <class U> constexpr int A<char>::later(U u); // expected-note {{previously declared without contracts here}}
template <> template <class U> constexpr int A<char>::later(U u) pre(u > 0) { return u; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}

template <> template <class U> constexpr int A<char>::differs(U u) pre(u > 5); // expected-note {{contract previously specified with a non-equivalent condition}}
template <> template <class U> constexpr int A<char>::differs(U u) pre(u > 6) { return u; } // expected-error {{method out-of-line definition differs in contract specifier sequence}}
// expected-note@-1 {{in contract specified here}}
