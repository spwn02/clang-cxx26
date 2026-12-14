//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14, c++17, c++20, c++23, c++26

// mx::__recover: after a located error, the recovery expansion is parsed in
// place of the failed one, and its own errors are reported.

#include <__meta/token_locations.h>
#include <meta>

using std::meta::token_sequence;
namespace mx = std::meta::__x;

__macro recovering(token_sequence ts) {
  (void)mx::__error(ts[0], "recovering error");
  (void)mx::__recover(^^{ ((void)undeclared_in_recovery, 0) });
  return ^^{ 1 + };
}

int value = recovering!(bad); // expected-error {{recovering error}} expected-error {{use of undeclared identifier 'undeclared_in_recovery'}} expected-note {{in expansion of expression macro 'recovering'}}

// Outside a macro body nothing is recorded.
static_assert(!mx::__recover(^^{ 0 }));
