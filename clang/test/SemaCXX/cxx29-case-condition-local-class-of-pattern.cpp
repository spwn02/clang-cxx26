// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// A class or an enumeration of the handler of a case condition that names what
// an alternative of the pattern declares with a placeholder is checked for each
// type that the name gets, and an error in it is told once however many
// alternatives have it. It is not checked before: its members have no type.

struct Q { int x; long y; };
struct P { int a, b; };

// An error that does not depend on the type of the name.
long undeclared(Q q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { decltype(v) m; long g() { return undefined_name + m; } }; // expected-error {{use of undeclared identifier 'undefined_name'}}
    return S{v}.g();
  }
  return -1;
}
long redeclared(Q q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { decltype(v) m; int m; }; // expected-error {{duplicate member 'm'}} expected-note {{previous declaration is here}}
    return sizeof(S);
  }
  return -1;
}
long enumerator(Q q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    enum E : decltype(v) { a = 1, a = 2 }; // expected-error {{redefinition of enumerator 'a'}} expected-note {{previous definition is here}}
    return sizeof(E);
  }
  return -1;
}

// An error that depends on the type: only the alternative that has it.
long asserted(Q q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { static_assert(sizeof(decltype(v)) == 4, "int only"); decltype(v) m; }; // expected-error {{static assertion failed due to requirement 'sizeof(long) == 4': int only}} expected-note {{in instantiation of member class 'S' requested here}} expected-note {{expression evaluates to '8 == 4'}}
    return sizeof(S);
  }
  return -1;
}

// What is not an error is none.
long fine(Q q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { decltype(v) m; };
    enum { K = sizeof(v) };
    enum class E : decltype(v) { X = 3 };
    static_assert(sizeof(S) == K);
    static_assert(sizeof(E) == K);
    int z[K];
    static_assert(sizeof(z) == K * sizeof(int));
    constexpr S s{4};
    static_assert(s.m == 4);
    return sizeof(S) + sizeof(z);
  }
  return -1;
}
// The value of a name that is not a constant is not one in a class of the copy.
long constant(P p) {
  if (case [auto v, 0] or [0, auto v] = p) {
    struct S { decltype(v) m; constexpr S(decltype(v) a) : m(a) {} };
    constexpr S s{1};
    constexpr S t{v}; // expected-error {{constexpr variable 't' must be initialized by a constant expression}} expected-note {{read of non-const variable 'v' is not allowed in a constant expression}} expected-note@-3 {{declared here}}
    return s.m + t.m;
  }
  return -1;
}

// The function that is a template has the class of its own for each
// specialization, and told the errors as it did.
template <class T> long tundeclared(T q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { decltype(v) m; long g() { return undefined_name + m; } }; // expected-error {{use of undeclared identifier 'undefined_name'}}
    return S{v}.g();
  }
  return -1;
}
template <class T> long tredeclared(T q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { decltype(v) m; int m; }; // expected-error {{duplicate member 'm'}} expected-note {{previous declaration is here}}
    return sizeof(S);
  }
  return -1;
}
template <class T> long tasserted(T q) {
  if (case [auto v, 0] or [0, auto v] = q) {
    struct S { static_assert(sizeof(decltype(v)) == 4, "int only"); decltype(v) m; }; // expected-error {{static assertion failed due to requirement 'sizeof(long) == 4': int only}} expected-note {{in instantiation of member class 'S' requested here}} expected-note {{expression evaluates to '8 == 4'}}
    return sizeof(S);
  }
  return -1;
}
long calls() { return tundeclared(Q{1, 0}) + tredeclared(Q{1, 0}) + tasserted(Q{0, 1}); } // expected-note {{in instantiation of function template specialization 'tasserted<Q>' requested here}}
