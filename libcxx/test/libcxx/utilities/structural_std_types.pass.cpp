//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: std-at-least-c++26 && !std-at-least-c++29, c++03, c++11, c++14, c++17, c++20, c++23
// UNSUPPORTED: no-exceptions

// P3861R1 ([temp.param], [string.view.template.general], [span.overview], [tuple.tuple.general],
// [optional.optional.general], [optional.optional.ref.general], [variant.variant.general]):
// basic_string_view, span, tuple, optional and variant are designated structural types. tuple, optional
// and variant of structural types are structural; two values are template-argument-equivalent as the
// paper specifies.

#include <cassert>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <tuple>
#include <type_traits>
#include <variant>

static constexpr char text[]  = "abcdef";
static constexpr char other[] = "abcdef";
static constexpr int arr[]    = {1, 2, 3};
static int g1, g2;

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
template <auto V>
struct Val {};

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

// optional<T> is structural if T is: both empty, or both engaged with equivalent values.
static_assert(std::is_same_v<Val<std::optional<int>{}>, Val<std::optional<int>{std::nullopt}>>);
static_assert(std::is_same_v<Val<std::optional<int>{3}>, Val<std::optional<int>{3}>>);
static_assert(!std::is_same_v<Val<std::optional<int>{3}>, Val<std::optional<int>{4}>>);
static_assert(!std::is_same_v<Val<std::optional<int>{3}>, Val<std::optional<int>{}>>);
static_assert(!std::is_same_v<Val<std::optional<std::optional<int>>{std::optional<int>{}}>,
                              Val<std::optional<std::optional<int>>{}>>);
// optional<T&> (C++26): equivalent if both empty or both refer to the same object.
static_assert(std::is_same_v<Val<std::optional<int&>{g1}>, Val<std::optional<int&>{g1}>>);
static_assert(!std::is_same_v<Val<std::optional<int&>{g1}>, Val<std::optional<int&>{g2}>>);
static_assert(!std::is_same_v<Val<std::optional<int&>{g1}>, Val<std::optional<int&>{}>>);

// variant<Ts...> is structural if every Ts is: same index and equivalent alternative values.
static_assert(std::is_same_v<Val<std::variant<int, char>{1}>, Val<std::variant<int, char>{1}>>);
static_assert(!std::is_same_v<Val<std::variant<int, char>{1}>, Val<std::variant<int, char>{2}>>);
static_assert(!std::is_same_v<Val<std::variant<int, int>{std::in_place_index<0>, 1}>,
                              Val<std::variant<int, int>{std::in_place_index<1>, 1}>>);
static_assert(std::is_same_v<Val<std::variant<std::monostate, int>{}>, Val<std::variant<std::monostate, int>{}>>);

struct ThrowsOnConstruction {
  constexpr ThrowsOnConstruction(int) { throw 1; }
  constexpr ThrowsOnConstruction(const ThrowsOnConstruction&) = default;
};
constexpr std::variant<int, ThrowsOnConstruction> make_valueless() {
  std::variant<int, ThrowsOnConstruction> v;
  try {
    v.emplace<ThrowsOnConstruction>(1);
  } catch (...) {
  }
  return v;
}
static_assert(make_valueless().valueless_by_exception());
static_assert(std::is_same_v<Val<make_valueless()>, Val<make_valueless()>>);
static_assert(!std::is_same_v<Val<make_valueless()>, Val<std::variant<int, ThrowsOnConstruction>{}>>);

template <class T>
concept structural = requires { []<T V>() {}; };
static_assert(structural<std::string_view>);
static_assert(structural<std::wstring_view>);
static_assert(structural<std::span<const int>>);
static_assert(structural<std::span<const int, 3>>);
static_assert(structural<std::tuple<>>);
static_assert(structural<std::tuple<int, std::string_view>>);
static_assert(structural<std::tuple<int&>>);
static_assert(structural<std::optional<int>>);
static_assert(structural<std::optional<int&>>);
static_assert(structural<std::optional<std::string_view>>);
static_assert(structural<std::tuple<std::optional<int>, std::variant<int, char>>>);
static_assert(structural<std::variant<int, char>>);
static_assert(structural<std::variant<int, std::string_view, std::tuple<int, char>>>);
// tuple, optional and variant are structural only if their element types are.
static_assert(!structural<std::tuple<std::string>>);
static_assert(!structural<std::optional<std::string>>);
static_assert(!structural<std::variant<int, std::string>>);
static_assert(!structural<std::tuple<std::optional<std::string>>>);

int main(int, char**) {
  return 0;
}
