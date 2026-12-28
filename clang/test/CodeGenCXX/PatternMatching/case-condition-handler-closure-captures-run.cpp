// RUN: %clangxx -std=c++29 -O0 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// The closure type of a lambda-expression of the handler of an expanded case
// condition is shared by the copies of the handler that name the same types
// (see case-condition-handler-closure-type-shared-run.cpp), and a lambda that
// is used still takes what it captures from the copy that runs: each function
// is run with the arguments that select the first alternative and the arguments
// that select the second one, and every capture (by copy, by reference, by a
// default, by an initializer, of a lambda in a lambda, of a lambda of the
// condition, one that is called after the handler) has a different value for
// each alternative. The values are computed by hand:
//   [0, int v] or [int v, 0] = {0, 7} gives v = 7 (the first alternative), and
//   {9, 0} gives v = 9 (the second one).

#include <new>
#include <stdio.h>

static int failed = 0;
#define EXPECT(NAME, FIRST, SECOND, FIRST_VALUE, SECOND_VALUE)                \
  do {                                                                        \
    int One = (FIRST), Two = (SECOND);                                        \
    if (One != (FIRST_VALUE) || Two != (SECOND_VALUE)) {                      \
      printf("%s: got %d %d, expected %d %d\n", NAME, One, Two,               \
             (int)(FIRST_VALUE), (int)(SECOND_VALUE));                        \
      failed = 1;                                                             \
    }                                                                         \
  } while (0)

struct P { int a, b; };

// The arguments are read through volatile objects: nothing is folded away.
__attribute__((noinline)) static P ld(int a, int b) {
  volatile int x = a, y = b;
  return P{x, y};
}

__attribute__((noinline)) int by_copy(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [v] { return v * 2; }();
  return -1;
}

__attribute__((noinline)) int by_reference(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [&v] { return v + 1; }();
  return -1;
}

__attribute__((noinline)) int by_reference_changed(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [&v] { return v; };
    v += 100;
    return g();
  }
  return -1;
}

__attribute__((noinline)) int default_reference(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int k = 5;
    return [&] { return v + k; }();
  }
  return -1;
}

__attribute__((noinline)) int default_copy(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int k = 5;
    return [=] { return v - k; }();
  }
  return -1;
}

__attribute__((noinline)) int initializer(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [w = v * 3] { return w; }();
  return -1;
}

__attribute__((noinline)) int initializer_reference(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [&w = v] { return w + 1; }();
  return -1;
}

__attribute__((noinline)) int mutable_state(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [v]() mutable { return ++v; };
    g();
    return g();
  }
  return -1;
}

__attribute__((noinline)) int nested_copy(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [v] { return [v] { return v + 100; }(); }();
  return -1;
}

__attribute__((noinline)) int nested_reference(P p) {
  if (case [0, int v] or [int v, 0] = p) {
    int k = 5;
    return [&] { return [&] { return v * k; }(); }();
  }
  return -1;
}

__attribute__((noinline)) int nested_mixed(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [v] { return [&] { return v + 1000; }(); }();
  return -1;
}

__attribute__((noinline)) int generic(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [v](auto x) { return v + x; }(1) + [&](auto x) { return v * x; }(2);
  return -1;
}

// The lambda of the condition, after the case condition.
__attribute__((noinline)) int in_condition(P p) {
  if (case [0, int v] or [int v, 0] = p && [v] { return v; }() > 8)
    return 1;
  return 0;
}

__attribute__((noinline)) int in_condition_reference(P p) {
  if (case [0, int v] or [int v, 0] = p && [&] { return v; }() > 8)
    return 1;
  return 0;
}

// A type-erased holder (nothing but what the language gives is used) for the
// lambda that is called after the handler.
struct Fn {
  int (*call)(void *) = nullptr;
  alignas(8) char buffer[64];
  template <class F> Fn &operator=(F f) {
    static_assert(sizeof(F) <= sizeof(buffer));
    new (buffer) F(f);
    call = [](void *p) { return (*static_cast<F *>(p))(); };
    return *this;
  }
  int operator()() { return call(buffer); }
};

__attribute__((noinline)) int stored_after_handler(P p) {
  Fn out;
  if (case [0, int v] or [int v, 0] = p)
    out = [v] { return v * 3; };
  return out();
}

__attribute__((noinline)) int stored_default_after_handler(P p) {
  Fn out;
  if (case [0, int v] or [int v, 0] = p) {
    int k = 4;
    out = [=] { return v + k; };
  }
  return out();
}

__attribute__((noinline)) auto returned_after_handler(P p) {
  if (case [0, int v] or [int v, 0] = p)
    return [v] { return v * 3; };
  __builtin_trap();
}

__attribute__((noinline)) int while_handler(P p) {
  int n = 0;
  while (case [0, int v] or [int v, 0] = p) {
    auto g = [&] { return v + 1; };
    n += g();
    break;
  }
  return n;
}

__attribute__((noinline)) int for_handler(P p) {
  for (int i = 0; case [0, int v] or [int v, 0] = p; ++i) {
    auto g = [v] { return v + 1; };
    return g();
  }
  return -1;
}

__attribute__((noinline)) int match_arm(P p) {
  return match (p) {
    case [0, int v] or [int v, 0] => [v] { return v + 1; }();
    case _ => -1;
  };
}

// A case condition that has a lambda in the handler of another one: the
// handler of the inner one is expanded for each of its candidates in each copy
// of the handler of the outer one.
__attribute__((noinline)) int nested_handler(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    if (case [1, int x] or [int x, 1] = q)
      return [&] { return v * 100 + x; }();
  }
  return -1;
}

__attribute__((noinline)) int case_condition_in_lambda(P p, P q) {
  if (case [0, int v] or [int v, 0] = p) {
    auto g = [&](P pp) {
      if (case [1, int x] or [int x, 1] = pp)
        return x * 100 + v;
      return -1;
    };
    return g(q);
  }
  return -1;
}

// Two bindings of the alternatives.
struct T { int a, b, c; };

__attribute__((noinline)) static T ldt(int a, int b, int c) {
  volatile int x = a, y = b, z = c;
  return T{x, y, z};
}

__attribute__((noinline)) int two_bindings(T t) {
  if (case [0, int s, int u] or [int s, int u, 0] = t)
    return [&] { return s * 10 + u; }() + [s, u] { return s * 10 + u; }();
  return -1;
}

// The bindings of the alternatives are of different types: the lambdas are of
// different closure types, and each takes the capture of its own type.
struct Q { long x; int y; };

__attribute__((noinline)) static Q ldq(long x, int y) {
  volatile long a = x;
  volatile int b = y;
  return Q{a, b};
}

__attribute__((noinline)) int different_types(Q q) {
  if (case [auto a, 0] or [0, auto a] = q)
    return [a] { return (int)sizeof(a) * 1000 + (int)a; }() +
           [&] { return (int)sizeof(a) * 1000 + (int)a; }();
  return -1;
}

int main() {
  P first = ld(0, 7), second = ld(9, 0);
  EXPECT("by_copy", by_copy(first), by_copy(second), 14, 18);
  EXPECT("by_reference", by_reference(first), by_reference(second), 8, 10);
  EXPECT("by_reference_changed", by_reference_changed(first),
         by_reference_changed(second), 107, 109);
  EXPECT("default_reference", default_reference(first),
         default_reference(second), 12, 14);
  EXPECT("default_copy", default_copy(first), default_copy(second), 2, 4);
  EXPECT("initializer", initializer(first), initializer(second), 21, 27);
  EXPECT("initializer_reference", initializer_reference(first),
         initializer_reference(second), 8, 10);
  EXPECT("mutable_state", mutable_state(first), mutable_state(second), 9, 11);
  EXPECT("nested_copy", nested_copy(first), nested_copy(second), 107, 109);
  EXPECT("nested_reference", nested_reference(first), nested_reference(second),
         35, 45);
  EXPECT("nested_mixed", nested_mixed(first), nested_mixed(second), 1007, 1009);
  EXPECT("generic", generic(first), generic(second), 8 + 14, 10 + 18);
  EXPECT("in_condition", in_condition(first), in_condition(second), 0, 1);
  EXPECT("in_condition_reference", in_condition_reference(first),
         in_condition_reference(second), 0, 1);
  EXPECT("stored_after_handler", stored_after_handler(first),
         stored_after_handler(second), 21, 27);
  EXPECT("stored_default_after_handler", stored_default_after_handler(first),
         stored_default_after_handler(second), 11, 13);
  EXPECT("returned_after_handler", returned_after_handler(first)(),
         returned_after_handler(second)(), 21, 27);
  EXPECT("while_handler", while_handler(first), while_handler(second), 8, 10);
  EXPECT("for_handler", for_handler(first), for_handler(second), 8, 10);
  EXPECT("match_arm", match_arm(first), match_arm(second), 8, 10);

  P inner = ld(1, 4);
  EXPECT("nested_handler", nested_handler(first, inner),
         nested_handler(second, inner), 704, 904);
  EXPECT("case_condition_in_lambda", case_condition_in_lambda(first, inner),
         case_condition_in_lambda(second, inner), 407, 409);

  //   [0, int s, int u] or [int s, int u, 0]: {0, 1, 2} gives (1, 2) and
  //   {3, 4, 0} gives (3, 4)
  EXPECT("two_bindings", two_bindings(ldt(0, 1, 2)), two_bindings(ldt(3, 4, 0)),
         2 * 12, 2 * 34);

  //   [auto a, 0] or [0, auto a]: {5, 0} gives a = 5 (a long) and {0, 6} gives
  //   a = 6 (an int)
  EXPECT("different_types", different_types(ldq(5, 0)),
         different_types(ldq(0, 6)), 2 * 8005, 2 * 4006);
  return failed;
}
