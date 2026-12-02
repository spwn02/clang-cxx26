//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: std-at-least-c++26 && !std-at-least-c++29, c++03, c++11, c++14, c++17, c++20, c++23

// P3861 (R0 design; adopted R1 not yet published): basic_string_view, span and tuple of
// structural types are structural types. optional and variant are not.

#include <cassert>
#include <optional>
#include <span>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>

static constexpr char text[]  = "abcdef";
static constexpr char other[] = "abcdef";
static constexpr int arr[]    = {1, 2, 3};

template <std::string_view S>
constexpr std::size_t size_of() {
  return S.size();
}
template <std::string_view S>
struct SV {};
template <std::span<const int> S>
struct SP {};
template <std::tuple<int, std::string_view> T>
struct TP {};

static_assert(std::is_same_v<SV<std::string_view(text, 3)>, SV<std::string_view(text, 3)>>);
static_assert(!std::is_same_v<SV<std::string_view(text, 3)>, SV<std::string_view(other, 3)>>); // other pointer
static_assert(!std::is_same_v<SV<std::string_view(text, 3)>, SV<std::string_view(text, 2)>>);  // other size
static_assert(!std::is_same_v<SV<std::string_view(text, 3)>, SV<std::string_view(text + 1, 3)>>);
static_assert(std::is_same_v<SP<std::span<const int>(arr, 2)>, SP<std::span<const int>(arr, 2)>>);
static_assert(std::is_same_v<TP<std::tuple<int, std::string_view>(7, std::string_view(text, 2))>,
                             TP<std::tuple<int, std::string_view>(7, std::string_view(text, 2))>>);
static_assert(!std::is_same_v<TP<std::tuple<int, std::string_view>(7, std::string_view(text, 2))>,
                              TP<std::tuple<int, std::string_view>(8, std::string_view(text, 2))>>);
static_assert(size_of<std::string_view(text, 4)>() == 4);

// Not designated.
template <class T>
concept structural = requires { []<T V>() {}; };
static_assert(structural<std::string_view>);
static_assert(structural<std::tuple<int, std::string_view>>);
static_assert(!structural<std::tuple<std::optional<int>>>);
static_assert(!structural<std::optional<int>>);
static_assert(!structural<std::variant<int>>);

int main(int, char**) {
  return 0;
}
