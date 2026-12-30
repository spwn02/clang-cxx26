//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// Several cases that use the same alternative: one that only tests the state, one
// that uses the value, and one that fails after the value was read.

#include <cassert>
#include <expected>
#include <utility>
#include <variant>

using Result = std::expected<int, int>;

constexpr int stateThenValue(const Result& r, bool guard) {
  return match (r) {
    case { .value } if (guard) => 1;
    case { .value: 3 } => 3;
    case { .value: int v } => v;
    case { .error } if (guard) => -1;
    case { .error: int e } => -e;
  };
}

using Pair    = std::pair<int, double>;
using Variant = std::variant<int, Pair>;

constexpr int stateThenDecomposition(const Variant& v, bool guard) {
  return match (v) {
    case { .index<1> } if (guard) => 1;
    case { .index<1>: [19, _] } => 19;
    case { .index<1>: auto&& p } => p.first;
    case { .index<0> } if (guard) => 2;
    case { .index<0>: auto&& i } => i;
  };
}

struct Subject {
  double d;
  Result r;
};

constexpr int failedPath(const Subject& s) {
  return match (s) {
    case [1.5, { .value: int v or int v }] => v + 100;
    case [_, { .value: int v }] => v;
    case [_, { .error: int e }] => -e;
  };
}

constexpr bool test() {
  assert(stateThenValue(Result{3}, true) == 1);
  assert(stateThenValue(Result{3}, false) == 3);
  assert(stateThenValue(Result{8}, false) == 8);
  assert(stateThenValue(std::unexpected(5), true) == -1);
  assert(stateThenValue(std::unexpected(5), false) == -5);

  assert(stateThenDecomposition(Pair{19, 0.5}, true) == 1);
  assert(stateThenDecomposition(Pair{19, 0.5}, false) == 19);
  assert(stateThenDecomposition(Pair{7, 0.5}, false) == 7);
  assert(stateThenDecomposition(4, true) == 2);
  assert(stateThenDecomposition(4, false) == 4);

  assert(failedPath({1.5, Result{3}}) == 103);
  assert(failedPath({0.5, Result{3}}) == 3);
  assert(failedPath({0.5, std::unexpected(3)}) == -3);
  return true;
}

int main(int, char**) {
  assert(test());
  static_assert(test());
  return 0;
}
