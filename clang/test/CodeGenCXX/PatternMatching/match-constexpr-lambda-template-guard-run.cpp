// RUN: %clangxx -std=c++29 %s -o %t
// RUN: %t
// RUN: %clangxx -std=c++29 -O2 %s -o %t
// RUN: %t

// A `match constexpr` in a generic lambda in a template, whose guards depend on
// a parameter of the template, picks the arm that the guards of the arguments
// of the template select. The arms that the first instantiation (the template,
// which has the type and the value of its parameters but not the argument of
// the lambda) skips because their guard is false stay skipped when the lambda is
// instantiated: that second instantiation has only the level of the lambda, and
// could not substitute the parameter of the template into a guard that was kept
// as written (the first arm that matched won, or the guard named a parameter or
// a local variable the instantiation did not have and clang aborted). The values
// are computed by hand, the template parameters decide each, each shape runs at
// -O0 and -O2.

#include <stdio.h>

struct P { int a, b; };
struct NoMissing {};
static volatile int zero = 0;

// sizeof(T) == 4: int selects the arm, char and long do not.
template <class T> int size_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 4) => 1 + zero;
      case _ => 3 + zero;
    };
  };
  return l(0);
}

// __is_same: only int selects the first arm.
template <class T> int same_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (__is_same(T, int)) => 1 + zero;
      case _ => 3 + zero;
    };
  };
  return l(0);
}

// Three guarded arms, then the default: 10, 20, 40, 80 by sizeof(T) 1, 2, 4, 8.
template <class T> int three_guards() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 1) => 10 + zero;
      case [int a, int b] if (sizeof(T) == 2) => 20 + zero;
      case [int a, int b] if (sizeof(T) == 4) => 40 + zero;
      case _ => 80 + zero;
    };
  };
  return l(0);
}

// A guard that is a non-type template parameter.
template <bool B> int nttp_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (B) => 1 + zero;
      case _ => 3 + zero;
    };
  };
  return l(0);
}

// A guard that is a local constexpr variable of the template.
template <class T> int local_guard() {
  constexpr bool is4 = sizeof(T) == 4;
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (is4) => 1 + zero;
      case _ => 3 + zero;
    };
  };
  return l(0);
}

// A guard with its own declaration.
template <class T> int declaring_guard() {
  auto l = [](auto) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (constexpr int n = sizeof(T); n == 4) => 1 + zero;
      case _ => 3 + zero;
    };
  };
  return l(0);
}

// A guard of the template and of the parameter of the lambda: the template
// fixes `sizeof(T) == 4`, the lambda the other half.
template <class T> int mixed_guard(auto w) {
  auto l = [](auto x) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(T) == 4 && sizeof(x) == 4) => 1 + zero;
      case [int a, int b] if (sizeof(T) == 4) => 2 + zero;
      case _ => 3 + zero;
    };
  };
  return l(w);
}

// The lambda is in a lambda.
template <class T> int nested_guard() {
  auto l = [](auto) {
    auto m = [](auto) {
      return match constexpr (P{1, 2}) -> int {
        case [int a, int b] if (sizeof(T) == 4) => 1 + zero;
        case _ => 3 + zero;
      };
    };
    return m(0);
  };
  return l(0);
}

// The match is in a member of a class template, and the arm that the guard
// skips has a handler that the argument does not allow (`T::missing`).
template <class T> struct Member {
  static int fn() {
    auto l = [](auto) {
      return match constexpr (P{1, 2}) -> int {
        case [int a, int b] if (sizeof(T) == 4) => 1 + zero;
        case _ => 3 + zero;
      };
    };
    return l(0);
  }
  int skipped() const {
    auto l = [](auto) {
      return match constexpr (P{1, 2}) -> int {
        case [int a, int b] if (sizeof(T) == 4) => T::missing;
        case _ => 3 + zero;
      };
    };
    return l(0);
  }
};

// The guard is of the lambda's own parameter (the template does not decide).
template <class T> int own_parameter(T t) {
  auto l = [](auto w) {
    return match constexpr (P{1, 2}) -> int {
      case [int a, int b] if (sizeof(w) == 4) => 1 + zero;
      case _ => 2 + zero;
    };
  };
  return l(t);
}

static int bad = 0;
#define CHECK(EXPR, EXPECTED)                                                  \
  do {                                                                         \
    int got = (EXPR);                                                          \
    if (got != (EXPECTED)) {                                                   \
      printf(#EXPR " = %d, expected %d\n", got, (EXPECTED));                   \
      ++bad;                                                                   \
    }                                                                          \
  } while (0)

int main() {
  CHECK(size_guard<char>(), 3);
  CHECK(size_guard<int>(), 1);
  CHECK(size_guard<long>(), 3);
  CHECK(size_guard<short>(), 3);
  CHECK(same_guard<char>(), 3);
  CHECK(same_guard<int>(), 1);
  CHECK(same_guard<long>(), 3);
  CHECK(three_guards<char>(), 10);
  CHECK(three_guards<short>(), 20);
  CHECK(three_guards<int>(), 40);
  CHECK(three_guards<long>(), 80);
  CHECK(nttp_guard<true>(), 1);
  CHECK(nttp_guard<false>(), 3);
  CHECK(local_guard<char>(), 3);
  CHECK(local_guard<int>(), 1);
  CHECK(declaring_guard<char>(), 3);
  CHECK(declaring_guard<int>(), 1);
  CHECK(mixed_guard<int>(0), 1);
  CHECK(mixed_guard<int>(0L), 2);
  CHECK(mixed_guard<char>(0), 3);
  CHECK(mixed_guard<char>(0L), 3);
  CHECK(nested_guard<char>(), 3);
  CHECK(nested_guard<int>(), 1);
  CHECK(Member<char>::fn(), 3);
  CHECK(Member<int>::fn(), 1);
  CHECK(Member<NoMissing>{}.skipped(), 3);
  CHECK(own_parameter(0), 1);
  CHECK(own_parameter(0L), 2);
  return bad;
}
