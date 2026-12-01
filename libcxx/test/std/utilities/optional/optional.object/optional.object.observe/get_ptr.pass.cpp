//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: std-at-least-c++26 && !std-at-least-c++29, c++03, c++11, c++14, c++17, c++20, c++23

// <optional>

// P4189R0
// constexpr T* optional<T>::get_ptr() noexcept;
// constexpr const T* optional<T>::get_ptr() const noexcept;
// constexpr T* optional<T&>::get_ptr() const noexcept;

#include <cassert>
#include <optional>
#include <type_traits>
#include <utility>
#include <version>

// The value of the feature-test macro is provisional: the paper wording gives none.
static_assert(__cpp_lib_optional >= 202611L);

struct S {
  int v;
  S* operator&() const = delete; // get_ptr uses addressof
};

constexpr bool test() {
  {
    std::optional<int> o;
    static_assert(noexcept(o.get_ptr()));
    static_assert(std::is_same_v<decltype(o.get_ptr()), int*>);
    static_assert(std::is_same_v<decltype(std::as_const(o).get_ptr()), const int*>);
    assert(o.get_ptr() == nullptr);
    o = 3;
    assert(o.get_ptr() == &*o);
    *o.get_ptr() = 4;
    assert(*o == 4);
    assert(std::as_const(o).get_ptr() == &*o);
  }
  {
    std::optional<S> o{S{1}};
    assert(o.get_ptr()->v == 1);
    o.reset();
    assert(o.get_ptr() == nullptr);
  }
  {
    int i = 5;
    std::optional<int&> o;
    static_assert(noexcept(o.get_ptr()));
    static_assert(std::is_same_v<decltype(o.get_ptr()), int*>);
    assert(o.get_ptr() == nullptr);
    o = i;
    assert(o.get_ptr() == &i);
    assert(std::as_const(o).get_ptr() == &i);
  }
  return true;
}

int main(int, char**) {
  test();
  static_assert(test());
  return 0;
}
