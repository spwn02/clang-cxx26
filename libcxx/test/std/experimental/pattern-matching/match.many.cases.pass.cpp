//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// A match with 1024 cases selects the first one that matches, evaluates each
// guard before it once, and destroys what the guards and handlers create.

#include <cassert>
#include <cstddef>
#include <meta>
#include <utility>

#define REPEAT4(M, N) M(N) M(N + 1) M(N + 2) M(N + 3)
#define REPEAT16(M, N) REPEAT4(M, N) REPEAT4(M, N + 4) REPEAT4(M, N + 8) REPEAT4(M, N + 12)
#define REPEAT64(M, N) REPEAT16(M, N) REPEAT16(M, N + 16) REPEAT16(M, N + 32) REPEAT16(M, N + 48)
#define REPEAT256(M, N) REPEAT64(M, N) REPEAT64(M, N + 64) REPEAT64(M, N + 128) REPEAT64(M, N + 192)
#define REPEAT1024(M) REPEAT256(M, 0) REPEAT256(M, 256) REPEAT256(M, 512) REPEAT256(M, 768)

int guards  = 0;
int objects = 0;

bool guard(int value, int divisor) {
  ++guards;
  return value % divisor == 0;
}

struct Object {
  explicit Object(int v) : value(v) { ++objects; }
  ~Object() { --objects; }
  int value;
};

#define INTEGER(N) case (N) => (N);
int integer(int value) {
  return match (value) {
    REPEAT1024(INTEGER)
    case _ => -1;
  };
}

#define STATEMENT(N) case (N) => { result = (N); }
int statement(int value) {
  int result = 0;
  match (value) {
    REPEAT1024(STATEMENT)
    case _ => { result = -1; }
  };
  return result;
}

#define FLOATING(N) case (N + 0.5) => (N);
int floating(double value) {
  return match (value) {
    REPEAT1024(FLOATING)
    case 0.5 => -2;
    case _ => -1;
  };
}

enum class Enumeration {};
#define ENUMERATOR(N) case (Enumeration(N)) => (N);
int enumerator(Enumeration value) {
  return match (value) {
    REPEAT1024(ENUMERATOR)
    case _ => -1;
  };
}

#define GUARDED(N) case (N) if (guard(value, 3)) => (N);
int guarded(int value) {
  return match (value) {
    REPEAT1024(GUARDED)
    case _ => -1;
  };
}

#define BINDING(N) case auto bound if (guard(bound, 2000 - (N))) => bound + (N);
int binding(int value) {
  return match (value) {
    REPEAT1024(BINDING)
    case _ => -1;
  };
}

struct Pair {
  double first;
  int second;
};
#define PAIR(N) case [(N + 0.5), (N) or (N + 1)] if (guard(N, 2)) => (N);
int pair(Pair value) {
  return match (value) {
    REPEAT1024(PAIR)
    case _ => -1;
  };
}

#define CLEANUP(N) case (N) if (Object(N).value % 2 == 0) => Object(N).value;
int cleanup(int value) {
  return match (value) {
    REPEAT1024(CLEANUP)
    case _ => -1;
  };
}

// The alternatives have the same payload, and are told apart by the index only.
struct Adt {
  unsigned tag;
  int payload;
};

#define INFO(N) ^^int,
template <>
struct std::alternative_traits<Adt> {
  static constexpr bool has_residual_states                        = false;
  static constexpr std::alternative_info alternatives[] = {REPEAT1024(INFO)};
  struct state {
    std::size_t value;
    constexpr operator std::size_t() const noexcept { return value; }
    template <std::size_t I>
    static constexpr std::size_t index = I;
  };
  static constexpr state index(const Adt& adt) noexcept { return {adt.tag}; }
  template <std::size_t I>
  static constexpr const int& get(const Adt& adt) {
    return adt.payload;
  }
};

#define ALTERNATIVE(N) case { .index<(N)>: auto payload } => payload + (N);
int exhaustive(const Adt& value) {
  return match (value) {
    REPEAT1024(ALTERNATIVE)
  };
}

int main(int, char**) {
  for (int value : {-1, 0, 1, 255, 256, 257, 511, 512, 513, 1022, 1023, 1024}) {
    bool is_case = value >= 0 && value < 1024;
    int expected = is_case ? value : -1;
    assert(integer(value) == expected);
    assert(statement(value) == expected);
    assert(floating(value + 0.5) == expected);
    assert(floating(value + 0.25) == -1);
    assert(enumerator(Enumeration(value)) == expected);

    guards = 0;
    assert(guarded(value) == (value % 3 == 0 ? expected : -1));
    assert(guards == is_case);

    guards = 0;
    assert(pair({value + 0.5, value + 1}) == (value % 2 == 0 ? expected : -1));
    assert(guards == is_case);
    assert(pair({value + 0.5, value + 2}) == -1);
    assert(guards == is_case);

    assert(cleanup(value) == (value % 2 == 0 ? expected : -1));
    assert(objects == 0);

    if (is_case)
      assert(exhaustive({unsigned(value), 7}) == value + 7);
  }

  guards = 0;
  assert(binding(1500) == 1500 + 500);
  assert(guards == 501);
  guards = 0;
  assert(binding(1) == -1);
  assert(guards == 1024);
  return 0;
}
