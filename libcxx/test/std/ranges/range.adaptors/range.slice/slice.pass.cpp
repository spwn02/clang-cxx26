//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: std-at-least-c++26 && !std-at-least-c++29, c++03, c++11, c++14, c++17, c++20, c++23

// P3216 (R5 design; adopted R6 not yet published): views::slice(E, F, G)
// is views::take(views::drop(E, F), G - F).

#include <algorithm>
#include <array>
#include <cassert>
#include <ranges>
#include <vector>
#include <type_traits>
#include <version>

// The value of the feature-test macro is provisional: the paper wording gives none.
static_assert(__cpp_lib_ranges_slice >= 202611L);

template <class R, class F, class G>
concept callable = requires(R&& r, F&& f, G&& g) { std::views::slice(r, f, g); };

constexpr bool test() {
  std::array a{0, 1, 2, 3, 4, 5};
  {
    auto v = a | std::views::slice(1, 4);
    assert(std::ranges::equal(v, std::array{1, 2, 3}));
  }
  {
    auto v = std::views::slice(a, 2, 5);
    assert(std::ranges::equal(v, std::array{2, 3, 4}));
  }
  { // clamps like drop and take
    assert(std::ranges::equal(a | std::views::slice(4, 100), std::array{4, 5}));
    assert(std::ranges::empty(a | std::views::slice(10, 20)));
  }
  { // equivalent to drop then take
    auto s = a | std::views::slice(1, 4);
    auto t = a | std::views::drop(1) | std::views::take(3);
    static_assert(std::is_same_v<decltype(s), decltype(t)>);
    assert(std::ranges::equal(s, t));
  }
  { // an input range
    auto v = std::views::iota(0) | std::views::slice(3, 6);
    assert(std::ranges::equal(v, std::array{3, 4, 5}));
  }
  static_assert(callable<std::array<int, 6>&, int, int>);
  static_assert(!callable<std::array<int, 6>&, const char*, int>);
  return true;
}

int main(int, char**) {
  test();
  static_assert(test());
  return 0;
}
