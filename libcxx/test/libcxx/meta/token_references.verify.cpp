//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// mx::__refers_to outside the body of an expression macro is a located
// diagnostic out of place: the evaluation fails.

#include <__meta/token_locations.h>
#include <meta>

namespace mx = std::meta::__x;

namespace lib {
int target = 1;
} // namespace lib

constexpr auto q = ^^{ zz };
static_assert(mx::__refers_to(q[0], ^^lib::target)); // expected-error {{static assertion expression is not an integral constant expression}} expected-note {{in call to}}
// expected-error@* {{located macro diagnostics are only valid in an expression-macro body}}
