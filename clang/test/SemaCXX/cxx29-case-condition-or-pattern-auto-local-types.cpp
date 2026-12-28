// RUN: %clang_cc1 -std=c++29 -fsyntax-only -verify %s

// The size of a local class (and of a union, and of an enumeration) of the
// handler of a case condition in a function that is not a template is not known
// where the handler is parsed when a member (a base, the underlying type)
// depends on a name that an or-pattern declares with a placeholder: it is a
// value that depends on the alternative, as the size of a class of a template
// is, so it is not asked for (`static_assert`, an array bound), and a handler
// that is wrong for an alternative is told for it.

struct P { int a, b; };
struct Q { long x; int y; };

int in_static_assert(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    struct S {
      decltype(a) m;
    };
    static_assert(sizeof(S) >= sizeof(int));
    static_assert(alignof(S) >= alignof(int));
    return sizeof(S);
  }
  return 0;
}

int as_array_bound(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    struct S {
      decltype(a) m;
    };
    char bytes[sizeof(S)];
    return sizeof(bytes);
  }
  return 0;
}

int enumerators(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    enum E : decltype(a) { X, Y = 5, Z };
    return Z;
  }
  return 0;
}

int wrong_for_one_alternative(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    struct S {
      decltype(a) m;
    };
    static_assert(sizeof(S) == 8); // expected-error {{static assertion failed due to requirement 'sizeof(S) == 8'}} \
                                   // expected-note {{expression evaluates to '4 == 8'}}
    return sizeof(S);
  }
  return 0;
}
