//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23

// The MSVC ABI, and every configuration that defines _LIBCPP_ABI_NO_COMPRESSED_PAIR_PADDING, lays the members of a
// control block out flat.
// ADDITIONAL_COMPILE_FLAGS: -D_LIBCPP_ABI_NO_COMPRESSED_PAIR_PADDING=

// <memory>

// With the members flat, the compiler sees each member of a control block destroyed on its own. The anonymous struct of
// the padded layout hid a deleter that had already been destroyed explicitly, so a constexpr shared_ptr passed there
// and failed on the MSVC ABI with "destroying object '__deleter_' whose lifetime has already ended" as soon as an owner
// was destroyed (https://github.com/spwn02/clang-cxx26/issues/566).

#include <memory>

constexpr bool test_empty_and_make_shared() {
  std::shared_ptr<int> empty{};
  auto p = std::make_shared<int>(3);
  return !empty && *p == 3;
}
static_assert(test_empty_and_make_shared());

constexpr bool test_owning_pointer() {
  std::shared_ptr<int> q{new int{4}};
  return *q == 4 && q.use_count() == 1;
}
static_assert(test_owning_pointer());

struct EmptyDeleter {
  constexpr void operator()(int* p) const { delete p; }
};

// A deleter with a destructor and state: it must be destroyed exactly once per copy that was made.
struct CountedDeleter {
  int* live;
  constexpr explicit CountedDeleter(int* l) : live(l) { ++*live; }
  constexpr CountedDeleter(const CountedDeleter& other) : live(other.live) { ++*live; }
  constexpr ~CountedDeleter() { --*live; }
  constexpr void operator()(int* p) const { delete p; }
};

constexpr bool test_deleter() {
  std::shared_ptr<int> p(new int(1), EmptyDeleter{});
  return *p == 1;
}
static_assert(test_deleter());

constexpr bool test_deleter_and_allocator() {
  std::shared_ptr<int> p(new int(1), EmptyDeleter{}, std::allocator<int>{});
  return *p == 1;
}
static_assert(test_deleter_and_allocator());

constexpr bool test_nullptr_deleter() {
  struct D {
    constexpr void operator()(std::nullptr_t) const {}
  };
  std::shared_ptr<int> a(nullptr, D{});
  std::shared_ptr<int> b(nullptr, D{}, std::allocator<int>{});
  return !a && !b;
}
static_assert(test_nullptr_deleter());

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

constexpr bool test_weak_outlives_shared() {
  std::weak_ptr<int> w;
  {
    auto p = std::make_shared<int>(5);
    w      = p;
    if (w.expired() || w.use_count() != 1)
      return false;
  }
  return w.expired();
}
static_assert(test_weak_outlives_shared());

constexpr bool test_copies() {
  auto p = std::make_shared<int>(3);
  auto q = p;
  if (p.use_count() != 2 || q != p)
    return false;
  p.reset();
  return q.use_count() == 1 && *q == 3;
}
static_assert(test_copies());

constexpr bool test_arrays() {
  auto unbounded = std::make_shared<int[]>(3);
  auto bounded   = std::make_shared<int[3]>();
  unbounded[2]   = 8;
  bounded[1]     = 4;
  return unbounded[2] == 8 && bounded[1] == 4;
}
static_assert(test_arrays());
