//===-- DefineOutline.cpp ---------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "TestTU.h"
#include "TweakTesting.h"
#include "gtest/gtest.h"

namespace clang::clangd {
namespace {

TWEAK_TEST(ScopifyEnum);

TEST_F(ScopifyEnumTest, TriggersOnUnscopedEnumDecl) {
  FileName = "Test.hpp";
  // Not available for scoped enum.
  EXPECT_UNAVAILABLE(R"cpp(enum class ^E { V };)cpp");

  // Not available for non-definition.
  EXPECT_UNAVAILABLE(R"cpp(
enum E { V };
enum ^E;
)cpp");
}

TEST_F(ScopifyEnumTest, ApplyTestWithPrefix) {
  std::string Original = R"cpp(
enum ^E { EV1, EV2, EV3 };
enum E;
E func(E in)
{
  E out = EV1;
  if (in == EV2)
    out = E::EV3;
  return out;
}
)cpp";
  std::string Expected = R"cpp(
enum class E { V1, V2, V3 };
enum class E;
E func(E in)
{
  E out = E::V1;
  if (in == E::V2)
    out = E::V3;
  return out;
}
)cpp";
  FileName = "Test.cpp";
  SCOPED_TRACE(Original);
  EXPECT_EQ(apply(Original), Expected);
}

TEST_F(ScopifyEnumTest, ApplyTestWithPrefixAndUnderscore) {
  std::string Original = R"cpp(
enum ^E { E_V1, E_V2, E_V3 };
enum E;
E func(E in)
{
  E out = E_V1;
  if (in == E_V2)
    out = E::E_V3;
  return out;
}
)cpp";
  std::string Expected = R"cpp(
enum class E { V1, V2, V3 };
enum class E;
E func(E in)
{
  E out = E::V1;
  if (in == E::V2)
    out = E::V3;
  return out;
}
)cpp";
  FileName = "Test.cpp";
  SCOPED_TRACE(Original);
  EXPECT_EQ(apply(Original), Expected);
}

TEST_F(ScopifyEnumTest, ApplyTestWithoutPrefix) {
  std::string Original = R"cpp(
enum ^E { V1, V2, V3 };
enum E;
E func(E in)
{
  E out = V1;
  if (in == V2)
    out = E::V3;
  return out;
}
)cpp";
  std::string Expected = R"cpp(
enum class E { V1, V2, V3 };
enum class E;
E func(E in)
{
  E out = E::V1;
  if (in == E::V2)
    out = E::V3;
  return out;
}
)cpp";
  FileName = "Test.cpp";
  SCOPED_TRACE(Original);
  EXPECT_EQ(apply(Original), Expected);
}

TEST_F(ScopifyEnumTest, DocCommentLinksAreNotEdited) {
  // The links in a doc comment ("[V1]") are references to the enumerators for
  // the user to see, but the scope is not written into a comment (#598).
  std::string Original = R"cpp(
/// The values are [V1], [`V2`] and [text][V3]; see also [E].
enum ^E { V1, V2, V3 };
E func(E in)
{
  E out = V1;
  if (in == V2)
    out = V3;
  return out;
}
)cpp";
  std::string Expected = R"cpp(
/// The values are [V1], [`V2`] and [text][V3]; see also [E].
enum class E { V1, V2, V3 };
E func(E in)
{
  E out = E::V1;
  if (in == E::V2)
    out = E::V3;
  return out;
}
)cpp";
  FileName = "Test.cpp";
  SCOPED_TRACE(Original);
  EXPECT_EQ(apply(Original), Expected);
}

TEST_F(ScopifyEnumTest, MacroReferenceTokensAreNotEdited) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The macro says that the token `red` of its argument means the enumerator
  // (mx::__refers_to). The references list that token for the user to see,
  // but the scope is not written into the macro's markup, which the macro
  // reads its own way.
  RealLibcxx = true;
  std::string Original = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
enum ^Color { red, green };
__macro paint(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@Color::red);
  return @@{ 0 };
}
int a = paint!(red);
int b = red;
)cpp";
  std::string Expected = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
enum class Color { red, green };
__macro paint(token_sequence ts) {
  (void)mx::__refers_to(ts[0], ^^Color::red);
  return ^^{ 0 };
}
int a = paint!(red);
int b = Color::red;
)cpp";
  FileName = "Test.cpp";
  SCOPED_TRACE(Original);
  EXPECT_EQ(apply(Original), Expected);
}

} // namespace
} // namespace clang::clangd
