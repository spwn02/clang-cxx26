//===----------------------------------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

// UNSUPPORTED: c++03, c++11, c++14

// <tuple>

// An unqualified call named 'apply' whose arguments have namespace std as an
// associated namespace finds std::apply by ADL. For an argument that is not
// tuple-like, std::apply must drop out of overload resolution (SFINAE), not
// hard-error while forming its return type (tuple_size_v of an incomplete
// tuple_size specialization).

#include <string>
#include <tuple>

namespace user {
template <class T>
struct Loc {};

template <class O, class M>
int apply(O*, const M&) {
  return 1;
}

int test(int* p) { return apply(p, Loc<std::string>{}); }
} // namespace user

int main(int, char**) {
  int i = 0;
  return user::test(&i) == 1 ? 0 : 1;
}
