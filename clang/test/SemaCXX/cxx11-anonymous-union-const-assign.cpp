// RUN: %clang_cc1 -std=c++11 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++20 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++26 -fsyntax-only -verify %s
// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [class.copy.assign]: the members of an anonymous union count like those of the
// class around it.

#define ASSIGNABLE(T, Value)                                                   \
  static_assert(__is_assignable(T &, const T &) == Value, "");                 \
  static_assert(__is_assignable(T &, T &&) == Value, "")

struct Implicit { union { const int n; }; }; // expected-note 2{{copy assignment operator of 'Implicit' is implicitly deleted because field 'n' is of const-qualified type 'const int'}}
ASSIGNABLE(Implicit, false);
void copy(Implicit &a, const Implicit &b) { a = b; } // expected-error {{object of type 'Implicit' cannot be assigned because its copy assignment operator is implicitly deleted}}
void move(Implicit &a, Implicit &&b) { a = static_cast<Implicit &&>(b); } // expected-error {{object of type 'Implicit' cannot be assigned because its copy assignment operator is implicitly deleted}}

struct Defaulted {
  union { int m; const int n; }; // expected-note {{copy assignment operator of 'Defaulted' is implicitly deleted because field 'n' is of const-qualified type 'const int'}} expected-note {{move assignment operator of 'Defaulted' is implicitly deleted because field 'n' is of const-qualified type 'const int'}}
  Defaulted &operator=(const Defaulted &) = default; // expected-warning {{explicitly defaulted copy assignment operator is implicitly deleted}} expected-note {{replace 'default' with 'delete'}}
  Defaulted &operator=(Defaulted &&) = default; // expected-warning {{explicitly defaulted move assignment operator is implicitly deleted}} expected-note {{replace 'default' with 'delete'}}
};
ASSIGNABLE(Defaulted, false);

struct Several { int before; union { char c; double d; const long n; }; };
ASSIGNABLE(Several, false);
struct Array { union { const int n[2]; char c; }; };
ASSIGNABLE(Array, false);
struct Pointer { union { int *const n; char c; }; };
ASSIGNABLE(Pointer, false);
struct InStruct { union { struct { const int n; }; char c; }; };
ASSIGNABLE(InStruct, false);
struct InUnion { union { union { const int n; char c; }; int i; }; };
ASSIGNABLE(InUnion, false);
struct UnionInStruct { struct { union { const int n; char c; }; }; };
ASSIGNABLE(UnionInStruct, false);
struct Derived : Implicit {};
ASSIGNABLE(Derived, false);
struct Member { Implicit i; };
ASSIGNABLE(Member, false);

struct Mutable { union { int n; char c; const int *p; }; };
ASSIGNABLE(Mutable, true);
struct UnnamedBitField { union { int n; int : 3; }; };
ASSIGNABLE(UnnamedBitField, true);
struct UserProvided { union { const int n; }; UserProvided &operator=(const UserProvided &); };
ASSIGNABLE(UserProvided, true);

struct Direct { const int n; };
ASSIGNABLE(Direct, false);
union Named { const int n; };
ASSIGNABLE(Named, false);

template <class T> struct Option { bool engaged; union { T value; char none; }; };
ASSIGNABLE(Option<int>, true);
ASSIGNABLE(Option<const int>, false);
ASSIGNABLE(Option<int *const>, false);
ASSIGNABLE(Option<Mutable>, true);
ASSIGNABLE(Option<Implicit>, false);

// Copies are still possible.
static_assert(__is_constructible(Implicit, const Implicit &) && __is_trivially_copyable(Implicit), "");
static_assert(__is_trivially_copyable(Option<const int>), "");

#if __cplusplus >= 202002L
template <class T> concept Assignable = requires(T &a, const T &b) { a = b; };
static_assert(!Assignable<Implicit> && !Assignable<Defaulted> && !Assignable<Option<const int>>);
static_assert(Assignable<Mutable> && Assignable<Option<int>>);
#endif
