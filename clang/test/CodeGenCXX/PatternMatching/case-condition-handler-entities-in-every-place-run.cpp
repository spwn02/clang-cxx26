// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// What the handler of a case condition declares is one entity, however many
// copies of the handler the expansion makes for the alternatives of the
// or-pattern: [stmt.dcl] the handler is one statement, so a variable with static
// or thread storage duration, a local class, an enumeration, a union and the
// closure type of a lambda-expression are each one, and a name that is declared
// for each execution (a label, an alias, a structured binding, a variable) is
// the one of the copy that runs. Each entity is declared in the handler of each
// place that copies one: the if, while and for statements, a match, the term
// that follows the pattern, and a case condition in the handler of another one.
// Every function is called three times (with the arguments of the first
// alternative, of the second, and of the first again); a function template that
// is called with the type of the entity counts the calls for each type, so that
// the numbers 1, 2, 3 are those of one type. The values are computed by hand:
//   [0, int v] or [int v, 0] = {0, 7} gives v = 7, and {9, 0} gives v = 9.

#include <stdio.h>

struct P { int a, b; };

// The number of the calls for each type.
template <class T> int id(const T &) {
  static int n = 0;
  return ++n;
}

static int failed = 0;
static void expect(const char *Name, int Place, int Got, int Wanted) {
  if (Got != Wanted) {
    printf("%s in place %d: got %d, expected %d\n", Name, Place, Got, Wanted);
    failed = 1;
  }
}

// The six places of the handler.
#define IN_IF(NAME, ...)                                                       \
  __attribute__((noinline)) int NAME##_if(P p, P q) {                          \
    if (case [0, int v] or [int v, 0] = p) {                                   \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }
#define IN_WHILE(NAME, ...)                                                    \
  __attribute__((noinline)) int NAME##_while(P p, P q) {                       \
    while (case [0, int v] or [int v, 0] = p) {                                \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }
#define IN_FOR(NAME, ...)                                                      \
  __attribute__((noinline)) int NAME##_for(P p, P q) {                         \
    for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {                  \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }
#define IN_MATCH(NAME, ...)                                                    \
  __attribute__((noinline)) int NAME##_match(P p, P q) {                       \
    match (p) {                                                                \
      case [0, int v] or [int v, 0] => {                                       \
        __VA_ARGS__                                                            \
      }                                                                        \
      case _ => return -1;                                                     \
    }                                                                          \
  }
#define IN_CONTINUATION(NAME, ...)                                             \
  __attribute__((noinline)) int NAME##_continuation(P p, P q) {                \
    if (case [0, int v] or [int v, 0] = p and q.a >= 0) {                      \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }
// The handler of the case condition in the handler of another one: for each
// alternative of the outer, one for each alternative of the inner.
#define IN_NESTED(NAME, ...)                                                   \
  __attribute__((noinline)) int NAME##_nested(P p, P q) {                      \
    if (case [0, int v] or [int v, 0] = p) {                                   \
      if (case [1, int w] or [int w, 1] = q) {                                 \
        __VA_ARGS__                                                            \
      }                                                                        \
    }                                                                          \
    return -1;                                                                 \
  }

// The handler of a match arm is not a copy: the code generation emits it for
// each alternative that reaches it, so the address of a label in it is not
// supported (the diagnostic says so), and the entity that takes one is not
// declared in the arm.
#define ENTITY_OUTSIDE_MATCH(NAME, FIRST, SECOND, THIRD, ...)                  \
  IN_IF(NAME, __VA_ARGS__)                                                     \
  IN_WHILE(NAME, __VA_ARGS__)                                                  \
  IN_FOR(NAME, __VA_ARGS__)                                                    \
  IN_CONTINUATION(NAME, __VA_ARGS__)                                           \
  IN_NESTED(NAME, __VA_ARGS__)                                                 \
  static void check_##NAME(P first, P second, P inner) {                       \
    expect(#NAME, 0, NAME##_if(first, inner), FIRST);                          \
    expect(#NAME, 0, NAME##_if(second, inner), SECOND);                        \
    expect(#NAME, 0, NAME##_if(first, inner), THIRD);                          \
    expect(#NAME, 1, NAME##_while(first, inner), FIRST);                       \
    expect(#NAME, 1, NAME##_while(second, inner), SECOND);                     \
    expect(#NAME, 1, NAME##_while(first, inner), THIRD);                       \
    expect(#NAME, 2, NAME##_for(first, inner), FIRST);                         \
    expect(#NAME, 2, NAME##_for(second, inner), SECOND);                       \
    expect(#NAME, 2, NAME##_for(first, inner), THIRD);                         \
    expect(#NAME, 4, NAME##_continuation(first, inner), FIRST);                \
    expect(#NAME, 4, NAME##_continuation(second, inner), SECOND);              \
    expect(#NAME, 4, NAME##_continuation(first, inner), THIRD);                \
    expect(#NAME, 5, NAME##_nested(first, inner), FIRST);                      \
    expect(#NAME, 5, NAME##_nested(second, inner), SECOND);                    \
    expect(#NAME, 5, NAME##_nested(first, inner), THIRD);                      \
  }

#define ENTITY(NAME, FIRST, SECOND, THIRD, ...)                                \
  ENTITY_OUTSIDE_MATCH(NAME, FIRST, SECOND, THIRD, __VA_ARGS__)                \
  IN_MATCH(NAME, __VA_ARGS__)                                                  \
  static void check_match_##NAME(P first, P second, P inner) {                 \
    expect(#NAME, 3, NAME##_match(first, inner), FIRST);                       \
    expect(#NAME, 3, NAME##_match(second, inner), SECOND);                     \
    expect(#NAME, 3, NAME##_match(first, inner), THIRD);                       \
  }

// A variable with static storage duration.
ENTITY(static_local, 1, 2, 3, static int n = 0; return ++n;)

// A variable with thread storage duration.
ENTITY(thread_local_variable, 1, 2, 3, thread_local int n = 0; return ++n;)

// A local class: one type, and a member function of it that is one function.
ENTITY(local_class, 1, 2, 3, struct L { int x; }; return id(L{v});)
ENTITY(local_class_member, 1, 2, 3,
       struct M {
         int f() {
           static int n = 0;
           return ++n;
         }
       };
       return M().f();)

// An enumeration, and a union.
ENTITY(local_enum, 1, 2, 3, enum E { K = 3 }; return id(K);)
ENTITY(local_union, 1, 2, 3, union U { int a; char c; }; return id(U{v});)

// The closure type of a lambda-expression, and what it captures (the value of
// the copy that runs).
ENTITY(closure_type, 1, 2, 3, auto l = [v] { return v; }; return id(l);)
ENTITY(closure_captures, 107, 209, 307,
       auto l = [v] { return v; };
       return id(l) * 100 + l();)

// A generic lambda: one call operator template, with one specialization for
// each type of the arguments, and so one variable of that specialization.
ENTITY(generic_lambda, 12, 34, 56,
       auto g = [](auto x) {
         static int n = 0;
         return ++n + x * 0;
       };
       return g(1) * 10 + g(2);)

// An expansion statement: one variable for each iteration, shared by the
// copies.
ENTITY(expansion_statement, 3, 6, 9,
       int r = 0;
       template for (auto x : {1, 2}) {
         static int n = 0;
         r += ++n * x;
       }
       return r;)

// A label, the address of one, an alias, a structured binding.
ENTITY(label, 14, 18, 14, goto done; return -5; done: return v * 2;)
ENTITY_OUTSIDE_MATCH(address_of_label, 10, 20, 10,
       void *targets[] = {&&first, &&second};
       goto *targets[v == 7 ? 0 : 1];
       first: return 10;
       second: return 20;)
ENTITY(alias, 8, 10, 8, using T = decltype(v); T x = v + 1; return x;)
ENTITY(structured_binding, 708, 910, 708,
       auto [x, y] = P{v, v + 1};
       return x * 100 + y;)

int main() {
  P first = {0, 7}, second = {9, 0}, inner = {1, 4};
  check_static_local(first, second, inner);
  check_match_static_local(first, second, inner);
  check_thread_local_variable(first, second, inner);
  check_match_thread_local_variable(first, second, inner);
  check_local_class(first, second, inner);
  check_match_local_class(first, second, inner);
  check_local_class_member(first, second, inner);
  check_match_local_class_member(first, second, inner);
  check_local_enum(first, second, inner);
  check_match_local_enum(first, second, inner);
  check_local_union(first, second, inner);
  check_match_local_union(first, second, inner);
  check_closure_type(first, second, inner);
  check_match_closure_type(first, second, inner);
  check_closure_captures(first, second, inner);
  check_match_closure_captures(first, second, inner);
  check_generic_lambda(first, second, inner);
  check_match_generic_lambda(first, second, inner);
  check_expansion_statement(first, second, inner);
  check_match_expansion_statement(first, second, inner);
  check_label(first, second, inner);
  check_match_label(first, second, inner);
  check_address_of_label(first, second, inner);
  check_alias(first, second, inner);
  check_match_alias(first, second, inner);
  check_structured_binding(first, second, inner);
  check_match_structured_binding(first, second, inner);
  return failed;
}
