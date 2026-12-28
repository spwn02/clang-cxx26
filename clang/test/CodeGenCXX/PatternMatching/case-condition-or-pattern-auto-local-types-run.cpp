// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A local class, union and enumeration of the handler of a case condition in a
// function that is not a template, that name a variable that an or-pattern
// declares with a placeholder (`auto a`): the type of the variable is the one
// that the alternative selected deduces, so the layout of the class is not known
// until the handler is expanded for the alternative (the size of the class was
// asked for where it was parsed, which crashed), and the class is the one that
// has the type of the alternative (the class that was parsed has a member of a
// type that is not known). The copies that give the name the same type have the
// same class. The values are computed by hand.

#include <stdio.h>

static int failed = 0;
#define EXPECT(NAME, CALL, VALUE)                                             \
  do {                                                                        \
    int Got = (CALL);                                                         \
    if (Got != (VALUE)) {                                                     \
      printf("%s: got %d, expected %d\n", NAME, Got, (VALUE));                \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

struct P { int a, b; };
struct Q { long x; int y; };

__attribute__((noinline)) int class_size(P v) {
  if (case [auto a, 3] or [3, auto a] = v) {
    struct S {
      decltype(a) m;
    };
    return sizeof(S);
  }
  return 0;
}

__attribute__((noinline)) int class_size_other_types(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    struct S {
      decltype(a) m;
    };
    return sizeof(S);
  }
  return 0;
}

__attribute__((noinline)) int union_size(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    union U {
      decltype(a) m;
      char c;
    };
    return sizeof(U);
  }
  return 0;
}

__attribute__((noinline)) int enum_with_underlying_type(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    enum E : decltype(a) { X = 1, Y };
    return sizeof(E) * 10 + Y;
  }
  return 0;
}

// The enumerator that has a value written is looked up in the enumeration of the
// copy too.
__attribute__((noinline)) int enumerator_with_a_value(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    enum E : decltype(a) { X = 1 };
    return sizeof(E) * 10 + X;
  }
  return 0;
}

__attribute__((noinline)) int array_bound(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    struct S {
      char bytes[sizeof(a)];
    };
    return sizeof(S);
  }
  return 0;
}

__attribute__((noinline)) int member_of_the_type(P v) {
  if (case [auto a, 3] or [3, auto a] = v) {
    struct S {
      decltype(a) m;
    } s{a};
    return s.m;
  }
  return 0;
}

__attribute__((noinline)) int member_function(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    struct S {
      int size() { return sizeof(decltype(a)); }
    };
    return S().size();
  }
  return 0;
}

__attribute__((noinline)) int base_class(P v) {
  if (case [auto a, 3] or [3, auto a] = v) {
    struct B {
      decltype(a) m;
    };
    struct D : B {};
    return sizeof(D) + 100;
  }
  return 0;
}

int main() {
  // {7,3}: the first alternative, a is 7 (int); {3,9}: the second, a is 9.
  EXPECT("class 7,3", class_size({7, 3}), 4);
  EXPECT("class 3,9", class_size({3, 9}), 4);
  // {5,1}: the first alternative, a is 5 (long); {2,9}: the second, a is 9 (int).
  EXPECT("class other 5,1", class_size_other_types({5, 1}), 8);
  EXPECT("class other 2,9", class_size_other_types({2, 9}), 4);
  EXPECT("union 5,1", union_size({5, 1}), 8);
  EXPECT("union 2,9", union_size({2, 9}), 4);
  EXPECT("enum 5,1", enum_with_underlying_type({5, 1}), 82);
  EXPECT("enum 2,9", enum_with_underlying_type({2, 9}), 42);
  EXPECT("enumerator 5,1", enumerator_with_a_value({5, 1}), 81);
  EXPECT("enumerator 2,9", enumerator_with_a_value({2, 9}), 41);
  EXPECT("array 5,1", array_bound({5, 1}), 8);
  EXPECT("array 2,9", array_bound({2, 9}), 4);
  EXPECT("member 7,3", member_of_the_type({7, 3}), 7);
  EXPECT("member 3,9", member_of_the_type({3, 9}), 9);
  EXPECT("function 5,1", member_function({5, 1}), 8);
  EXPECT("function 2,9", member_function({2, 9}), 4);
  EXPECT("base 7,3", base_class({7, 3}), 104);
  EXPECT("base 3,9", base_class({3, 9}), 104);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
