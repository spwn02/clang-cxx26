//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23

// <memory>

// A deleter with a non-trivial destructor must be destroyed once when a constexpr shared_ptr releases its control
// block. The control block destroyed it when the last shared owner went away and again when the block itself was
// deleted, which the compiler diagnoses as "destroying object '__deleter_' whose lifetime has already ended"
// (https://github.com/spwn02/clang-cxx26/issues/566). With the default member layout this only happens for a deleter
// whose destructor is not trivial; with the flat layout of the MSVC ABI it happens for every deleter (see
// constexpr_control_block_flat_layout.compile.pass.cpp).

#include <memory>

struct CountedDeleter {
  int* live;
  constexpr explicit CountedDeleter(int* l) : live(l) { ++*live; }
  constexpr CountedDeleter(const CountedDeleter& other) : live(other.live) { ++*live; }
  constexpr ~CountedDeleter() { --*live; }
  constexpr void operator()(int* p) const { delete p; }
};

constexpr bool test_counted_deleter() {
  int live = 0;
  {
    std::shared_ptr<int> p(new int(1), CountedDeleter(&live));
    std::shared_ptr<int> q(new int(2), CountedDeleter(&live), std::allocator<int>{});
    std::weak_ptr<int> w = p;
    p.reset(); // the object is deleted; the control block lives on for w
    if (!w.expired() || *q != 2)
      return false;
  }
  return live == 0;
}
static_assert(test_counted_deleter());

constexpr bool test_counted_deleter_released_by_last_owner() {
  int live = 0;
  {
    std::shared_ptr<int> p(new int(1), CountedDeleter(&live));
    auto q = p;
    p.reset();
    if (live == 0)
      return false;
  }
  return live == 0;
}
static_assert(test_counted_deleter_released_by_last_owner());
