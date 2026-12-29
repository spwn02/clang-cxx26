// The places of the handler of a case condition, for the tests of what a
// handler declares. HANDLER(NAME, VALUE, CODE) makes a function with CODE as
// the handler for each place, and one with the same code as the body of a
// function without a case condition. CODE names `v`, the value that the pattern
// gives, and returns an int.
//
// The functions are called for {0, 7}, {9, 0} and {0, 8}: the first
// alternative, the second, and the first again. VALUE is what the code returns,
// in terms of `V` (7, 9, 8) and of `N`, the calls of the code so far (1, 2, 3):
// what the handler declares is one entity, however many copies of the handler
// there are. In the place `types`, the alternatives give `v` two types (int and
// long; `Long` tells the second). What names the type of `v` is another entity
// for each of them there: `D` is the calls of the code with the type of `v` so
// far (1, 1, 2 there, and `N` in the other places).

#include <stdio.h>

struct P { int a, b; };
struct Q { long a; int b; };

// The number of the calls for each type.
template <class T> int id(const T &) {
  static int n = 0;
  return ++n;
}

static int failed = 0;
static void expect(const char *Name, const char *Place, int Got, int Wanted) {
  if (Got != Wanted) {
    printf("%s in %s: got %d, expected %d\n", Name, Place, Got, Wanted);
    failed = 1;
  }
}

#define CALLS(NAME, PLACE, T, SECOND, THIRD, ...)                              \
  {                                                                            \
    T Arguments[] = {{0, 7}, {9, 0}, {0, 8}};                                  \
    int Numbers[] = {1, SECOND, THIRD};                                        \
    for (int I = 0; I < 3; ++I) {                                              \
      T Argument = Arguments[I];                                               \
      int V = Argument.a ? Argument.a : Argument.b, N = I + 1, D = Numbers[I]; \
      bool Long = Argument.a && sizeof(Argument.a) > sizeof(int);              \
      expect(#NAME, #PLACE, NAME##_##PLACE(Argument), (__VA_ARGS__));          \
    }                                                                          \
  }

#define HANDLER_OF_ONE_TYPE(NAME, VALUE, ...)                                  \
  /* No case condition. */                                                     \
  int NAME##_body(int v) { __VA_ARGS__ }                                       \
  int NAME##_function(P p) {                                                   \
    return p.a == 0 ? NAME##_body(p.b) : NAME##_body(p.a);                     \
  }                                                                            \
  /* One alternative. */                                                       \
  int NAME##_single(P p) {                                                     \
    P q = {0, p.a + p.b};                                                      \
    if (case [0, auto v] = q) {                                                \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }                                                                            \
  int NAME##_if(P p) {                                                         \
    if (case [0, int v] or [int v, 0] = p) {                                   \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }                                                                            \
  int NAME##_auto(P p) {                                                       \
    while (case [0, auto v] or [auto v, 0] = p) {                              \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }                                                                            \
  int NAME##_match(P p) {                                                      \
    match (p) {                                                                \
      case [0, int v] or [int v, 0] => {                                       \
        __VA_ARGS__                                                            \
      }                                                                        \
      case _ => return -1;                                                     \
    }                                                                          \
  }                                                                            \
  template <class Subject> int NAME##_in_template(Subject p) {                 \
    if (case [0, int v] or [int v, 0] = p) {                                   \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }                                                                            \
  int NAME##_template(P p) { return NAME##_in_template(p); }                   \
  int NAME##_lambda(P p) {                                                     \
    return [](auto p) {                                                        \
      if (case [0, auto v] or [auto v, 0] = p) {                               \
        __VA_ARGS__                                                            \
      }                                                                        \
      return -1;                                                               \
    }(p);                                                                      \
  }                                                                            \
  /* Each iteration declares its own entities, and returns the same. */        \
  int NAME##_iteration(P p) {                                                  \
    int Results[2];                                                            \
    template for (constexpr int i : {0, 1}) {                                  \
      Results[i] = [&] {                                                       \
        if (case [0, int v] or [int v, 0] = p) {                               \
          __VA_ARGS__                                                          \
        }                                                                      \
        return -1;                                                             \
      }();                                                                     \
    }                                                                          \
    return Results[0] == Results[1] ? Results[0] : -2;                         \
  }                                                                            \
  /* In the handler of another condition. */                                   \
  int NAME##_nested(P p) {                                                     \
    P q = {1, p.b};                                                            \
    if (case [1, auto w] or [auto w, 1] = q) {                                 \
      if (case [0, int v] or [int v, 0] = p) {                                 \
        __VA_ARGS__                                                            \
      }                                                                        \
    }                                                                          \
    return -1;                                                                 \
  }                                                                            \
  static void NAME##_check_one_type() {                                        \
    CALLS(NAME, function, P, 2, 3, VALUE)                                      \
    CALLS(NAME, single, P, 2, 3, VALUE)                                        \
    CALLS(NAME, if, P, 2, 3, VALUE)                                            \
    CALLS(NAME, auto, P, 2, 3, VALUE)                                          \
    CALLS(NAME, match, P, 2, 3, VALUE)                                         \
    CALLS(NAME, template, P, 2, 3, VALUE)                                      \
    CALLS(NAME, lambda, P, 2, 3, VALUE)                                        \
    CALLS(NAME, iteration, P, 2, 3, VALUE)                                     \
    CALLS(NAME, nested, P, 2, 3, VALUE)                                        \
  }

#define HANDLER(NAME, VALUE, ...)                                              \
  HANDLER_OF_ONE_TYPE(NAME, VALUE, __VA_ARGS__)                                \
  int NAME##_types(Q p) {                                                      \
    if (case [0, auto v] or [auto v, 0] = p) {                                 \
      __VA_ARGS__                                                              \
    }                                                                          \
    return -1;                                                                 \
  }                                                                            \
  static void NAME##_check() {                                                 \
    NAME##_check_one_type();                                                   \
    CALLS(NAME, types, Q, 1, 2, VALUE)                                         \
  }
