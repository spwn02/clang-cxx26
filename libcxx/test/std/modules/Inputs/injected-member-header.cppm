//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

module;
#include <meta>
export module header;
template <class T> struct Field { using type = T; };
template <class F> consteval auto members() {
  auto t = ^^typename F::type;
  return ^^{ \(t) width; };
}
export struct Record {
  consteval { std::meta::queue_injection(members<Field<int>>()); }
};
