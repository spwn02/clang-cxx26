// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The closure type of a lambda-expression of the handler of an expanded case
// condition is one type, whatever the number of the alternatives that have a
// copy of the handler ([expr.prim.lambda]: the lambda-expression has one
// closure type; [stmt.dcl]: the handler is one statement). So the variable with
// static storage duration that the lambda declares is one (a member of the call
// operator), the type of a variable that the handler declares with the lambda
// is the type that a local class, a template argument, and the return type of
// the function name, and the copies that give the names that the lambda uses
// the same type have the same closure type (the copies that do not are
// another type, one for each type). The values are computed by hand.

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

// The variable of a lambda that the handler names: 1 2 3, whichever alternative
// matches.
__attribute__((noinline)) int named_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [] {
      static int n = 0;
      return ++n;
    };
    return l();
  }
  return -1;
}

// A generic lambda that is called at once: one call operator template, and one
// specialization of it, so one variable.
__attribute__((noinline)) int generic_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [](auto x) {
      static int n = 0;
      return ++n + 0 * (int)sizeof(x);
    }(1);
  return -1;
}

// What the lambda captures is the one of the copy.
__attribute__((noinline)) int capturing_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto l = [v] {
      static int n = 0;
      return v * 10 + ++n;
    };
    return l();
  }
  return -1;
}

// A member of a local class that has the type of the variable.
__attribute__((noinline)) int member_of_closure_type(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto a = [v] { return v; };
    struct S {
      decltype(a) q;
    } s{a};
    return s.q();
  }
  return -1;
}

template <class C> struct Box {
  C c;
  int n() { return c(); }
};

// A template argument that is a closure type of the handler.
__attribute__((noinline)) int closure_as_template_argument(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    Box<decltype([] { return 3; })> m;
    return m.n() + v;
  }
  return -1;
}

// The return type of the function is deduced from the lambda that each copy
// returns: one type.
__attribute__((noinline)) auto returned_lambda(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [v] { return v; };
  __builtin_trap();
}

__attribute__((noinline)) int match_arm(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] => [v] {
      static int n = 0;
      return v + ++n;
    }();
    case _ => -1;
  };
}

__attribute__((noinline)) int while_handler(P p) {
  while (case [0, int v] or [int v, 0] = p) {
    auto l = [] {
      static int n = 0;
      return ++n;
    };
    return l();
  }
  return -1;
}

__attribute__((noinline)) int continuation(P p) {
  if (case [0, int v] or [int v, 0] = p and [] {
        static int n = 0;
        return ++n;
      }() > 0)
    return v;
  return -1;
}

// The handler of a case condition in the handler of another.
__attribute__((noinline)) int nested(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int w] or [int w, 1] = q) {
      auto l = [] {
        static int n = 0;
        return ++n;
      };
      return l();
    }
  }
  return -1;
}

// The alternatives that declare a name with a placeholder give it a type each:
// the copies with the same type have the same closure type, the others another.
__attribute__((noinline)) int placeholder_same_type(P p) {
  if (case [auto a, 2] or [3, auto a] = p) {
    auto l = [a] {
      static int n = 0;
      return a + ++n;
    };
    return l();
  }
  return -1;
}

struct Q { long x; int y; };

__attribute__((noinline)) int placeholder_other_types(Q q) {
  if (case [auto a, 1] or [2, auto a] = q) {
    auto l = [a] {
      static int n = 0;
      return (int)a + ++n;
    };
    return l();
  }
  return -1;
}

int main() {
  EXPECT("named 0,1", named_lambda({0, 1}), 1);
  EXPECT("named 1,0", named_lambda({1, 0}), 2);
  EXPECT("named 0,1 again", named_lambda({0, 1}), 3);

  EXPECT("generic 0,1", generic_lambda({0, 1}), 1);
  EXPECT("generic 1,0", generic_lambda({1, 0}), 2);
  EXPECT("generic 0,1 again", generic_lambda({0, 1}), 3);

  EXPECT("capturing 0,5", capturing_lambda({0, 5}), 51);
  EXPECT("capturing 7,0", capturing_lambda({7, 0}), 72);
  EXPECT("capturing 0,5 again", capturing_lambda({0, 5}), 53);

  EXPECT("member 0,5", member_of_closure_type({0, 5}), 5);
  EXPECT("member 7,0", member_of_closure_type({7, 0}), 7);

  EXPECT("template argument 0,5", closure_as_template_argument({0, 5}), 8);
  EXPECT("template argument 7,0", closure_as_template_argument({7, 0}), 10);

  EXPECT("returned 0,5", returned_lambda({0, 5})(), 5);
  EXPECT("returned 7,0", returned_lambda({7, 0})(), 7);

  EXPECT("match 0,5", match_arm({0, 5}), 6);
  EXPECT("match 7,0", match_arm({7, 0}), 9);
  EXPECT("match 0,5 again", match_arm({0, 5}), 8);

  EXPECT("while 0,1", while_handler({0, 1}), 1);
  EXPECT("while 1,0", while_handler({1, 0}), 2);

  EXPECT("continuation 0,5", continuation({0, 5}), 5);
  EXPECT("continuation 7,0", continuation({7, 0}), 7);

  EXPECT("nested 0,1 / 1,4", nested({0, 1}, {1, 4}), 1);
  EXPECT("nested 1,0 / 4,1", nested({1, 0}, {4, 1}), 2);
  EXPECT("nested 0,1 / 4,1", nested({0, 1}, {4, 1}), 3);

  EXPECT("placeholder 7,2", placeholder_same_type({7, 2}), 8);
  EXPECT("placeholder 3,9", placeholder_same_type({3, 9}), 11);
  EXPECT("placeholder 7,2 again", placeholder_same_type({7, 2}), 10);

  EXPECT("other types 5,1", placeholder_other_types({5, 1}), 6);
  EXPECT("other types 2,9", placeholder_other_types({2, 9}), 10);
  EXPECT("other types 5,1 again", placeholder_other_types({5, 1}), 7);
  EXPECT("other types 2,9 again", placeholder_other_types({2, 9}), 11);
  if (failed)
    return 1;
  puts("ok");
  return 0;
}
