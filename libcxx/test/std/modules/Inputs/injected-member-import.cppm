//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

export module imported;
import std;
template <class T> struct Field { using type = T; };
template <class F> consteval auto members() {
  auto t = std::meta::dealias(^^typename F::type);
  auto u = ^^typename F::type;
  return ^^{ \(t) width; \(u) height; };
}
export template <class T> struct Size {
  consteval { std::meta::queue_injection(members<Field<T>>()); }
};
export using Integers = Size<int>;
export constexpr Integers integers{1, 2};
