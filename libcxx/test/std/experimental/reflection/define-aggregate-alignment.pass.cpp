//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23

// <meta>
//
// The alignment of data_member_spec is the alignment of the member. The value
// was dropped, and every such member got the largest fundamental alignment.

#include <cassert>
#include <cstddef>
#include <cstdint>
#include <meta>

template <class T, std::size_t N>
struct S;

template <class T, std::size_t N>
consteval std::meta::info define() {
  return std::meta::define_aggregate(
      ^^S<T, N>,
      {std::meta::data_member_spec(^^char, {.name = "a"}),
       std::meta::data_member_spec(^^T, {.name = "b", .alignment = N})});
}

consteval {
  define<char, 1>();
  define<char, 2>();
  define<int, 4>();
  define<int, 8>();
  define<long long, 16>();
  define<int, 32>();
  define<int, 64>();
  define<char, 128>();
}

template <class T, std::size_t N>
constexpr bool check =
    alignof(S<T, N>) == N && sizeof(S<T, N>) == 2 * N && std::meta::offset_of(^^S<T, N>::b).bytes == N;

static_assert(check<char, 1>);
static_assert(check<char, 2>);
static_assert(check<int, 4>);
static_assert(check<int, 8>);
static_assert(check<long long, 16>);
static_assert(check<int, 32>);
static_assert(check<int, 64>);
static_assert(check<char, 128>);
static_assert(std::meta::alignment_of(^^S<int, 64>::b) == 64);

int main(int, char**) {
  S<int, 64> s[2]{{'x', 1}, {'y', 2}};
  assert(reinterpret_cast<std::uintptr_t>(&s[1].b) % 64 == 0);
  assert(s[1].b == 2);
  return 0;
}
