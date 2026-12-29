// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// [enum.udecl]p1: a using-enum-declaration shall not name a dependent type. In
// a function that is not a template, the local enumeration of the handler of a
// case condition is not one, also where an alternative declares a name with a
// placeholder, whose type is known when the condition is expanded only.

struct P { int a, b; };
struct Q { long a; int b; };

int placeholder(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    enum class E { K = 3, L };
    using enum E;
    static_assert((int)L == 4 and (int)K == 3);
    return (int)L;
  }
  return 0;
}

// The enumeration has another type for each alternative.
int other_types(Q p) {
  return match (p) {
    case [0, auto v] or [auto v, 0] => do {
      enum class E : decltype(v) { K = sizeof(v), L };
      using enum E;
      struct A {
        using enum E;
        E e = L;
      };
      static_assert((int)L == sizeof(v) + 1 and sizeof(K) == sizeof(v));
      static_assert(sizeof(A) == sizeof(v) and A::K == K);
      do_return (int)L;
    };
    case _ => 0;
  };
}

// The names are hidden and conflict as they do in any other block.
int names(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    enum class E { K = 3, L }; // expected-note {{target of using declaration}}
    int K = 1; // expected-note {{conflicting declaration}}
    {
      using enum E;
      static_assert((int)K == 3);
    }
    using enum E; // expected-error {{target of using declaration conflicts with declaration already in scope}}
    return K;
  }
  return 0;
}

int not_an_enumeration(P p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    using T = decltype(v);
    using enum T; // expected-error {{using-enum cannot name a dependent type}}
    return 0;
  }
  return 0;
}

template <class T> int in_template(T p) {
  if (case [0, auto v] or [auto v, 0] = p) {
    enum class E { K = 3, L };
    using enum E; // expected-error {{using-enum cannot name a dependent type}}
    return 0;
  }
  return 0;
}
int use = in_template(P{});
