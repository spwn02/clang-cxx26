//===- unittests/AST/ODRHashTest.cpp --------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// The ODR hash must not depend on the pointers of a translation unit: the same
// definition in two translation units (or modules) hashes the same.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/ODRHash.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/ASTMatchers/ASTMatchFinder.h"
#include "clang/ASTMatchers/ASTMatchers.h"
#include "clang/Frontend/ASTUnit.h"
#include "clang/Tooling/Tooling.h"
#include "gtest/gtest.h"

using namespace clang;
using namespace clang::ast_matchers;

namespace {

/// The ODR hash of the template argument of `Q<...>` in \p Code, built from a
/// translation unit of its own.
unsigned hashOfTemplateArgument(llvm::StringRef Code,
                                TemplateArgument::ArgKind ExpectedKind) {
  std::unique_ptr<ASTUnit> AST =
      tooling::buildASTFromCodeWithArgs(Code, {"-std=c++26"});
  EXPECT_TRUE(AST);
  if (!AST)
    return 0;
  auto *Q = selectFirst<ClassTemplateSpecializationDecl>(
      "q", match(classTemplateSpecializationDecl(hasName("Q")).bind("q"),
                 AST->getASTContext()));
  EXPECT_TRUE(Q);
  if (!Q)
    return 0;
  const TemplateArgument &Arg = Q->getTemplateArgs()[0];
  EXPECT_EQ(Arg.getKind(), ExpectedKind);
  ODRHash Hash;
  Hash.AddTemplateArgument(Arg);
  return Hash.CalculateHash();
}

const char *const Prelude = R"cpp(
struct Base { int x; };
template <decltype(^^int)> struct Q {};
)cpp";

// The converted argument of a reflection is a structural value; its hash used
// the pointer of the reflected type (APValue::Profile).
TEST(ODRHash, ReflectionOfATypeHashesTheSameInTwoTranslationUnits) {
  std::string Code = std::string(Prelude) + "Q<^^int> q;";
  EXPECT_EQ(hashOfTemplateArgument(Code, TemplateArgument::StructuralValue),
            hashOfTemplateArgument(Code, TemplateArgument::StructuralValue));
}

TEST(ODRHash, ReflectionOfAClassHashesTheSameInTwoTranslationUnits) {
  std::string Code = std::string(Prelude) + "Q<^^Base> q;";
  EXPECT_EQ(hashOfTemplateArgument(Code, TemplateArgument::StructuralValue),
            hashOfTemplateArgument(Code, TemplateArgument::StructuralValue));
}

TEST(ODRHash, ReflectionsOfDifferentEntitiesHashDifferently) {
  std::string Int = std::string(Prelude) + "Q<^^int> q;";
  std::string Long = std::string(Prelude) + "Q<^^long> q;";
  std::string Class = std::string(Prelude) + "Q<^^Base> q;";
  unsigned HashOfInt =
      hashOfTemplateArgument(Int, TemplateArgument::StructuralValue);
  EXPECT_NE(HashOfInt,
            hashOfTemplateArgument(Long, TemplateArgument::StructuralValue));
  EXPECT_NE(HashOfInt,
            hashOfTemplateArgument(Class, TemplateArgument::StructuralValue));
}

} // namespace
