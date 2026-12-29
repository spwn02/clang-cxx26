//==- SemanticHighlightingTests.cpp - SemanticHighlighting tests-*- C++ -* -==//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Annotations.h"
#include "ClangdServer.h"
#include "Compiler.h"
#include "Config.h"
#include "Diagnostics.h"
#include "ParsedAST.h"
#include "Preamble.h"
#include "Protocol.h"
#include "SemanticHighlighting.h"
#include "SourceCode.h"
#include "SyncAPI.h"
#include "TestFS.h"
#include "TestTU.h"
#include "support/Threading.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/ScopedPrinter.h"
#include "llvm/Support/raw_ostream.h"
#include "gmock/gmock.h"
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <future>
#include <map>
#include <mutex>
#include <set>
#include <tuple>

namespace clang {
namespace clangd {
namespace {

using testing::ElementsAre;
using testing::IsEmpty;
using testing::SizeIs;

/// Annotates the input code with provided semantic highlightings. Results look
/// something like:
///   class $Class[[X]] {
///     $Primitive[[int]] $Field[[a]] = 0;
///   };
std::string annotate(llvm::StringRef Input,
                     llvm::ArrayRef<HighlightingToken> Tokens) {
  assert(llvm::is_sorted(
      Tokens, [](const HighlightingToken &L, const HighlightingToken &R) {
        return L.R.start < R.R.start;
      }));

  std::string Buf;
  llvm::raw_string_ostream OS(Buf);
  unsigned NextChar = 0;
  for (auto &T : Tokens) {
    unsigned StartOffset = llvm::cantFail(positionToOffset(Input, T.R.start));
    unsigned EndOffset = llvm::cantFail(positionToOffset(Input, T.R.end));
    assert(StartOffset <= EndOffset);
    assert(NextChar <= StartOffset);

    bool hasDef =
        T.Modifiers & (1 << uint32_t(HighlightingModifier::Definition));
    bool hasDecl =
        T.Modifiers & (1 << uint32_t(HighlightingModifier::Declaration));
    EXPECT_TRUE(!hasDef || hasDecl);

    OS << Input.substr(NextChar, StartOffset - NextChar);
    OS << '$' << T.Kind;
    for (unsigned I = 0;
         I <= static_cast<uint32_t>(HighlightingModifier::LastModifier); ++I) {
      if (T.Modifiers & (1 << I)) {
        // _decl_def is common and redundant, just print _def instead.
        if (I != uint32_t(HighlightingModifier::Declaration) || !hasDef)
          OS << '_' << static_cast<HighlightingModifier>(I);
      }
    }
    OS << "[[" << Input.substr(StartOffset, EndOffset - StartOffset) << "]]";
    NextChar = EndOffset;
  }
  OS << Input.substr(NextChar);
  return std::move(OS.str());
}

void checkHighlightings(llvm::StringRef Code,
                        std::vector<std::pair</*FileName*/ llvm::StringRef,
                                              /*FileContent*/ llvm::StringRef>>
                            AdditionalFiles = {},
                        uint32_t ModifierMask = -1,
                        std::vector<std::string> AdditionalArgs = {}) {
  Annotations Test(Code);
  TestTU TU;
  TU.Code = std::string(Test.code());

  TU.ExtraArgs.push_back("-std=c++20");
  TU.ExtraArgs.push_back("-xobjective-c++");
  TU.ExtraArgs.insert(std::end(TU.ExtraArgs), std::begin(AdditionalArgs),
                      std::end(AdditionalArgs));

  for (auto File : AdditionalFiles)
    TU.AdditionalFiles.insert({File.first, std::string(File.second)});
  auto AST = TU.build();
  auto Actual =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  for (auto &Token : Actual)
    Token.Modifiers &= ModifierMask;

  EXPECT_EQ(Code, annotate(Test.code(), Actual));
}

constexpr static uint32_t ScopeModifierMask =
    1 << unsigned(HighlightingModifier::FunctionScope) |
    1 << unsigned(HighlightingModifier::ClassScope) |
    1 << unsigned(HighlightingModifier::FileScope) |
    1 << unsigned(HighlightingModifier::GlobalScope);

// P4380 token sequences: the identifiers written in a literal are not
// resolved (they are raw tokens of code that does not exist yet), the
// interpolated expressions are ordinary code (#392).
TEST(SemanticHighlighting, TokenSequences) {
  Annotations Test(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
};
} // namespace std::meta
using std::meta::token_sequence;
consteval token_sequence f(int $param[[count]]) {
  return @@{ $raw[[foo]] = \($use[[count]]) };
}

  )cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  TU.ExtraArgs.push_back("-std=c++2d");
  auto AST = TU.build();
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto KindAt = [&](llvm::StringRef Name) {
    for (const auto &T : Tokens)
      if (T.R == Test.range(Name))
        return T.Kind;
    ADD_FAILURE() << "no highlighting for " << Name;
    return HighlightingKind::Unknown;
  };
  EXPECT_EQ(KindAt("param"), HighlightingKind::Parameter);
  EXPECT_EQ(KindAt("use"), HighlightingKind::Parameter);
  // (Raw identifiers are tagged as an unresolved dependent name, not as a
  // variable or a function.)
  EXPECT_NE(KindAt("raw"), HighlightingKind::Variable);
  EXPECT_NE(KindAt("raw"), HighlightingKind::Function);
}

TEST(SemanticHighlighting, QuoteTokenAcrossTemplateInstantiationsStaysDependent) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence { public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
};
}
using std::meta::token_sequence;
namespace left { struct T {}; int helper(T); }
namespace right { struct T {}; int helper(T); }
__macro invoke(token_sequence arg) { return @@{ $quoted[[helper]](\(arg)) }; }
template <class T> int use(T value) { return invoke!(value); }
int left_use() { return use(left::T{}); }
int right_use() { return use(right::T{}); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Tokens = getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto It = llvm::find_if(Tokens, [&](const HighlightingToken &Token) {
    return Token.R == Code.range("quoted");
  });
  ASSERT_NE(It, Tokens.end());
  EXPECT_TRUE(It->Modifiers &
              (1 << unsigned(HighlightingModifier::DependentName)));
}

TEST(SemanticHighlighting, ResolvedQuoteBodyTokens) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &)
      -> token_sequence;
  friend consteval bool operator==(const token_sequence &,
                                   const token_sequence &);
};
} // namespace std::meta
using std::meta::token_sequence;
struct Point { int x; };
int helper(int v) { return v; }
namespace n1 { int pick() { return 1; } }
namespace n2 { int pick() { return 2; } }
__macro ref_it(int v) { return @@{ $q_helper[[helper]](\(v)) + $q_point[[Point]]{1}.$q_x[[x]] }; }
__macro decl_it() { return @@{ int $q_made[[made]] = 0; }; }
__macro pick_it() { return @@{ $q_pick[[pick]]() }; }
__macro unused_it() { return @@{ $q_unused[[helper]](0) }; }
__macro tpl_it() { return @@{ $q_tpl_helper[[helper]](1) }; }
int a1() { return ref_it!(1); }
int a2() { return ref_it!(2); }
int d1() { decl_it!(); return made; }
int p1() { using namespace n1; return pick_it!(); }
int p2() { using namespace n2; return pick_it!(); }
template <class T> int tpl() { return tpl_it!(); }
int tpl_use() { return tpl<int>(); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto TokenAt = [&](llvm::StringRef Name) -> const HighlightingToken * {
    for (const auto &Token : Tokens)
      if (Token.R == Code.range(Name))
        return &Token;
    return nullptr;
  };
  auto CheckKind = [&](llvm::StringRef Name, HighlightingKind Kind) {
    const auto *Token = TokenAt(Name);
    EXPECT_NE(Token, nullptr) << Name;
    if (!Token)
      return;
    EXPECT_EQ(Token->Kind, Kind) << Name;
  };
  CheckKind("q_helper", HighlightingKind::Function);
  CheckKind("q_point", HighlightingKind::Class);
  CheckKind("q_x", HighlightingKind::Field);
  CheckKind("q_made", HighlightingKind::LocalVariable);
  ASSERT_NE(TokenAt("q_made"), nullptr);
  EXPECT_TRUE(TokenAt("q_made")->Modifiers &
              (1 << unsigned(HighlightingModifier::Declaration)));
  EXPECT_TRUE(TokenAt("q_made")->Modifiers &
              (1 << unsigned(HighlightingModifier::Definition)));
  CheckKind("q_pick", HighlightingKind::Unknown);
  ASSERT_NE(TokenAt("q_pick"), nullptr);
  EXPECT_TRUE(TokenAt("q_pick")->Modifiers &
              (1 << unsigned(HighlightingModifier::DependentName)));
  CheckKind("q_unused", HighlightingKind::Unknown);
  ASSERT_NE(TokenAt("q_unused"), nullptr);
  EXPECT_TRUE(TokenAt("q_unused")->Modifiers &
              (1 << unsigned(HighlightingModifier::DependentName)));
  CheckKind("q_tpl_helper", HighlightingKind::Function);
}

TEST(SemanticHighlighting, DeclMacroRawArgument) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &)
      -> token_sequence;
  friend consteval bool operator==(const token_sequence &,
                                   const token_sequence &);
};
} // namespace std::meta
using std::meta::token_sequence;
__macro declare_it(token_sequence name) { return @@{ int \(name) = 1; }; }
__macro mk_struct(token_sequence name) {
  return @@{ struct \(name) { \(name)() = default; int x; }; };
}
__macro mk_full(token_sequence name) {
  return @@{ struct \(name) { constexpr \(name)() = default; ~\(name)() {} }; };
}
__macro ex(token_sequence t) { return @@{ \(t) + 1 }; }
declare_it!($arg[[zz]]);
$mk_struct[[mk_struct]]!($aa[[aa]]);
mk_full!($ee[[ee]]);
int use_zz() { return zz; }
int use_a() { aa a{}; return a.x + $ex[[ex]]!(zz); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto TokenAt = [&](llvm::StringRef Name) -> const HighlightingToken * {
    auto It = llvm::find_if(Tokens, [&](const HighlightingToken &Token) {
      return Token.R == Code.range(Name);
    });
    return It == Tokens.end() ? nullptr : &*It;
  };
  auto Has = [](const HighlightingToken *Tok, HighlightingModifier M) {
    return (Tok->Modifiers & (1 << unsigned(M))) != 0;
  };
  const HighlightingToken *Arg = TokenAt("arg");
  ASSERT_NE(Arg, nullptr);
  EXPECT_EQ(Arg->Kind, HighlightingKind::Variable);
  EXPECT_TRUE(Has(Arg, HighlightingModifier::Definition));
  // The name of an expression macro is a macro where it is invoked, in
  // declaration and in expression position (#582).
  for (llvm::StringRef Name : {"mk_struct", "ex"}) {
    const HighlightingToken *Macro = TokenAt(Name);
    ASSERT_NE(Macro, nullptr) << Name;
    EXPECT_EQ(Macro->Kind, HighlightingKind::Macro) << Name;
  }
  // The type name token is the class declaration, not the constructor or the
  // destructor the macro makes at the same token (#582).
  for (llvm::StringRef Name : {"aa", "ee"}) {
    const HighlightingToken *Class = TokenAt(Name);
    ASSERT_NE(Class, nullptr) << Name;
    EXPECT_EQ(Class->Kind, HighlightingKind::Class) << Name;
    EXPECT_TRUE(Has(Class, HighlightingModifier::Declaration)) << Name;
    EXPECT_TRUE(Has(Class, HighlightingModifier::Definition)) << Name;
    EXPECT_FALSE(Has(Class, HighlightingModifier::ConstructorOrDestructor))
        << Name;
  }
}

// The label operand of a C++29 `break label;` / `continue label;` is a use of
// the label, like the one of a `goto`.
TEST(SemanticHighlighting, NamedBreakContinue) {
  checkHighlightings(R"cpp(
    void $Function_def[[f]]() {
      $Label_decl[[outer]]:
      for (;;) {
        for (;;) {
          if (true) break $Label[[outer]];
          continue $Label[[outer]];
        }
      }
    }
  )cpp",
                     {}, ~ScopeModifierMask, {"-std=c++29"});
}

TEST(SemanticHighlighting, DoExpressions) {
  checkHighlightings(R"cpp(
    int $Function_def[[f]](bool $Parameter_def[[b]]) {
      return do [$LocalVariable_def[[cap]] = 1] -> int {
        int $LocalVariable_def[[x]] = $LocalVariable[[cap]];
        if ($Parameter[[b]]) do_return $LocalVariable[[x]];
        do_return $LocalVariable[[x]] $Operator[[+]] 1;
      };
    }
  )cpp",
                     {}, ~ScopeModifierMask, {"-std=c++29"});
}

TEST(SemanticHighlighting, PatternMatching) {
  // The variables a pattern declares are local variable definitions, and
  // their uses are local variables.
  checkHighlightings(R"cpp(
      #define $Macro_decl[[ONE]] 1
      struct $Class_def[[P]] { int $Field_decl[[a]], $Field_decl[[b]]; };
      int $Function_def[[f]](int $Parameter_def[[x]], $Class[[P]] $Parameter_def[[p]]) {
        if ($Keyword[[case]] [0, $Primitive_deduced_defaultLibrary[[auto]] $LocalVariable_def[[b]]] = $Parameter[[p]])
          return $LocalVariable[[b]];
        if ($Keyword[[match]] ($Parameter[[x]], $Keyword[[case]] 1))
          return 1;
        while ($Keyword[[case]] [0, 1] or [1, 0] = $Parameter[[p]] $Operator[[and]] $Keyword[[case]] 2 = $Parameter[[x]])
          return 2;
        int $LocalVariable_def[[r]][2] = {};
        for ($Keyword[[case]] 1 : $LocalVariable[[r]])
          return 3;
        if ($Keyword[[match]] ($Parameter[[x]], $Keyword[[case]] $Macro[[ONE]]))
          return 4;
        return $Keyword[[match]] ($Parameter[[x]]) {
          case $Primitive_deduced_defaultLibrary[[auto]] $LocalVariable_def[[y]] if ($LocalVariable[[y]] $Operator[[>]] 5) => $LocalVariable[[y]];
          case _ => 0;
        };
      }
    )cpp",
                     {}, ~ScopeModifierMask, {"-std=c++2d"});
}

TEST(SemanticHighlighting, GetsCorrectTokens) {
  const char *TestCases[] = {
      R"cpp(
      struct $Class_def[[AS]] {
        double $Field_decl[[SomeMember]];
      };
      struct {
      } $Variable_def[[S]];
      void $Function_def[[foo]](int $Parameter_def[[A]], $Class[[AS]] $Parameter_def[[As]]) {
        $Primitive_deduced_defaultLibrary[[auto]] $LocalVariable_def[[VeryLongVariableName]] = 12312;
        $Class[[AS]]     $LocalVariable_def[[AA]];
        $Primitive_deduced_defaultLibrary[[auto]] $LocalVariable_def[[L]] = $LocalVariable[[AA]].$Field[[SomeMember]] $Operator[[+]] $Parameter[[A]];
        auto $LocalVariable_def[[FN]] = [ $LocalVariable[[AA]]](int $Parameter_def[[A]]) -> void {};
        $LocalVariable[[FN]]$Operator_userDefined[[(]]12312$Operator_userDefined[[)]];
      }
    )cpp",
      R"cpp(
      void $Function_decl[[foo]](int);
      void $Function_decl[[Gah]]();
      void $Function_def[[foo]]() {
        auto $LocalVariable_def[[Bou]] = $Function[[Gah]];
      }
      struct $Class_def[[A]] {
        void $Method_decl[[abc]]();
      };
    )cpp",
      R"cpp(
      namespace $Namespace_decl[[abc]] {
        template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        struct $Class_def[[A]] {
          $TemplateParameter[[T]] $Field_decl[[t]];
        };
      }
      template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
      struct $Class_def[[C]] : $Namespace[[abc]]::$Class[[A]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]] {
        typename $TemplateParameter[[T]]::$Type_dependentName[[A]]* $Field_decl[[D]];
      };
      $Namespace[[abc]]::$Class[[A]]$Bracket[[<]]int$Bracket[[>]] $Variable_def[[AA]];
      typedef $Namespace[[abc]]::$Class[[A]]$Bracket[[<]]int$Bracket[[>]] $Class_decl[[AAA]];
      struct $Class_def[[B]] {
        $Class_decl_constrDestr[[B]]();
        ~$Class_decl_constrDestr[[B]]();
        void operator$Operator_decl[[<<]]($Class[[B]]);
        $Class[[AAA]] $Field_decl[[AA]];
      };
      $Class[[B]]::$Class_def_constrDestr[[B]]() {}
      $Class[[B]]::~$Class_def_constrDestr[[B]]() {}
      void $Function_def[[f]] () {
        $Class[[B]] $LocalVariable_def[[BB]] = $Class[[B]]();
        $LocalVariable[[BB]].~$Class_constrDestr[[B]]();
        $Class[[B]]();
      }
    )cpp",
      R"cpp(
      enum class $Enum_decl[[E]] {
        $EnumConstant_decl_readonly[[A]],
        $EnumConstant_decl_readonly[[B]],
      };
      enum $Enum_decl[[EE]] {
        $EnumConstant_decl_readonly[[Hi]],
      };
      struct $Class_def[[A]] {
        $Enum[[E]] $Field_decl[[EEE]];
        $Enum[[EE]] $Field_decl[[EEEE]];
      };
      int $Variable_def[[I]] = $EnumConstant_readonly[[Hi]];
      $Enum[[E]] $Variable_def[[L]] = $Enum[[E]]::$EnumConstant_readonly[[B]];
    )cpp",
      R"cpp(
      namespace $Namespace_decl[[abc]] {
        namespace {}
        namespace $Namespace_decl[[bcd]] {
          struct $Class_def[[A]] {};
          namespace $Namespace_decl[[cde]] {
            struct $Class_def[[A]] {
              enum class $Enum_decl[[B]] {
                $EnumConstant_decl_readonly[[Hi]],
              };
            };
          }
        }
      }
      using namespace $Namespace[[abc]]::$Namespace[[bcd]];
      namespace $Namespace_decl[[vwz]] =
            $Namespace[[abc]]::$Namespace[[bcd]]::$Namespace[[cde]];
      $Namespace[[abc]]::$Namespace[[bcd]]::$Class[[A]] $Variable_def[[AA]];
      $Namespace[[vwz]]::$Class[[A]]::$Enum[[B]] $Variable_def[[AAA]] =
            $Namespace[[vwz]]::$Class[[A]]::$Enum[[B]]::$EnumConstant_readonly[[Hi]];
      ::$Namespace[[vwz]]::$Class[[A]] $Variable_def[[B]];
      ::$Namespace[[abc]]::$Namespace[[bcd]]::$Class[[A]] $Variable_def[[BB]];
    )cpp",
      R"cpp(
      struct $Class_def[[D]] {
        double $Field_decl[[C]];
      };
      struct $Class_def[[A]] {
        double $Field_decl[[B]];
        $Class[[D]] $Field_decl[[E]];
        static double $StaticField_decl_static[[S]];
        static void $StaticMethod_def_static[[bar]]() {}
        void $Method_def[[foo]]() {
          $Field[[B]] $Operator[[=]] 123;
          this->$Field[[B]] $Operator[[=]] 156;
          this->$Method[[foo]]();
          $Method[[foo]]();
          $StaticMethod_static[[bar]]();
          $StaticField_static[[S]] $Operator[[=]] 90.1;
        }
      };
      void $Function_def[[foo]]() {
        $Class[[A]] $LocalVariable_def[[AA]];
        $LocalVariable[[AA]].$Field[[B]] $Operator[[+=]] 2;
        $LocalVariable[[AA]].$Method[[foo]]();
        $LocalVariable[[AA]].$Field[[E]].$Field[[C]];
        $Class[[A]]::$StaticField_static[[S]] $Operator[[=]] 90;
      }
    )cpp",
      R"cpp(
      struct $Class_def[[AA]] {
        int $Field_decl[[A]];
      };
      int $Variable_def[[B]];
      $Class[[AA]] $Variable_def[[A]]{$Variable[[B]]};
    )cpp",
      R"cpp(
      namespace $Namespace_decl[[a]] {
        struct $Class_def[[A]] {};
        typedef char $Primitive_decl[[C]];
      }
      typedef $Namespace[[a]]::$Class[[A]] $Class_decl[[B]];
      using $Class_decl[[BB]] = $Namespace[[a]]::$Class[[A]];
      enum class $Enum_decl[[E]] {};
      typedef $Enum[[E]] $Enum_decl[[C]];
      typedef $Enum[[C]] $Enum_decl[[CC]];
      using $Enum_decl[[CD]] = $Enum[[CC]];
      $Enum[[CC]] $Function_decl[[f]]($Class[[B]]);
      $Enum[[CD]] $Function_decl[[f]]($Class[[BB]]);
      typedef $Namespace[[a]]::$Primitive[[C]] $Primitive_decl[[PC]];
      typedef float $Primitive_decl[[F]];
    )cpp",
      R"cpp(
      template$Bracket[[<]]typename $TemplateParameter_def[[T]], typename = void$Bracket[[>]]
      class $Class_def[[A]] {
        $TemplateParameter[[T]] $Field_decl[[AA]];
        $TemplateParameter[[T]] $Method_decl[[foo]]();
      };
      template$Bracket[[<]]class $TemplateParameter_def[[TT]]$Bracket[[>]]
      class $Class_def[[B]] {
        $Class[[A]]$Bracket[[<]]$TemplateParameter[[TT]]$Bracket[[>]] $Field_decl[[AA]];
      };
      template$Bracket[[<]]class $TemplateParameter_def[[TT]], class $TemplateParameter_def[[GG]]$Bracket[[>]]
      class $Class_def[[BB]] {};
      template$Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      class $Class_def[[BB]]$Bracket[[<]]$TemplateParameter[[T]], int$Bracket[[>]] {};
      template$Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      class $Class_def[[BB]]$Bracket[[<]]$TemplateParameter[[T]], $TemplateParameter[[T]]*$Bracket[[>]] {};

      template$Bracket[[<]]template$Bracket[[<]]class$Bracket[[>]] class $TemplateParameter_def[[T]], class $TemplateParameter_def[[C]]$Bracket[[>]]
      $TemplateParameter[[T]]$Bracket[[<]]$TemplateParameter[[C]]$Bracket[[>]] $Function_decl[[f]]();

      template$Bracket[[<]]typename$Bracket[[>]]
      class $Class_def[[Foo]] {};

      template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
      void $Function_decl[[foo]]($TemplateParameter[[T]] ...);
    )cpp",
      R"cpp(
      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      struct $Class_def[[Tmpl]] {$TemplateParameter[[T]] $Field_decl[[x]] = 0;};
      extern template struct $Class_def[[Tmpl]]$Bracket[[<]]float$Bracket[[>]];
      template struct $Class_def[[Tmpl]]$Bracket[[<]]double$Bracket[[>]];
    )cpp",
      // This test is to guard against highlightings disappearing when using
      // conversion operators as their behaviour in the clang AST differ from
      // other CXXMethodDecls.
      R"cpp(
      class $Class_def[[Foo]] {};
      struct $Class_def[[Bar]] {
        explicit operator $Class[[Foo]]*() const;
        explicit operator int() const;
        operator $Class[[Foo]]();
      };
      void $Function_def[[f]]() {
        $Class[[Bar]] $LocalVariable_def[[B]];
        $Class[[Foo]] $LocalVariable_def[[F]] = $LocalVariable[[B]];
        $Class[[Foo]] *$LocalVariable_def[[FP]] = ($Class[[Foo]]*)$LocalVariable[[B]];
        int $LocalVariable_def[[I]] = (int)$LocalVariable[[B]];
      }
    )cpp",
      R"cpp(
      struct $Class_def[[B]] {};
      struct $Class_def[[A]] {
        $Class[[B]] $Field_decl[[BB]];
        $Class[[A]] &operator$Operator_decl[[=]]($Class[[A]] &&$Parameter_def[[O]]);
      };

      $Class[[A]] &$Class[[A]]::operator$Operator_def[[=]]($Class[[A]] &&$Parameter_def[[O]]) = default;
    )cpp",
      R"cpp(
      enum $Enum_decl[[En]] {
        $EnumConstant_decl_readonly[[EC]],
      };
      class $Class_def[[Foo]] {};
      class $Class_def[[Bar]] {
      public:
        $Class[[Foo]] $Field_decl[[Fo]];
        $Enum[[En]] $Field_decl[[E]];
        int $Field_decl[[I]];
        $Class_def_constrDestr[[Bar]] ($Class[[Foo]] $Parameter_def[[F]],
                $Enum[[En]] $Parameter_def[[E]])
        : $Field[[Fo]] ($Parameter[[F]]), $Field[[E]] ($Parameter[[E]]),
          $Field[[I]] (123) {}
      };
      class $Class_def[[Bar2]] : public $Class[[Bar]] {
        $Class_def_constrDestr[[Bar2]]() : $Class[[Bar]]($Class[[Foo]](), $EnumConstant_readonly[[EC]]) {}
      };
    )cpp",
      R"cpp(
      enum $Enum_decl[[E]] {
        $EnumConstant_decl_readonly[[E]],
      };
      class $Class_def[[Foo]] {};
      $Enum_deduced[[auto]] $Variable_def[[AE]] = $Enum[[E]]::$EnumConstant_readonly[[E]];
      $Class_deduced[[auto]] $Variable_def[[AF]] = $Class[[Foo]]();
      $Class_deduced[[decltype]](auto) $Variable_def[[AF2]] = $Class[[Foo]]();
      $Class_deduced[[auto]] *$Variable_def[[AFP]] = $Operator[[&]]$Variable[[AF]];
      $Enum_deduced[[auto]] &$Variable_def[[AER]] = $Variable[[AE]];
      $Primitive_deduced_defaultLibrary[[auto]] $Variable_def[[Form]] = 10.2 $Operator[[+]] 2 $Operator[[*]] 4;
      $Primitive_deduced_defaultLibrary[[decltype]]($Variable[[Form]]) $Variable_def[[F]] = 10;
      auto $Variable_def[[Fun]] = []()->void{};
    )cpp",
      R"cpp(
      class $Class_def[[G]] {};
      template$Bracket[[<]]$Class[[G]] *$TemplateParameter_def_readonly[[U]]$Bracket[[>]]
      class $Class_def[[GP]] {};
      template$Bracket[[<]]$Class[[G]] &$TemplateParameter_def_readonly[[U]]$Bracket[[>]]
      class $Class_def[[GR]] {};
      template$Bracket[[<]]int *$TemplateParameter_def_readonly[[U]]$Bracket[[>]]
      class $Class_def[[IP]] {
        void $Method_def[[f]]() {
          $Operator[[*]]$TemplateParameter_readonly[[U]] $Operator[[+=]] 5;
        }
      };
      template$Bracket[[<]]unsigned $TemplateParameter_def_readonly[[U]] = 2$Bracket[[>]]
      class $Class_def[[Foo]] {
        void $Method_def[[f]]() {
          for(int $LocalVariable_def[[I]] = 0;
            $LocalVariable[[I]] $Operator[[<]] $TemplateParameter_readonly[[U]];) {}
        }
      };

      $Class[[G]] $Variable_def[[L]];
      void $Function_def[[f]]() {
        $Class[[Foo]]$Bracket[[<]]123$Bracket[[>]] $LocalVariable_def[[F]];
        $Class[[GP]]$Bracket[[<]]$Operator[[&]]$Variable[[L]]$Bracket[[>]] $LocalVariable_def[[LL]];
        $Class[[GR]]$Bracket[[<]]$Variable[[L]]$Bracket[[>]] $LocalVariable_def[[LLL]];
      }
    )cpp",
      R"cpp(
      template$Bracket[[<]]typename $TemplateParameter_def[[T]],
        void ($TemplateParameter[[T]]::*$TemplateParameter_def_readonly[[method]])(int)$Bracket[[>]]
      struct $Class_def[[G]] {
        void $Method_def[[foo]](
            $TemplateParameter[[T]] *$Parameter_def[[O]]) {
          ($Parameter[[O]]$Operator_userDefined[[->*]]$TemplateParameter_readonly[[method]])(10);

        }
      };
      struct $Class_def[[F]] {
        void $Method_decl[[f]](int);
      };
      template$Bracket[[<]]void (*$TemplateParameter_def_readonly[[Func]])()$Bracket[[>]]
      struct $Class_def[[A]] {
        void $Method_def[[f]]() {
          ($Operator[[*]]$TemplateParameter_readonly[[Func]])();
        }
      };

      void $Function_def[[foo]]() {
        $Class[[F]] $LocalVariable_def[[FF]];
        $Class[[G]]$Bracket[[<]]$Class[[F]], $Operator[[&]]$Class[[F]]::$Method[[f]]$Bracket[[>]] $LocalVariable_def[[GG]];
        $LocalVariable[[GG]].$Method[[foo]]($Operator[[&]]$LocalVariable_usedAsMutablePointer[[FF]]);
        $Class[[A]]$Bracket[[<]]$Function[[foo]]$Bracket[[>]] $LocalVariable_def[[AA]];
      }
    )cpp",
      // Tokens that share a source range but have conflicting Kinds are not
      // highlighted.
      R"cpp(
      #define $Macro_decl[[DEF_MULTIPLE]](X) namespace X { class X { int X; }; }
      #define $Macro_decl[[DEF_CLASS]](T) class T {};
      // Preamble ends.
      $Macro[[DEF_MULTIPLE]](XYZ);
      $Macro[[DEF_MULTIPLE]](XYZW);
      $Macro[[DEF_CLASS]]($Class_def[[A]])
      #define $Macro_decl[[MACRO_CONCAT]](X, V, T) T foo##X = V
      #define $Macro_decl[[DEF_VAR]](X, V) int X = V
      #define $Macro_decl[[DEF_VAR_T]](T, X, V) T X = V
      #define $Macro_decl[[DEF_VAR_REV]](V, X) $Macro[[DEF_VAR]](X, V)
      #define $Macro_decl[[CPY]](X) X
      #define $Macro_decl[[DEF_VAR_TYPE]](X, Y) X Y
      #define $Macro_decl[[SOME_NAME]] variable
      #define $Macro_decl[[SOME_NAME_SET]] variable2 = 123
      #define $Macro_decl[[INC_VAR]](X) X += 2
      void $Function_def[[foo]]() {
        $Macro[[DEF_VAR]]($LocalVariable_def[[X]],  123);
        $Macro[[DEF_VAR_REV]](908, $LocalVariable_def[[XY]]);
        int $Macro[[CPY]]( $LocalVariable_def[[XX]] );
        $Macro[[DEF_VAR_TYPE]]($Class[[A]], $LocalVariable_def[[AA]]);
        double $Macro[[SOME_NAME]];
        int $Macro[[SOME_NAME_SET]];
        $LocalVariable[[variable]] $Operator[[=]] 20.1;
        $Macro[[MACRO_CONCAT]](var, 2, float);
        $Macro[[DEF_VAR_T]]($Class[[A]], $Macro[[CPY]](
              $Macro[[CPY]]($LocalVariable_def[[Nested]])),
            $Macro[[CPY]]($Class[[A]]()));
        $Macro[[INC_VAR]]($LocalVariable[[variable]]);
      }
      void $Macro[[SOME_NAME]]();
      $Macro[[DEF_VAR]]($Variable_def[[MMMMM]], 567);
      $Macro[[DEF_VAR_REV]](756, $Variable_def[[AB]]);

      #define $Macro_decl[[CALL_FN]](F) F();
      #define $Macro_decl[[DEF_FN]](F) void F ()
      $Macro[[DEF_FN]]($Function_def[[g]]) {
        $Macro[[CALL_FN]]($Function[[foo]]);
      }
    )cpp",
      R"cpp(
      #define $Macro_decl[[fail]](expr) expr
      #define $Macro_decl[[assert]](COND) if (!(COND)) { $Macro[[fail]]("assertion failed" #COND); }
      // Preamble ends.
      int $Variable_def[[x]];
      int $Variable_def[[y]];
      int $Function_decl[[f]]();
      void $Function_def[[foo]]() {
        $Macro[[assert]]($Variable[[x]] $Operator[[!=]] $Variable[[y]]);
        $Macro[[assert]]($Variable[[x]] $Operator[[!=]] $Function[[f]]());
      }
    )cpp",
      // highlighting all macro references
      R"cpp(
      #ifndef $Macro[[name]]
      #define $Macro_decl[[name]]
      #endif

      #define $Macro_decl[[test]]
      #undef $Macro[[test]]
      #ifdef $Macro[[test]]
      #endif

      #if defined($Macro[[test]])
      #endif
    )cpp",
      R"cpp(
      struct $Class_def[[S]] {
        float $Field_decl[[Value]];
        $Class[[S]] *$Field_decl[[Next]];
      };
      $Class[[S]] $Variable_def[[Global]][2] = {$Class[[S]](), $Class[[S]]()};
      auto [$Variable_decl[[G1]], $Variable_decl[[G2]]] = $Variable[[Global]];
      void $Function_def[[f]]($Class[[S]] $Parameter_def[[P]]) {
        int $LocalVariable_def[[A]][2] = {1,2};
        auto [$LocalVariable_decl[[B1]], $LocalVariable_decl[[B2]]] = $LocalVariable[[A]];
        auto [$LocalVariable_decl[[G1]], $LocalVariable_decl[[G2]]] = $Variable[[Global]];
        $Class_deduced[[auto]] [$LocalVariable_decl[[P1]], $LocalVariable_decl[[P2]]] = $Parameter[[P]];
        // Highlights references to BindingDecls.
        $LocalVariable[[B1]]$Operator[[++]];
      }
    )cpp",
      R"cpp(
      template$Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      class $Class_def[[A]] {
        using $TemplateParameter_decl[[TemplateParam1]] = $TemplateParameter[[T]];
        typedef $TemplateParameter[[T]] $TemplateParameter_decl[[TemplateParam2]];
        using $Primitive_decl[[IntType]] = int;

        using $Typedef_decl[[Pointer]] = $TemplateParameter[[T]] *;
        using $Typedef_decl[[LVReference]] = $TemplateParameter[[T]] &;
        using $Typedef_decl[[RVReference]] = $TemplateParameter[[T]]&&;
        using $Typedef_decl[[Array]] = $TemplateParameter[[T]]*[3];
        using $Typedef_decl[[MemberPointer]] = int ($Class[[A]]::*)(int);

        // Use various previously defined typedefs in a function type.
        void $Method_decl[[func]](
          $Typedef[[Pointer]], $Typedef[[LVReference]], $Typedef[[RVReference]],
          $Typedef[[Array]], $Typedef[[MemberPointer]]);
      };
    )cpp",
      R"cpp(
      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      void $Function_decl[[phase1]]($TemplateParameter[[T]]);
      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      void $Function_def[[foo]]($TemplateParameter[[T]] $Parameter_def[[P]]) {
        $Function[[phase1]]($Parameter[[P]]);
        $Unknown_dependentName[[phase2]]($Parameter[[P]]);
      }
    )cpp",
      R"cpp(
      class $Class_def[[A]] {
        template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
        void $Method_decl[[bar]]($TemplateParameter[[T]]);
      };

      template $Bracket[[<]]class $TemplateParameter_def[[U]]$Bracket[[>]]
      void $Function_def[[foo]]($TemplateParameter[[U]] $Parameter_def[[P]]) {
        $Class[[A]]().$Method[[bar]]($Parameter[[P]]);
      }
    )cpp",
      R"cpp(
      struct $Class_def[[A]] {
        template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
        static void $StaticMethod_decl_static[[foo]]($TemplateParameter[[T]]);
      };

      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      struct $Class_def[[B]] {
        void $Method_def[[bar]]() {
          $Class[[A]]::$StaticMethod_static[[foo]]($TemplateParameter[[T]]());
        }
      };
    )cpp",
      R"cpp(
      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      void $Function_decl[[foo]](typename $TemplateParameter[[T]]::$Type_dependentName[[Type]]
                                            = $TemplateParameter[[T]]::$Unknown_dependentName[[val]]);
    )cpp",
      R"cpp(
      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      void $Function_def[[foo]]($TemplateParameter[[T]] $Parameter_def[[P]]) {
        $Parameter[[P]].$Unknown_dependentName[[Field]];
      }
    )cpp",
      R"cpp(
      template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
      class $Class_def[[A]] {
        int $Method_def[[foo]]() {
          return $TemplateParameter[[T]]::$Unknown_dependentName[[Field]];
        }
      };
    )cpp",
      // Highlighting the using decl as the underlying using shadow decl.
      R"cpp(
      void $Function_decl[[foo]]();
      using ::$Function[[foo]];
    )cpp",
      // Highlighting of template template arguments.
      R"cpp(
      template $Bracket[[<]]template $Bracket[[<]]class$Bracket[[>]] class $TemplateParameter_def[[TT]],
                template $Bracket[[<]]class$Bracket[[>]] class ...$TemplateParameter_def[[TTs]]$Bracket[[>]]
      struct $Class_def[[Foo]] {
        $Class[[Foo]]$Bracket[[<]]$TemplateParameter[[TT]], $TemplateParameter[[TTs]]...$Bracket[[>]]
          *$Field_decl[[t]];
      };
    )cpp",
      // Inactive code highlighting
      R"cpp(
      // Code in the preamble.
      // Inactive lines get an empty InactiveCode token at the beginning.
      #ifdef $Macro[[test]]
$InactiveCode[[int Inactive1;]]
      #endif

      // A declaration to cause the preamble to end.
      int $Variable_def[[EndPreamble]];

      // Code after the preamble.
      // Code inside inactive blocks does not get regular highlightings
      // because it's not part of the AST.
      #define $Macro_decl[[test2]]
      #if defined($Macro[[test]])
$InactiveCode[[int Inactive2;]]
      #elif defined($Macro[[test2]])
      int $Variable_def[[Active1]];
      #else
$InactiveCode[[int Inactive3;]]
      #endif

      #ifndef $Macro[[test]]
      int $Variable_def[[Active2]];
      #endif

      #ifdef $Macro[[test]]
$InactiveCode[[int Inactive4;]]
      #else
      int $Variable_def[[Active3]];
      #endif
    )cpp",
      // Argument to 'sizeof...'
      R"cpp(
      template $Bracket[[<]]typename... $TemplateParameter_def[[Elements]]$Bracket[[>]]
      struct $Class_def[[TupleSize]] {
        static const int $StaticField_decl_readonly_static[[size]] =
sizeof...($TemplateParameter[[Elements]]);
      };
    )cpp",
      // More dependent types
      R"cpp(
      template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
      struct $Class_def[[Waldo]] {
        using $Typedef_decl[[Location1]] = typename $TemplateParameter[[T]]
            ::$Type_dependentName[[Resolver]]::$Type_dependentName[[Location]];
        using $Typedef_decl[[Location2]] = typename $TemplateParameter[[T]]
            ::template $Type_dependentName[[Resolver]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]
            ::$Type_dependentName[[Location]];
        using $Typedef_decl[[Location3]] = typename $TemplateParameter[[T]]
            ::$Type_dependentName[[Resolver]]
            ::template $Type_dependentName[[Location]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]];
        static const int $StaticField_decl_readonly_static[[Value]] = $TemplateParameter[[T]]
            ::$Type_dependentName[[Resolver]]::$Unknown_dependentName[[Value]];
      };
    )cpp",
      // Dependent name with heuristic target
      R"cpp(
      template $Bracket[[<]]typename$Bracket[[>]]
      struct $Class_def[[Foo]] {
        int $Field_decl[[Waldo]];
        void $Method_def[[bar]]() {
          $Class[[Foo]]().$Field[[Waldo]];
        }
        template $Bracket[[<]]typename $TemplateParameter_def[[U]]$Bracket[[>]]
        void $Method_def[[bar1]]() {
          $Class[[Foo]]$Bracket[[<]]$TemplateParameter[[U]]$Bracket[[>]]().$Field_dependentName[[Waldo]];
        }

        void $Method_decl[[Overload]]();
        void $Method_decl_readonly[[Overload]]() const;
      };
      template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
      void $Function_def[[baz]]($Class[[Foo]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]] $Parameter_def[[o]]) {
        $Parameter[[o]].$Method_readonly_dependentName[[Overload]]();
      }
    )cpp",
      // Concepts
      R"cpp(
      template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
      concept $Concept_decl[[Fooable]] =
          requires($TemplateParameter[[T]] $Parameter_def[[F]]) {
            $Parameter[[F]].$Unknown_dependentName[[foo]]();
          };
      template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
          requires $Concept[[Fooable]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]
      void $Function_def[[bar]]($TemplateParameter[[T]] $Parameter_def[[F]]) {
        $Parameter[[F]].$Unknown_dependentName[[foo]]();
      }

      struct $Class_def[[F]] {
        void $Method_def[[foo]]() {};
      };
      $Concept[[Fooable]] $Class_deduced[[auto]] $Variable_def[[f]] = $Class[[F]]();

      void $Function_def[[Bar]]($Concept[[Fooable]] $TemplateParameter[[auto]] $Parameter_def[[x]]) {}

      template$Bracket[[<]]$Concept[[Fooable]] auto $TemplateParameter_def_readonly[[x]]$Bracket[[>]] void $Function_def[[Boo]]() {}
      bool $Variable_def[[b]] = $Concept[[Fooable]]$Bracket[[<]]int$Bracket[[>]];
    )cpp",
      // Dependent template name
      R"cpp(
      template $Bracket[[<]]template $Bracket[[<]]typename$Bracket[[>]] class$Bracket[[>]] struct $Class_def[[A]] {};
      template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
      using $Typedef_decl[[W]] = $Class[[A]]$Bracket[[<]]
        $TemplateParameter[[T]]::template $Class_dependentName[[Waldo]]
      $Bracket[[>]];
    )cpp",
      R"cpp(
      class $Class_def_abstract[[Abstract]] {
      public:
        virtual void $Method_decl_abstract_virtual[[pure]]() = 0;
        virtual void $Method_decl_virtual[[impl]]();
      };
      void $Function_def[[foo]]($Class_abstract[[Abstract]]* $Parameter_def[[A]]) {
          $Parameter[[A]]->$Method_abstract_virtual[[pure]]();
          $Parameter[[A]]->$Method_virtual[[impl]]();
      }
      )cpp",
      R"cpp(
      <:[deprecated]:> int $Variable_def_deprecated[[x]];
      )cpp",
      R"cpp(
        // ObjC: Classes and methods
        @class $Class_decl[[Forward]];

        @interface $Class_def[[Foo]]
        @end
        @interface $Class_def[[Bar]] : $Class[[Foo]]
        -(id) $Method_decl[[x]]:(int)$Parameter_def[[a]] $Method_decl[[y]]:(int)$Parameter_def[[b]];
        +(instancetype)$StaticMethod_decl_static[[sharedInstance]];
        +(void) $StaticMethod_decl_static[[explode]];
        @end
        @implementation $Class_def[[Bar]]
        -(id) $Method_def[[x]]:(int)$Parameter_def[[a]] $Method_def[[y]]:(int)$Parameter_def[[b]] {
          return self;
        }
        +(instancetype)$StaticMethod_def_static[[sharedInstance]] { return 0; }
        +(void) $StaticMethod_def_static[[explode]] {}
        @end

        void $Function_def[[m]]($Class[[Bar]] *$Parameter_def[[b]]) {
          [$Parameter[[b]] $Method[[x]]:1 $Method[[y]]:2];
          [$Class[[Bar]] $StaticMethod_static[[explode]]];
        }
      )cpp",
      R"cpp(
        // ObjC: Protocols
        @protocol $Interface_def[[Protocol]]
        @end
        @protocol $Interface_def[[Protocol2]] <$Interface[[Protocol]]>
        @end
        @interface $Class_def[[Klass]] <$Interface[[Protocol]]>
        @end
        id<$Interface[[Protocol]]> $Variable_def[[x]];
      )cpp",
      R"cpp(
        // ObjC: Categories
        @interface $Class_def[[Foo]]
        @end
        @interface $Class[[Foo]]($Namespace_def[[Bar]])
        @end
        @implementation $Class[[Foo]]($Namespace_def[[Bar]])
        @end
      )cpp",
      R"cpp(
        // ObjC: Properties and Ivars.
        @interface $Class_def[[Foo]] {
          int $Field_decl[[_someProperty]];
        }
        @property(nonatomic, assign) int $Field_decl[[someProperty]];
        @property(readonly, class) $Class[[Foo]] *$Field_decl_readonly_static[[sharedInstance]];
        @end
        @implementation $Class_def[[Foo]]
        @synthesize someProperty = _someProperty;
        - (int)$Method_def[[otherMethod]] {
          return 0;
        }
        - (int)$Method_def[[doSomething]] {
          $Class[[Foo]].$Field_static[[sharedInstance]].$Field[[someProperty]] $Operator[[=]] 1;
          self.$Field[[someProperty]] $Operator[[=]] self.$Field[[someProperty]] $Operator[[+]] self.$Field[[otherMethod]] $Operator[[+]] 1;
          self->$Field[[_someProperty]] $Operator[[=]] $Field[[_someProperty]] $Operator[[+]] 1;
          return 0;
        }
        @end
      )cpp",
      // Member imported from dependent base
      R"cpp(
        template $Bracket[[<]]typename$Bracket[[>]] struct $Class_def[[Base]] {
          int $Field_decl[[member]];
        };
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        struct $Class_def[[Derived]] : $Class[[Base]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]] {
          using $Class[[Base]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]::$Field_dependentName[[member]];

          void $Method_def[[method]]() {
            (void)$Field_dependentName[[member]];
          }
        };
      )cpp",
      // Modifier for variables passed as non-const references
      R"cpp(
        struct $Class_def[[ClassWithOp]] {
            void operator$Operator_decl[[(]]$Operator_decl[[)]](int);
            void operator$Operator_decl[[(]]$Operator_decl[[)]](int, int &);
            void operator$Operator_decl[[(]]$Operator_decl[[)]](int, int, const int &);
            int &operator$Operator_decl[[[]]$Operator_decl[[]]](int &);
            int operator$Operator_decl[[[]]$Operator_decl[[]]](int) const;
        };
        struct $Class_def[[ClassWithStaticMember]] {
            static inline int $StaticField_def_static[[j]] = 0;
        };
        struct $Class_def[[ClassWithRefMembers]] {
          $Class_def_constrDestr[[ClassWithRefMembers]](int $Parameter_def[[i]])
            : $Field[[i1]]($Parameter[[i]]),
              $Field_readonly[[i2]]($Parameter[[i]]),
              $Field[[i3]]($Parameter_usedAsMutableReference[[i]]),
              $Field_readonly[[i4]]($Class[[ClassWithStaticMember]]::$StaticField_static[[j]]),
              $Field[[i5]]($Class[[ClassWithStaticMember]]::$StaticField_static_usedAsMutableReference[[j]])
          {}
          int $Field_decl[[i1]];
          const int &$Field_decl_readonly[[i2]];
          int &$Field_decl[[i3]];
          const int &$Field_decl_readonly[[i4]];
          int &$Field_decl[[i5]];
        };
        void $Function_def[[fun]](int, const int,
                                   int*, const int*,
                                   int&, const int&,
                                   int*&, const int*&, const int* const &,
                                   int**, int**&, int** const &,
                                   int = 123) {
          int $LocalVariable_def[[val]];
          int* $LocalVariable_def[[ptr]];
          const int* $LocalVariable_def_readonly[[constPtr]];
          int** $LocalVariable_def[[array]];
          $Function[[fun]]($LocalVariable[[val]], $LocalVariable[[val]],
                           $LocalVariable_usedAsMutablePointer[[ptr]], $LocalVariable_readonly[[constPtr]],
                           $LocalVariable_usedAsMutableReference[[val]], $LocalVariable[[val]],

                           $LocalVariable_usedAsMutableReference[[ptr]],
                           $LocalVariable_readonly_usedAsMutableReference[[constPtr]],
                           $LocalVariable_readonly[[constPtr]],

                           $LocalVariable_usedAsMutablePointer[[array]], $LocalVariable_usedAsMutableReference[[array]],
                           $LocalVariable[[array]]
                           );
          [](int){}$Operator_userDefined[[(]]$LocalVariable[[val]]$Operator_userDefined[[)]];
          [](int&){}$Operator_userDefined[[(]]$LocalVariable_usedAsMutableReference[[val]]$Operator_userDefined[[)]];
          [](const int&){}$Operator_userDefined[[(]]$LocalVariable[[val]]$Operator_userDefined[[)]];
          $Class[[ClassWithOp]] $LocalVariable_def[[c]];
          const $Class[[ClassWithOp]] $LocalVariable_def_readonly[[c2]];
          $LocalVariable[[c]]$Operator_userDefined[[(]]$LocalVariable[[val]]$Operator_userDefined[[)]];
          $LocalVariable[[c]]$Operator_userDefined[[(]]0, $LocalVariable_usedAsMutableReference[[val]]$Operator_userDefined[[)]];
          $LocalVariable[[c]]$Operator_userDefined[[(]]0, 0, $LocalVariable[[val]]$Operator_userDefined[[)]];
          $LocalVariable[[c]]$Operator_userDefined[[[]]$LocalVariable_usedAsMutableReference[[val]]$Operator_userDefined[[]]];
          $LocalVariable_readonly[[c2]]$Operator_userDefined[[[]]$LocalVariable[[val]]$Operator_userDefined[[]]];
        }
        struct $Class_def[[S]] {
          $Class_def_constrDestr[[S]](int&) {
            $Class[[S]] $LocalVariable_def[[s1]]($Field_usedAsMutableReference[[field]]);
            $Class[[S]] $LocalVariable_def[[s2]]($LocalVariable[[s1]].$Field_usedAsMutableReference[[field]]);

            $Class[[S]] $LocalVariable_def[[s3]]($StaticField_static_usedAsMutableReference[[staticField]]);
            $Class[[S]] $LocalVariable_def[[s4]]($Class[[S]]::$StaticField_static_usedAsMutableReference[[staticField]]);
          }
          int $Field_decl[[field]];
          static int $StaticField_decl_static[[staticField]];
        };
        template $Bracket[[<]]typename $TemplateParameter_def[[X]]$Bracket[[>]]
        void $Function_def[[foo]]($TemplateParameter[[X]]& $Parameter_def[[x]]) {
          // We do not support dependent types, so this one should *not* get the modifier.
          $Function[[foo]]($Parameter[[x]]);
        }
      )cpp",
      // init-captures
      R"cpp(
        void $Function_def[[foo]]() {
          int $LocalVariable_def[[a]], $LocalVariable_def[[b]];
          [ $LocalVariable_def[[c]] = $LocalVariable[[a]],
            $LocalVariable_def[[d]]($LocalVariable[[b]]) ]() {}$Operator_userDefined[[(]]$Operator_userDefined[[)]];
        }
      )cpp",
      // Enum base specifier
      R"cpp(
        using $Primitive_decl[[MyTypedef]] = int;
        enum $Enum_decl[[MyEnum]] : $Primitive[[MyTypedef]] {};
      )cpp",
      // Enum base specifier
      R"cpp(
        typedef int $Primitive_decl[[MyTypedef]];
        enum $Enum_decl[[MyEnum]] : $Primitive[[MyTypedef]] {};
      )cpp",
      // Using enum
      R"cpp(
      enum class $Enum_decl[[Color]] { $EnumConstant_decl_readonly[[Black]] };
      namespace $Namespace_decl[[ns]] {
        using enum $Enum[[Color]];
        $Enum[[Color]] $Variable_def[[ModelT]] = $EnumConstant[[Black]];
      }
      )cpp",
      // Issue 1096
      R"cpp(
        void $Function_decl[[Foo]]();
        // Use <: :> digraphs for deprecated attribute to avoid conflict with annotation syntax
        <:<:deprecated:>:> void $Function_decl_deprecated[[Foo]](int* $Parameter_def[[x]]);
        void $Function_decl[[Foo]](int $Parameter_def[[x]]);
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        void $Function_def[[Bar]]($TemplateParameter[[T]] $Parameter_def[[x]]) {
            $Function_deprecated[[Foo]]($Parameter[[x]]);
            $Function_deprecated[[Foo]]($Parameter[[x]]);
            $Function_deprecated[[Foo]]($Parameter[[x]]);
        }
      )cpp",
      // Predefined identifiers
      R"cpp(
        void $Function_def[[Foo]]() {
            const char *$LocalVariable_def_readonly[[s]] = $LocalVariable_readonly_static[[__func__]];
        }
      )cpp",
      // override and final
      R"cpp(
        class $Class_def_abstract[[Base]] { virtual void $Method_decl_abstract_virtual[[m]]() = 0; };
        class $Class_def[[override]] : public $Class_abstract[[Base]] { void $Method_decl_virtual[[m]]() $Modifier[[override]]; };
        class $Class_def[[final]] : public $Class[[override]] { void $Method_decl_virtual[[m]]() $Modifier[[override]] $Modifier[[final]]; };
      )cpp",
      // Issue 1222: readonly modifier for generic parameter
      R"cpp(
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        auto $Function_def[[foo]](const $TemplateParameter[[T]] $Parameter_def_readonly[[template_type]],
                                  const $TemplateParameter[[auto]] $Parameter_def_readonly[[auto_type]],
                                  const int $Parameter_def_readonly[[explicit_type]]) {
            return $Parameter_readonly[[template_type]]
                 $Operator_userDefined[[+]] $Parameter_readonly[[auto_type]]
                 $Operator_userDefined[[+]] $Parameter_readonly[[explicit_type]];
        }
      )cpp",
      // Explicit template specialization
      R"cpp(
        struct $Class_def[[Base]]{};
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        struct $Class_def[[S]] : public $Class[[Base]] {};
        template $Bracket[[<]]$Bracket[[>]]
        struct $Class_def[[S]]$Bracket[[<]]void$Bracket[[>]] : public $Class[[Base]] {};

        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        $TemplateParameter[[T]] $Variable_def[[x]] = {};
        template $Bracket[[<]]$Bracket[[>]]
        int $Variable_def[[x]]$Bracket[[<]]int$Bracket[[>]] = (int)sizeof($Class[[Base]]);
      )cpp",
      // operator calls in template
      R"cpp(
        template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]] class $Class_def[[C]] {
            bool $Method_def[[compare]]($TemplateParameter[[T]] $Parameter_def[[t1]], $TemplateParameter[[T]] $Parameter_def[[t2]]) { return $Parameter[[t1]] $Operator_userDefined[[==]] $Parameter[[t2]]; }
            $TemplateParameter[[T]] $Method_def[[deref]]($TemplateParameter[[T]] *$Parameter_def[[t]]) { return $Operator_userDefined[[*]]$Parameter[[t]]; }
        };
      )cpp",
      // new and delete
      R"cpp(
        struct $Class_def[[S]] { int *$Field_decl[[a]]; };
        void $Function_def[[f]]() {
          $Class[[S]] *$LocalVariable_def[[s]] = $Operator[[new]] $Class[[S]];
          $LocalVariable[[s]]->$Field[[a]] $Operator[[=]] $Operator[[new]] int[10];
          $Operator[[delete]][] $LocalVariable[[s]]->$Field[[a]];
          $Operator[[delete]] $LocalVariable[[s]];
        }
      )cpp",
      // explicit operator invocation
      R"cpp(
        struct $Class_def[[S]] {
            $Class[[S]] operator$Operator_decl[[+]](const $Class[[S]] &$Parameter_def_readonly[[other]]);
        };
        void $Function_def[[f]]() {
            $Class[[S]] $LocalVariable_def[[s]];
            $Class[[S]] $LocalVariable_def[[s2]] = $LocalVariable[[s]].operator$Operator_userDefined[[+]]($LocalVariable[[s]]);
        }
      )cpp",
      R"cpp(
        // Brackets support: C++ casts
        void $Function_def[[f]]() {
          struct $Class_def[[B]] { virtual ~$Class_decl_constrDestr[[B]](); };
          struct $Class_def[[D]] : public $Class[[B]] {};
          $Class[[B]] $LocalVariable_def[[b]];
          int $LocalVariable_def[[i]] = static_cast$Bracket[[<]]int$Bracket[[>]](3.5);
          void *$LocalVariable_def[[p]] = reinterpret_cast$Bracket[[<]]void *$Bracket[[>]](0);
          $Class[[D]] &$LocalVariable_def[[d]] = dynamic_cast$Bracket[[<]]$Class[[D]] &$Bracket[[>]]($LocalVariable[[b]]);
        }
      )cpp",
      // Brackets support: Nested template instantiations.
      R"cpp(
        template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]] struct $Class_def[[S]] {};
        void $Function_def[[f]]() {
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]$Bracket[[>]] $LocalVariable_def[[s1]];
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]\
$Bracket[[>]] $LocalVariable_def[[s2]];
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]$Bracket[[>]]$Bracket[[>]] $LocalVariable_def[[s3]];
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]\
$Bracket[[>]]$Bracket[[>]] $LocalVariable_def[[s4]];
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]\
  $Bracket[[>]]$Bracket[[>]] $LocalVariable_def[[s5]];
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]\
$Bracket[[>]]$Bracket[[>]] $LocalVariable_def[[s6]];
            $Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]$Class[[S]]$Bracket[[<]]int$Bracket[[>]]$Bracket[[>]]\
  $Bracket[[>]] $LocalVariable_def[[s7]];
      }
      )cpp",
      // Brackets support: One of the brackets is a macro.
      R"cpp(
        #define $Macro_decl[[LESS]] <
        template $Macro[[LESS]] typename $TemplateParameter_def[[T]] > class $Class_def[[A]] {};
      )cpp",
      // Brackets support: Specializations
      R"cpp(
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]] class $Class_def[[S]] {
        public:
          template $Bracket[[<]]typename $TemplateParameter_def[[U]]$Bracket[[>]] class $Class_decl[[Nested]];
        };
        template $Bracket[[<]]$Bracket[[>]] class $Class_def[[S]]$Bracket[[<]]int$Bracket[[>]] {};
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        class $Class_def[[S]]$Bracket[[<]]$TemplateParameter[[T]]*$Bracket[[>]] {};
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        template $Bracket[[<]]typename $TemplateParameter_def[[U]]$Bracket[[>]]
        class $Class[[S]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]::$Class_def[[Nested]] {};
        template $Bracket[[<]]$Bracket[[>]]
        template $Bracket[[<]]$Bracket[[>]]
        class $Class[[S]]$Bracket[[<]]float$Bracket[[>]]::$Class_def[[Nested]]$Bracket[[<]]float$Bracket[[>]] {};
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]] void $Function_decl[[foo]]();
        void $Function_def[[bar]]() {
          $Function[[foo]]$Bracket[[<]]int$Bracket[[>]]();
        }
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]] constexpr int $Variable_def_readonly[[V]] = 42;
        constexpr int $Variable_def_readonly[[Y]] = $Variable_readonly[[V]]$Bracket[[<]]char$Bracket[[>]];
        template $Bracket[[<]]$Bracket[[>]]
        constexpr int $Variable_def_readonly[[V]]$Bracket[[<]]int$Bracket[[>]] = 5;
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        constexpr int $Variable_def_readonly[[V]]$Bracket[[<]]$TemplateParameter[[T]]*$Bracket[[>]] = 6;
        template $Bracket[[<]]typename$Bracket[[>]]
        class $Class_def[[A]] {
          enum class $Enum_decl[[E]];
        };
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        enum class $Class[[A]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]::$Enum_decl[[E]] {$EnumConstant_decl_readonly[[X]], $EnumConstant_decl_readonly[[Y]], $EnumConstant_decl_readonly[[Z]]};
        template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]]
        class $Class_def[[B]] {
          template $Bracket[[<]]class $TemplateParameter_def[[U]]$Bracket[[>]] void $Method_def[[foo]]($TemplateParameter[[U]]) { }
          template$Bracket[[<]]$Bracket[[>]] void $Method_def[[foo]]$Bracket[[<]]int$Bracket[[>]](int) { }
          friend void $Function_decl[[foo]]$Bracket[[<]]$Bracket[[>]]($TemplateParameter[[T]]);
        };
      )cpp",
      // Brackets support: Function calls
      R"cpp(
        template $Bracket[[<]]typename$Bracket[[>]] void $Function_decl[[free]]();
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
          struct $Class_def[[A]] {
            template $Bracket[[<]]typename$Bracket[[>]] void $Method_decl[[mem]]();
        };
        void $Function_def[[foo]]() {
          $Class[[A]]$Bracket[[<]]int$Bracket[[>]] $LocalVariable_def[[a]];
          $LocalVariable[[a]].$Method[[mem]]$Bracket[[<]]int$Bracket[[>]]();
        }
        template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        void $Function_def[[bar]]() {
          $Function[[free]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]();
          $Class[[A]]$Bracket[[<]]int$Bracket[[>]] $LocalVariable_def[[a]];
          $LocalVariable[[a]].$Method[[mem]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]();
          $Class[[A]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]] $LocalVariable_def[[b]];
          $LocalVariable[[b]].template $Method_dependentName[[mem]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]();
        }
      )cpp",
      // Brackets support: Concepts
      R"cpp(
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        concept $Concept_decl[[C]] = true;
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]] requires $Concept[[C]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]
        class $Class_def[[Z]] {};
        template $Bracket[[<]]typename, typename$Bracket[[>]]
        concept $Concept_decl[[C2]] = true;
        template $Bracket[[<]]$Concept[[C2]]$Bracket[[<]]int$Bracket[[>]] $TemplateParameter_def[[A]]$Bracket[[>]]
        class $Class_def[[B]] {};
      )cpp",
      // Labels
      R"cpp(
        bool $Function_def[[funcWithGoto]](bool $Parameter_def[[b]]) {
          if ($Parameter[[b]])
            goto $Label[[return_true]];
          return false;
          $Label_decl[[return_true]]:
            return true;
        }
      )cpp",
      // no crash
      R"cpp(
        struct $Class_def[[Foo]] {
          void $Method_decl[[foo]]();
        };

        void $Function_def[[s]]($Class[[Foo]] $Parameter_def[[f]]) {
          auto $LocalVariable_def[[k]] = $Operator[[&]]$Class[[Foo]]::$Method[[foo]];
          ($Parameter[[f]]$Operator[[.*]]$LocalVariable[[k]])(); // no crash on VisitCXXMemberCallExpr
        }
      )cpp",
      R"cpp(
        template$Bracket[[<]]typename$Bracket[[>]]
        class $Class_def[[Foo]] {};

        template$Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        void $Function_def[[k]]() {
          auto $LocalVariable_def[[s]] = $Operator[[new]] $Class[[Foo]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]();
          $Operator[[delete]] $LocalVariable[[s]];
        }
      )cpp",
      // Recursive UsingValueDecl
      R"cpp(
        template $Bracket[[<]]int$Bracket[[>]] class $Class_def[[X]] {
          template $Bracket[[<]]int$Bracket[[>]] class $Class_def[[Y]] {
            using $Class[[Y]]$Bracket[[<]]0$Bracket[[>]]::$Unknown_dependentName[[xxx]];
          };
        };
    )cpp",
      // Heuristically resolved IndirectFieldDecl
      R"cpp(
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        struct $Class_def[[Base]] {
          struct {
            int $Field_decl[[waldo]];
          };
        };
        template $Bracket[[<]]typename $TemplateParameter_def[[T]]$Bracket[[>]]
        struct $Class_def[[Derived]] : $Class[[Base]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]] {
          using $Class[[Base]]$Bracket[[<]]$TemplateParameter[[T]]$Bracket[[>]]::$Field_dependentName[[waldo]];
          void $Method_def[[foo]]() {
            $Field_dependentName[[waldo]];
          }
        };
    )cpp",
      // Pointer-to-member with nested-name-specifiers
      R"cpp(
      struct $Class_def[[Outer]] {
        struct $Class_def[[Inner]] {};
      };
      using $Typedef_decl[[Alias]] = void ($Class[[Outer]]::$Class[[Inner]]:: *)();
    )cpp"};
  for (const auto &TestCase : TestCases)
    // Mask off scope modifiers to keep the tests manageable.
    // They're tested separately.
    checkHighlightings(TestCase, {}, ~ScopeModifierMask);

  checkHighlightings(R"cpp(
    class $Class_def[[A]] {
      #include "imp.h"
    };
  )cpp",
                     {{"imp.h", R"cpp(
    int someMethod();
    void otherMethod();
  )cpp"}},
                     ~ScopeModifierMask);

  // A separate test for macros in headers.
  checkHighlightings(R"cpp(
    #include "imp.h"
    $Macro[[DEFINE_Y]]
    $Macro[[DXYZ_Y]](A);
  )cpp",
                     {{"imp.h", R"cpp(
    #define DXYZ(X) class X {};
    #define DXYZ_Y(Y) DXYZ(x##Y)
    #define DEFINE(X) int X;
    #define DEFINE_Y DEFINE(Y)
  )cpp"}},
                     ~ScopeModifierMask);

  checkHighlightings(R"cpp(
    #include "SYSObject.h"
    @interface $Class_defaultLibrary[[SYSObject]] ($Namespace_def[[UserCategory]])
    @property(nonatomic, readonly) int $Field_decl_readonly[[user_property]];
    @end
    int $Function_def[[somethingUsingSystemSymbols]]() {
      $Class_defaultLibrary[[SYSObject]] *$LocalVariable_def[[obj]] = [$Class_defaultLibrary[[SYSObject]] $StaticMethod_static_defaultLibrary[[new]]];
      return $LocalVariable[[obj]].$Field_defaultLibrary[[value]] $Operator[[+]] $LocalVariable[[obj]].$Field_readonly[[user_property]];
    }
  )cpp",
                     {{"SystemSDK/SYSObject.h", R"cpp(
    @interface SYSObject
    @property(nonatomic, assign) int value;
    + (instancetype)new;
    @end
  )cpp"}},
                     ~ScopeModifierMask, {"-isystemSystemSDK/"});
}

TEST(SemanticHighlighting, ScopeModifiers) {
  const char *TestCases[] = {
      R"cpp(
        static int $Variable_fileScope[[x]];
        namespace $Namespace_globalScope[[ns]] {
          class $Class_globalScope[[x]];
        }
        namespace {
          void $Function_fileScope[[foo]]();
        }
      )cpp",
      R"cpp(
        void $Function_globalScope[[foo]](int $Parameter_functionScope[[y]]) {
          int $LocalVariable_functionScope[[z]];
        }
      )cpp",
      R"cpp(
        // Lambdas are considered functions, not classes.
        auto $Variable_fileScope[[x]] = [$LocalVariable_functionScope[[m]](42)] {
          return $LocalVariable_functionScope[[m]];
        };
      )cpp",
      R"cpp(
        // Classes in functions are classes.
        void $Function_globalScope[[foo]]() {
          class $Class_functionScope[[X]] {
            int $Field_classScope[[x]];
          };
        };
      )cpp",
      R"cpp(
        template $Bracket[[<]]int $TemplateParameter_classScope[[T]]$Bracket[[>]]
        class $Class_globalScope[[X]] {
        };
      )cpp",
      R"cpp(
        // No useful scope for template parameters of variable templates.
        template $Bracket[[<]]typename $TemplateParameter[[A]]$Bracket[[>]]
        unsigned $Variable_globalScope[[X]] =
          $TemplateParameter[[A]]::$Unknown_classScope[[x]];
      )cpp",
      R"cpp(
        #define $Macro_globalScope[[X]] 1
        int $Variable_globalScope[[Y]] = $Macro_globalScope[[X]];
      )cpp",
  };

  for (const char *Test : TestCases)
    checkHighlightings(Test, {}, ScopeModifierMask);
}

// Ranges are highlighted as variables, unless highlighted as $Function etc.
std::vector<HighlightingToken> tokens(llvm::StringRef MarkedText) {
  Annotations A(MarkedText);
  std::vector<HighlightingToken> Results;
  for (const Range& R : A.ranges())
    Results.push_back({HighlightingKind::Variable, 0, R});
  for (unsigned I = 0; I <= static_cast<unsigned>(HighlightingKind::LastKind); ++I) {
    HighlightingKind Kind = static_cast<HighlightingKind>(I);
    for (const Range& R : A.ranges(llvm::to_string(Kind)))
      Results.push_back({Kind, 0, R});
  }
  llvm::sort(Results);
  return Results;
}

TEST(SemanticHighlighting, toSemanticTokens) {
  auto Tokens = tokens(R"(
 [[blah]]

    $Function[[big]] [[bang]]
  )");
  Tokens.front().Modifiers |= unsigned(HighlightingModifier::Declaration);
  Tokens.front().Modifiers |= unsigned(HighlightingModifier::Readonly);
  auto Results = toSemanticTokens(Tokens, /*Code=*/"");

  ASSERT_THAT(Results, SizeIs(3));
  EXPECT_EQ(Results[0].tokenType, unsigned(HighlightingKind::Variable));
  EXPECT_EQ(Results[0].tokenModifiers,
            unsigned(HighlightingModifier::Declaration) |
                unsigned(HighlightingModifier::Readonly));
  EXPECT_EQ(Results[0].deltaLine, 1u);
  EXPECT_EQ(Results[0].deltaStart, 1u);
  EXPECT_EQ(Results[0].length, 4u);

  EXPECT_EQ(Results[1].tokenType, unsigned(HighlightingKind::Function));
  EXPECT_EQ(Results[1].tokenModifiers, 0u);
  EXPECT_EQ(Results[1].deltaLine, 2u);
  EXPECT_EQ(Results[1].deltaStart, 4u);
  EXPECT_EQ(Results[1].length, 3u);

  EXPECT_EQ(Results[2].tokenType, unsigned(HighlightingKind::Variable));
  EXPECT_EQ(Results[1].tokenModifiers, 0u);
  EXPECT_EQ(Results[2].deltaLine, 0u);
  EXPECT_EQ(Results[2].deltaStart, 4u);
  EXPECT_EQ(Results[2].length, 4u);
}

TEST(SemanticHighlighting, diffSemanticTokens) {
  auto Before = toSemanticTokens(tokens(R"(
    [[foo]] [[bar]] [[baz]]
    [[one]] [[two]] [[three]]
  )"),
                                 /*Code=*/"");
  EXPECT_THAT(diffTokens(Before, Before), IsEmpty());

  auto After = toSemanticTokens(tokens(R"(
    [[foo]] [[hello]] [[world]] [[baz]]
    [[one]] [[two]] [[three]]
  )"),
                                /*Code=*/"");

  // Replace [bar, baz] with [hello, world, baz]
  auto Diff = diffTokens(Before, After);
  ASSERT_THAT(Diff, SizeIs(1));
  EXPECT_EQ(1u, Diff.front().startToken);
  EXPECT_EQ(2u, Diff.front().deleteTokens);
  ASSERT_THAT(Diff.front().tokens, SizeIs(3));
  // hello
  EXPECT_EQ(0u, Diff.front().tokens[0].deltaLine);
  EXPECT_EQ(4u, Diff.front().tokens[0].deltaStart);
  EXPECT_EQ(5u, Diff.front().tokens[0].length);
  // world
  EXPECT_EQ(0u, Diff.front().tokens[1].deltaLine);
  EXPECT_EQ(6u, Diff.front().tokens[1].deltaStart);
  EXPECT_EQ(5u, Diff.front().tokens[1].length);
  // baz
  EXPECT_EQ(0u, Diff.front().tokens[2].deltaLine);
  EXPECT_EQ(6u, Diff.front().tokens[2].deltaStart);
  EXPECT_EQ(3u, Diff.front().tokens[2].length);
}

TEST(SemanticHighlighting, MultilineTokens) {
  llvm::StringRef AnnotatedCode = R"cpp(
  [[fo
o
o]] [[bar]])cpp";
  auto Toks = toSemanticTokens(tokens(AnnotatedCode),
                               Annotations(AnnotatedCode).code());
  ASSERT_THAT(Toks, SizeIs(4));
  // foo
  EXPECT_EQ(Toks[0].deltaLine, 1u);
  EXPECT_EQ(Toks[0].deltaStart, 2u);
  EXPECT_EQ(Toks[0].length, 2u);
  EXPECT_EQ(Toks[1].deltaLine, 1u);
  EXPECT_EQ(Toks[1].deltaStart, 0u);
  EXPECT_EQ(Toks[1].length, 1u);
  EXPECT_EQ(Toks[2].deltaLine, 1u);
  EXPECT_EQ(Toks[2].deltaStart, 0u);
  EXPECT_EQ(Toks[2].length, 1u);

  // bar
  EXPECT_EQ(Toks[3].deltaLine, 0u);
  EXPECT_EQ(Toks[3].deltaStart, 2u);
  EXPECT_EQ(Toks[3].length, 3u);
}

TEST(SemanticHighlighting, WithHighlightingFilter) {
  llvm::StringRef AnnotatedCode = R"cpp(
int *$Variable[[x]] = new int;
)cpp";
  Config Cfg;
  Cfg.SemanticTokens.DisabledKinds = {"Operator"};
  Cfg.SemanticTokens.DisabledModifiers = {"Declaration", "Definition"};
  WithContextValue WithCfg(Config::Key, std::move(Cfg));
  checkHighlightings(AnnotatedCode, {}, ~ScopeModifierMask);
}

TEST(SemanticHighlighting, MacroRoleTable) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro as_type(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type,
                   static_cast<unsigned>(
                       mx::__semantic_token_modifier::user_defined));
  return @@{ \(ts) };
}
int target = 0;
int use = as_type!($ok[[target]]);

constexpr auto shared = @@{ $shared[[shared_name]] };
__macro shared_as_type() {
  (void)mx::__role(shared[0], mx::__semantic_token_kind::type);
  return @@{ 0 };
}
__macro shared_as_variable() {
  (void)mx::__role(shared[0], mx::__semantic_token_kind::variable);
  return @@{ 0 };
}
static_assert(shared_as_type!() == 0);
static_assert(shared_as_variable!() == 0);

__macro failed(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  (void)mx::__error(ts[0], "role failure");
  return @@{ 1 + };
}
int bad = failed!($failed[[failed_token]]); // error-ok
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  auto Tokens = getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto At = [&](llvm::StringRef Name) -> const HighlightingToken * {
    Range R = Test.range(Name);
    for (const auto &T : Tokens)
      if (T.R == R)
        return &T;
    return nullptr;
  };
  // A role replaces the AST-derived kind and its modifiers are added to the
  // AST's own.
  const HighlightingToken *Ok = At("ok");
  ASSERT_NE(Ok, nullptr);
  EXPECT_EQ(Ok->Kind, HighlightingKind::Type);
  EXPECT_NE(Ok->Modifiers &
                (1u << static_cast<unsigned>(HighlightingModifier::UserDefined)),
            0u);
  // Expansions that disagree on one token give no role: the token keeps its
  // dependent-name highlighting.
  const HighlightingToken *Shared = At("shared");
  ASSERT_NE(Shared, nullptr);
  EXPECT_EQ(Shared->Kind, HighlightingKind::Unknown);
  // A failed expansion that reported a located error still delivers its role,
  // and the role replaces the dependent-name modifier.
  const HighlightingToken *Failed = At("failed");
  ASSERT_NE(Failed, nullptr);
  EXPECT_EQ(Failed->Kind, HighlightingKind::Type);
  EXPECT_EQ(Failed->Modifiers &
                (1u << static_cast<unsigned>(HighlightingModifier::DependentName)),
            0u);
  // The private remarks never reach the user.
  EXPECT_THAT(AST.getDiagnostics(),
              Not(Contains(::testing::Field(&Diag::Message,
                                            ::testing::HasSubstr("macro role")))));
}

TEST(SemanticHighlighting, MacroRoleFailedDisagrees) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
constexpr auto shared = @@{ $shared[[shared_name]] };
__macro failed_as_type() {
  (void)mx::__role(shared[0], mx::__semantic_token_kind::type);
  (void)mx::__error(shared[0], "role failure");
  return @@{ 0 };
}
__macro valid_as_variable() {
  (void)mx::__role(shared[0], mx::__semantic_token_kind::variable);
  return @@{ 0 };
}
int bad = failed_as_type!(); // error-ok
static_assert(valid_as_variable!() == 0);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  auto Tokens = getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  Range R = Test.range("shared");
  const HighlightingToken *T = nullptr;
  for (const auto &Token : Tokens)
    if (Token.R == R)
      T = &Token;
  // One expansion says type, the other variable: no role, so the token keeps
  // its AST kind.
  ASSERT_NE(T, nullptr);
  EXPECT_EQ(T->Kind, HighlightingKind::Unknown);
}

TEST(SemanticHighlighting, MacroRoleKinds) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro new_kinds(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::string);
  (void)mx::__role(ts[1], mx::__semantic_token_kind::keyword);
  (void)mx::__role(ts[2], mx::__semantic_token_kind::number);
  (void)mx::__role(ts[3], mx::__semantic_token_kind::regexp);
  (void)mx::__role(ts[4], mx::__semantic_token_kind::decorator);
  (void)mx::__role(ts[5], mx::__semantic_token_kind::event);
  return @@{ 0 };
}
int use = new_kinds!($string[[s1]] $keyword[[s2]] $number[[s3]] $regexp[[s4]] $decorator[[s5]] $event[[s6]]);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  auto Tokens = getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  const std::pair<const char *, HighlightingKind> Expected[] = {
      {"string", HighlightingKind::String},
      {"keyword", HighlightingKind::Keyword},
      {"number", HighlightingKind::Number},
      {"regexp", HighlightingKind::Regexp},
      {"decorator", HighlightingKind::Decorator},
      {"event", HighlightingKind::Event}};
  for (const auto &E : Expected) {
    Range R = Test.range(E.first);
    const HighlightingToken *Found = nullptr;
    for (const auto &T : Tokens)
      if (T.R == R)
        Found = &T;
    ASSERT_NE(Found, nullptr) << E.first;
    EXPECT_EQ(Found->Kind, E.second) << E.first;
  }
}

TEST(SemanticHighlighting, MacroReferenceKind) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int target = 1; struct widget {}; }
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); return @@{ 0 }; }
__macro ref_field(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::widget);
  (void)mx::__role(ts[0], mx::__semantic_token_kind::field);
  return @@{ 0 };
}
__macro ref_pair(token_sequence ts) { (void)mx::__refers_to(ts[0], ts[1], @@lib::widget); return @@{ 0 }; }
int a = ref!($ok[[target]]);
int f = ref_field!($field[[widget]]);
int p = ref_pair!($first[[first]] $second[[second]]);
// Keep this block last: the instantiations are evaluated at the end.
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2) {
    (void)mx::__refers_to(ts[0], @@lib::widget);
    (void)mx::__error(ts[0], "two refused");
  } else {
    (void)mx::__refers_to(ts[0], @@lib::target);
  }
  return @@{ 1 };
}
template <int N> int pick() { return dep!(N, $tok[[tok]]); }
int i = pick<1>();
int j = pick<2>(); // error-ok
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto At = [&](llvm::StringRef Name) -> const HighlightingToken * {
    Range R = Test.range(Name);
    for (const auto &T : Tokens)
      if (T.R == R)
        return &T;
    return nullptr;
  };
  // The tokens are not in the expansions; only the records colour them.
  // A single-token reference colours its token as its entity.
  const HighlightingToken *Ok = At("ok");
  ASSERT_NE(Ok, nullptr);
  EXPECT_EQ(Ok->Kind, HighlightingKind::Variable);
  // A role at the token wins over the reference (a class).
  const HighlightingToken *Field = At("field");
  ASSERT_NE(Field, nullptr);
  EXPECT_EQ(Field->Kind, HighlightingKind::Field);
  // A reference of two tokens colours neither.
  EXPECT_EQ(At("first"), nullptr);
  EXPECT_EQ(At("second"), nullptr);
  // Expansions that disagree on the entity give the token no kind: it keeps
  // the dependent-name highlighting of the template.
  const HighlightingToken *Tok = At("tok");
  ASSERT_NE(Tok, nullptr);
  EXPECT_EQ(Tok->Kind, HighlightingKind::Unknown);
}

TEST(SemanticHighlighting, MacroRecoveryHole) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro hole_macro(token_sequence ts) {
  (void)mx::__error(ts[0], "recovered failure");
  (void)mx::__recover(@@{ ((void)(\(ts[1])), 0) });
  return @@{ 1 + };
}
int target = 0;
int bad = hole_macro!(oops $h[[target]]); // error-ok
// A recovery of no fixed type (here an overload set) is untyped.
__macro any_hole(token_sequence ts) {
  (void)mx::__error(ts[0], "untyped failure");
  (void)mx::__recover(@@{ \(ts[1]) });
  return @@{ 1 + };
}
int ovl(int);
int ovl(double);
void use() { (void)any_hole!(oops $o[[ovl]]); } // error-ok
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  auto Tokens = getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto At = [&](llvm::StringRef Name) -> const HighlightingToken * {
    Range R = Test.range(Name);
    for (const auto &T : Tokens)
      if (T.R == R)
        return &T;
    return nullptr;
  };
  // The holes are parsed from the recovery expansions, so they have their
  // AST kinds.
  const HighlightingToken *Hole = At("h");
  ASSERT_NE(Hole, nullptr);
  EXPECT_EQ(Hole->Kind, HighlightingKind::Variable);
  const HighlightingToken *Overloaded = At("o");
  ASSERT_NE(Overloaded, nullptr);
  EXPECT_EQ(Overloaded->Kind, HighlightingKind::Function);
  // The recoveries add no diagnostic of their own: only the located errors.
  EXPECT_THAT(AST.getDiagnostics(),
              ::testing::ElementsAre(
                  ::testing::Field(&Diag::Message, "recovered failure"),
                  ::testing::Field(&Diag::Message, "untyped failure")));
}

TEST(SemanticHighlighting, LegendIndicesStable) {
  const char *Expected[] = {
      "variable",  "variable",      "parameter", "function", "method",
      "function",  "property",      "variable",  "class",    "interface",
      "enum",      "enumMember",    "type",      "type",     "unknown",
      "namespace", "typeParameter", "concept",   "type",     "macro",
      "modifier",  "operator",      "bracket",   "label",    "comment",
      "string",    "keyword",       "number",    "regexp",   "decorator",
      "event",     "comment"};
  ASSERT_EQ(unsigned(HighlightingKind::LastKind) + 1, std::size(Expected));
  for (unsigned I = 0; I <= unsigned(HighlightingKind::LastKind); ++I)
    EXPECT_EQ(toSemanticTokenType(HighlightingKind(I)), Expected[I])
        << "index " << I;
}

TEST(SemanticHighlighting, KindsFromString) {
  for (auto [Name, Kind] : {std::pair<const char *, HighlightingKind>{
                                "String", HighlightingKind::String},
                            {"Keyword", HighlightingKind::Keyword},
                            {"Number", HighlightingKind::Number},
                            {"Regexp", HighlightingKind::Regexp},
                            {"Decorator", HighlightingKind::Decorator},
                            {"Event", HighlightingKind::Event},
                            {"Comment", HighlightingKind::Comment}})
    EXPECT_EQ(highlightingKindFromString(Name), Kind) << Name;
}

TEST(SemanticHighlighting, ModifierLegendIndicesStable) {
  const char *Expected[] = {"declaration",
                            "definition",
                            "deprecated",
                            "deduced",
                            "readonly",
                            "static",
                            "abstract",
                            "virtual",
                            "dependentName",
                            "defaultLibrary",
                            "usedAsMutableReference",
                            "usedAsMutablePointer",
                            "constructorOrDestructor",
                            "userDefined",
                            "functionScope",
                            "classScope",
                            "fileScope",
                            "globalScope",
                            "documentation",
                            "injected",
                            "intraDocLink"};
  ASSERT_EQ(unsigned(HighlightingModifier::LastModifier) + 1,
            std::size(Expected));
  for (unsigned I = 0; I <= unsigned(HighlightingModifier::LastModifier); ++I)
    EXPECT_EQ(toSemanticTokenModifier(HighlightingModifier(I)), Expected[I])
        << "index " << I;
  for (auto [Name, Modifier] :
       {std::pair<const char *, HighlightingModifier>{
            "Documentation", HighlightingModifier::Documentation},
        {"Injected", HighlightingModifier::Injected},
        {"IntraDocLink", HighlightingModifier::IntraDocLink}})
    EXPECT_EQ(highlightingModifierFromString(Name), Modifier) << Name;
}

// Doc comments: every line is a Comment token with the Documentation modifier,
// the code in fenced code blocks is highlighted lexically and carries Injected.
void checkDocHighlightings(llvm::StringRef Code) {
  checkHighlightings(Code, {}, ~ScopeModifierMask);
}

TEST(SemanticHighlighting, DocCommentCodeBlock) {
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// Doc for f.]]
$Comment_documentation[[///]]
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[auto]] x $Operator_injected[[=]] $Number_injected[[10]];
$Comment_documentation[[/// ]]$Keyword_injected[[if]] (x $Operator_injected[[==]] $Number_injected[[2]]) { $Keyword_injected[[return]] x; }
$Comment_documentation[[/// ]]$Keyword_injected[[const]] $Primitive_injected[[char]] $Operator_injected[[*]]s $Operator_injected[[=]] $String_injected[["hi"]];
$Comment_documentation[[/// ]]$Primitive_injected[[bool]] b $Operator_injected[[=]] $Keyword_injected[[true]] $Operator_injected[[&&]] x $Operator_injected[[!=]] $Keyword_injected[[nullptr]];
$Comment_documentation[[/// ]]std$Operator_injected[[::]]cout $Operator_injected[[<<]] $String_injected[['c']] $Operator_injected[[<<]] $Number_injected[[1.5e3f]];
$Comment_documentation[[/// ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentFenceForms) {
  // A tilde fence, a bare marker and the `//!` form.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[//! Module docs.]]
$Comment_documentation[[//!]]
$Comment_documentation[[//! ~~~]]
$Comment_documentation[[//! ]]$Primitive_injected[[int]] i $Operator_injected[[=]] $Number_injected[[0]];
$Comment_documentation[[//!]]
$Comment_documentation[[//! ~~~]]
$Comment_documentation[[//! After.]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentBlockComment) {
  // The ` * ` of the continuation lines belongs to the comment token, and the
  // closing `*/` as well. Code is highlighted between them.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/** Doc for f.]]
$Comment_documentation[[ *]]
$Comment_documentation[[ * ```cpp]]
$Comment_documentation[[ *]] $Primitive_injected[[auto]] x $Operator_injected[[=]] $Number_injected[[10]];
$Comment_documentation[[ *]] $Keyword_injected[[return]] x;
$Comment_documentation[[ * ```]]
$Comment_documentation[[ */]]

$Comment_documentation[[/*!]]
$Comment_documentation[[ * ```cpp]]
$Comment_documentation[[ *]] $Primitive_injected[[int]] y;
$Comment_documentation[[ * ```]]
$Comment_documentation[[ */]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentBlockWithoutStars) {
  // The continuation lines of a block comment do not need a star.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/**]]
$Comment_documentation[[   ```cpp]]
   $Primitive_injected[[int]] x;
$Comment_documentation[[   ```]]
$Comment_documentation[[*/]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentSingleLine) {
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/** One line. */]] int $Variable_def[[x]];
$Comment_documentation[[/*! Inner. */]]
int $Variable_def[[y]]; $Comment_documentation[[///< trailing]]
    $Comment_documentation[[/// indented]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentNotDoc) {
  // None of these is a doc comment: plain comments, `////`, `/***` and the
  // empty `/**/` get no token, and nothing in them is code.
  checkDocHighlightings(R"cpp(
// plain
/* plain */
//// not doc
/*** not doc ***/
/**/
// ```cpp
// auto x = 1;
// ```
//// ```cpp
//// auto x = 1;
)cpp");
}

TEST(SemanticHighlighting, DocCommentFenceLanguages) {
  // Only the host language, or no language, is highlighted. The fence lines
  // and the lines of the other blocks are comments all the same.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```text]]
$Comment_documentation[[/// auto x = 1;]]
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```json]]
$Comment_documentation[[/// {"a": 1}]]
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```rust]]
$Comment_documentation[[/// let x = 1;]]
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] untagged;
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```cpp,ignore]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] ignored;
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```c++,no_run]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] no_run;
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```{.cpp}]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] doxygen;
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```CXX]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] upper;
$Comment_documentation[[/// ```]]
$Comment_documentation[[/// ```objc++]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] objcxx;
$Comment_documentation[[/// ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentIndentedCodeBlock) {
  // An indented code block is not a fence and not highlighted, and with four
  // spaces a fence is none. With three it still is.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// Example:]]
$Comment_documentation[[///]]
$Comment_documentation[[///     auto x = 1;]]
$Comment_documentation[[///     ```cpp]]
$Comment_documentation[[///     auto y = 2;]]
$Comment_documentation[[///     ```]]
$Comment_documentation[[///    ```cpp]]
$Comment_documentation[[/// ]]  $Primitive_injected[[int]] z;
$Comment_documentation[[///    ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentUnterminatedFence) {
  // The fence ends with the block of comments.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] a;

$Comment_documentation[[/// not code, a new block]]
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] b;
// A plain comment in between ends the block.
$Comment_documentation[[/// auto not_code;]]

$Comment_documentation[[/** ```cpp]]
$Comment_documentation[[ *]] $Primitive_injected[[int]] c;
$Comment_documentation[[ */]]
$Comment_documentation[[/// still not code]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentCodeNestedComments) {
  // A comment in a snippet is a comment of the snippet, it is not
  // documentation. A comment that spans lines is split up.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] x; $Comment_injected[[// trailing]]
$Comment_documentation[[/// ]]$Comment_injected[[/* a]]
$Comment_documentation[[/// ]]$Comment_injected[[   b]]
$Comment_documentation[[/// ]]$Comment_injected[[   c */]] $Keyword_injected[[new]]
$Comment_documentation[[/// ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentCodeLiterals) {
  // A raw string that spans lines is one token per line (the markers of the
  // comment lines are not part of the string). Columns count UTF-16 units.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[auto]] s $Operator_injected[[=]] $String_injected[[R"x(first]]
$Comment_documentation[[/// ]]$String_injected[[second  ]]
$Comment_documentation[[/// ]]$String_injected[[)x"]];
$Comment_documentation[[/// ]]$String_injected[["h\u00e4llo \u00fc"]] $String_injected[[u8"\xc3\xa4"]]
$Comment_documentation[[/// ]]$String_injected[["äö😀"]] $Operator_injected[[+]] $Number_injected[[1]]
$Comment_documentation[[/// ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentPreprocessorInCode) {
  // The directive is a keyword and the header a string, `<` is no operator.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Keyword_injected[[#include]] $String_injected[[<vector>]]
$Comment_documentation[[/// ]]$Keyword_injected[[#include]] $String_injected[["local.h"]]
$Comment_documentation[[/// ]]$Keyword_injected[[#define]] X $Number_injected[[1]]
$Comment_documentation[[/// ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentInactiveCode) {
  // Tokens on the lines of an inactive region are dropped in favour of the
  // line token.
  checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] before;
$Comment_documentation[[/// ```]]
#if 0
$InactiveCode[[/// ```cpp]]
$InactiveCode[[/// int inactive;]]
$InactiveCode[[/// ```]]
#endif
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] after;
$Comment_documentation[[/// ```]]
)cpp");
}

TEST(SemanticHighlighting, DocCommentConfig) {
  const char *Code = R"cpp(
/// ```cpp
/// int x = 1;
/// ```
)cpp";
  {
    // The opt-out switches all of it off.
    Config Cfg;
    Cfg.SemanticTokens.CodeInComments = false;
    WithContextValue WithCfg(Config::Key, std::move(Cfg));
    checkDocHighlightings(Code);
  }
  {
    // Disabled kinds and modifiers are filtered like for the other tokens:
    // without Comment only the code is left, without Injected only the
    // comment is.
    Config Cfg;
    Cfg.SemanticTokens.DisabledKinds = {"Comment"};
    Cfg.SemanticTokens.DisabledModifiers = {"Injected"};
    WithContextValue WithCfg(Config::Key, std::move(Cfg));
    checkDocHighlightings(R"cpp(
/// ```cpp
/// $Primitive[[int]] x $Operator[[=]] $Number[[1]];
/// ```
)cpp");
  }
  {
    Config Cfg;
    Cfg.SemanticTokens.DisabledKinds = {"Operator", "Number"};
    WithContextValue WithCfg(Config::Key, std::move(Cfg));
    checkDocHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] x = 1;
$Comment_documentation[[/// ```]]
)cpp");
  }
}

TEST(SemanticHighlighting, DocCommentSemanticTokens) {
  // Many small tokens: the deltas never go backwards and the tokens are the
  // ones of the highlightings.
  Annotations Test(R"cpp(
/// ```cpp
/// int a = 1, b = 2, c = 3; if (a == b) { c = a + b * c; }
/// auto s = "x"; // done
/// ```
int main() { return 0; }
)cpp");
  TestTU TU;
  TU.Code = std::string(Test.code());
  TU.ExtraArgs.push_back("-std=c++20");
  auto AST = TU.build();
  auto Highlightings =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto Tokens = toSemanticTokens(Highlightings, Test.code());
  ASSERT_EQ(Tokens.size(), Highlightings.size());
  unsigned Line = 0, Start = 0;
  for (size_t I = 0; I < Tokens.size(); ++I) {
    // (deltaLine and deltaStart are unsigned, "never goes backwards" means
    // that the positions we reconstruct are the ones of the highlightings.)
    Line += Tokens[I].deltaLine;
    Start = Tokens[I].deltaLine ? Tokens[I].deltaStart
                                : Start + Tokens[I].deltaStart;
    EXPECT_EQ(int(Line), Highlightings[I].R.start.line) << I;
    EXPECT_EQ(int(Start), Highlightings[I].R.start.character) << I;
    EXPECT_EQ(Tokens[I].length, unsigned(Highlightings[I].R.end.character -
                                         Highlightings[I].R.start.character))
        << I;
  }
  size_t Comments =
      llvm::count_if(Highlightings, [](const HighlightingToken &T) {
        return T.Kind == HighlightingKind::Comment;
      });
  EXPECT_EQ(Comments, 5u);
  EXPECT_GT(Tokens.size(), 20u);
}

// The head of the doc comment of Rust's core::option (lines 1-45 of the file
// that rust-analyzer's semantic tokens were captured for, see issue #598)
// above a C++ struct. The table is what rust-analyzer produced for these lines:
// 'C' is a comment token with the Documentation modifier, 'L' an intra-doc
// link. (Their lines and columns are 0-based.) Each token of rust-analyzer's
// that is on a line of code (Injected) is not in the table.
struct GoldenToken {
  unsigned Line, Col, Len;
  char Kind;
};

const char *GoldenDocComment = R"cpp(//! Optional values.
//!
//! Type [`Option`] represents an optional value: every [`Option`]
//! is either [`Some`] and contains a value, or [`None`], and
//! does not. [`Option`] types are very common in Rust code, as
//! they have a number of uses:
//!
//! * Initial values
//! * Return values for functions that are not defined
//!   over their entire input range (partial functions)
//! * Return value for otherwise reporting simple errors, where [`None`] is
//!   returned on error
//! * Optional struct fields
//! * Struct fields that can be loaned or "taken"
//! * Optional function arguments
//! * Nullable pointers
//! * Swapping things out of difficult situations
//!
//! [`Option`]s are commonly paired with pattern matching to query the presence
//! of a value and take action, always accounting for the [`None`] case.
//!
//! ```
//! fn divide(numerator: f64, denominator: f64) -> Option<f64> {
//!     if denominator == 0.0 {
//!         None
//!     } else {
//!         Some(numerator / denominator)
//!     }
//! }
//!
//! // The return value of the function is an option
//! let result = divide(2.0, 3.0);
//!
//! // Pattern match to retrieve the value
//! match result {
//!     // The division was valid
//!     Some(x) => println!("Result: {x}"),
//!     // The division was invalid
//!     None    => println!("Cannot divide by 0"),
//! }
//! ```
//!
//
// FIXME: Show how `Option` is used in practice, with lots of methods
//
)cpp";

const GoldenToken GoldenTokens[] = {
    {0, 0, 20, 'C'},  {1, 0, 3, 'C'},   {2, 0, 9, 'C'},   {2, 9, 10, 'L'},
    {2, 19, 37, 'C'}, {2, 56, 10, 'L'}, {3, 0, 14, 'C'},  {3, 14, 8, 'L'},
    {3, 22, 26, 'C'}, {3, 48, 8, 'L'},  {3, 56, 5, 'C'},  {4, 0, 14, 'C'},
    {4, 14, 10, 'L'}, {4, 24, 39, 'C'}, {5, 0, 31, 'C'},  {6, 0, 3, 'C'},
    {7, 0, 20, 'C'},  {8, 0, 54, 'C'},  {9, 0, 55, 'C'},  {10, 0, 64, 'C'},
    {10, 64, 8, 'L'}, {10, 72, 3, 'C'}, {11, 0, 23, 'C'}, {12, 0, 28, 'C'},
    {13, 0, 49, 'C'}, {14, 0, 33, 'C'}, {15, 0, 23, 'C'}, {16, 0, 49, 'C'},
    {17, 0, 3, 'C'},  {18, 0, 4, 'C'},  {18, 4, 10, 'L'}, {18, 14, 65, 'C'},
    {19, 0, 58, 'C'}, {19, 58, 8, 'L'}, {19, 66, 6, 'C'}, {20, 0, 3, 'C'},
    {21, 0, 7, 'C'},  {22, 0, 4, 'C'},  {23, 0, 4, 'C'},  {24, 0, 4, 'C'},
    {25, 0, 4, 'C'},  {26, 0, 4, 'C'},  {27, 0, 4, 'C'},  {28, 0, 4, 'C'},
    {29, 0, 3, 'C'},  {30, 0, 4, 'C'},  {31, 0, 4, 'C'},  {32, 0, 3, 'C'},
    {33, 0, 4, 'C'},  {34, 0, 4, 'C'},  {35, 0, 4, 'C'},  {36, 0, 4, 'C'},
    {37, 0, 4, 'C'},  {38, 0, 4, 'C'},  {39, 0, 4, 'C'},  {40, 0, 7, 'C'},
    {41, 0, 3, 'C'},
};

TEST(SemanticHighlighting, DocCommentGolden) {
  TestTU TU;
  TU.Code = std::string(GoldenDocComment) + "enum Option { None, Some };\n";
  TU.ExtraArgs.push_back("-std=c++20");
  auto AST = TU.build();
  auto Highlightings =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);

  const uint32_t LinkModifiers =
      1u << unsigned(HighlightingModifier::Documentation) |
      1u << unsigned(HighlightingModifier::Injected) |
      1u << unsigned(HighlightingModifier::IntraDocLink);
  using Quad = std::tuple<unsigned, unsigned, unsigned, char>;
  std::vector<Quad> Actual, Expected;
  for (const HighlightingToken &T : Highlightings) {
    ASSERT_EQ(T.R.start.line, T.R.end.line);
    unsigned Len = T.R.end.character - T.R.start.character;
    if (T.Modifiers & (1u << unsigned(HighlightingModifier::IntraDocLink))) {
      // [`Option`] is an enum, [`Some`] and [`None`] enumerators.
      EXPECT_EQ(T.Modifiers, LinkModifiers);
      EXPECT_TRUE(T.Kind == HighlightingKind::Enum ||
                  T.Kind == HighlightingKind::EnumConstant);
      Actual.push_back({T.R.start.line, T.R.start.character, Len, 'L'});
    } else if (T.Kind == HighlightingKind::Comment &&
               !(T.Modifiers &
                 (1u << unsigned(HighlightingModifier::Injected)))) {
      EXPECT_EQ(T.Modifiers,
                1u << unsigned(HighlightingModifier::Documentation));
      Actual.push_back({T.R.start.line, T.R.start.character, Len, 'C'});
    }
  }
  for (const GoldenToken &G : GoldenTokens)
    Expected.push_back({G.Line, G.Col, G.Len, G.Kind});
  EXPECT_EQ(Actual, Expected);
}

// The tokens of the links in the doc comments of Code (text and kind), and
// that the comment tokens and the links are one token after the other.
void checkDocLinks(
    llvm::StringRef Code,
    llvm::ArrayRef<std::pair<std::string, HighlightingKind>> Expected,
    std::vector<std::string> AdditionalArgs = {}) {
  TestTU TU;
  TU.Code = Code.str();
  TU.ExtraArgs.push_back("-std=c++20");
  TU.ExtraArgs.insert(TU.ExtraArgs.end(), AdditionalArgs.begin(),
                      AdditionalArgs.end());
  auto AST = TU.build();
  auto Highlightings =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  // (This asserts that the tokens are sorted and do not overlap.)
  (void)annotate(Code, Highlightings);

  const uint32_t LinkModifiers =
      1u << unsigned(HighlightingModifier::Documentation) |
      1u << unsigned(HighlightingModifier::Injected) |
      1u << unsigned(HighlightingModifier::IntraDocLink);
  std::vector<std::pair<std::string, HighlightingKind>> Actual;
  // The comment tokens and the links of the lines with a link.
  std::map<int, std::vector<const HighlightingToken *>> Lines;
  std::set<int> LinkLines;
  for (const HighlightingToken &T : Highlightings) {
    ASSERT_EQ(T.R.start.line, T.R.end.line);
    unsigned Begin = llvm::cantFail(positionToOffset(Code, T.R.start));
    unsigned End = llvm::cantFail(positionToOffset(Code, T.R.end));
    if (T.Modifiers & (1u << unsigned(HighlightingModifier::IntraDocLink))) {
      EXPECT_EQ(T.Modifiers, LinkModifiers);
      Actual.push_back({Code.substr(Begin, End - Begin).str(), T.Kind});
      LinkLines.insert(T.R.start.line);
      Lines[T.R.start.line].push_back(&T);
    } else if (T.Kind == HighlightingKind::Comment) {
      Lines[T.R.start.line].push_back(&T);
    }
  }
  EXPECT_EQ(Actual, Expected.vec()) << Code.str();
  llvm::SmallVector<llvm::StringRef> LineTexts;
  Code.split(LineTexts, '\n');
  for (int Line : LinkLines) {
    auto &Tokens = Lines[Line];
    llvm::StringRef LineText = LineTexts[Line];
    // The comment and the links of a line are one token after the other.
    for (size_t I = 1; I < Tokens.size(); ++I)
      EXPECT_EQ(Tokens[I - 1]->R.end, Tokens[I]->R.start) << LineText.str();
    EXPECT_EQ(unsigned(Tokens.back()->R.end.character), LineText.size())
        << LineText.str();
  }
}

TEST(SemanticHighlighting, DocCommentLinkForms) {
  using K = HighlightingKind;
  checkDocLinks(
      R"cpp(
namespace ns {
struct Foo { void bar(); void bar(int); int field; static int sfield; };
void free_fn();
void overloaded(int);
void overloaded(double);
enum class Color { Red, Green };
enum Plain { Alpha };
template <class T> struct Tmpl { void m(); };
using Alias = Foo;
namespace inner { struct Deep {}; }
#define MACRO_X 1

/// Plain [Foo], backticked [`Foo`], qualified [ns::Foo], global [::ns::Foo].
/// A member [Foo::bar], a call [`Foo::bar()`], a field [Foo::field], a static
/// [Foo::sfield], a function [free_fn], overloaded [overloaded()], an
/// enumerator [Color::Red], [Alpha], a template [Tmpl], [Tmpl::m], an alias
/// [Alias::bar], a namespace [inner], a nested [inner::Deep], a macro [MACRO_X].
void user();
}
)cpp",
      {{"[Foo]", K::Class},
       {"[`Foo`]", K::Class},
       {"[ns::Foo]", K::Class},
       {"[::ns::Foo]", K::Class},
       {"[Foo::bar]", K::Method},
       {"[`Foo::bar()`]", K::Method},
       {"[Foo::field]", K::Field},
       {"[Foo::sfield]", K::StaticField},
       {"[free_fn]", K::Function},
       {"[overloaded()]", K::Function},
       {"[Color::Red]", K::EnumConstant},
       {"[Alpha]", K::EnumConstant},
       {"[Tmpl]", K::Class},
       {"[Tmpl::m]", K::Method},
       {"[Alias::bar]", K::Method},
       {"[inner]", K::Namespace},
       {"[inner::Deep]", K::Class},
       {"[MACRO_X]", K::Macro}});
}

TEST(SemanticHighlighting, DocCommentLinkReferences) {
  using K = HighlightingKind;
  // `[text][x]` and `[kind@x]` are one token each, over everything in
  // brackets, and the kind selects what is meant.
  checkDocLinks(
      R"cpp(
struct Foo { void bar(); };
void thing();
struct thing {};
union U {};
enum E { A };
namespace N {}
int var;
#define M 1

/// [text][Foo], [text][`Foo`], [`Foo::bar()`][`Foo::bar`], [some `text`][Foo].
/// [struct@Foo], [class@Foo], [fn@thing], [function@thing], [struct@thing],
/// [union@U], [enum@E], [method@Foo::bar], [type@Foo], [namespace@N], [mod@N],
/// [var@var], [const@A], [macro@M].
/// Wrong ones: [enum@Foo], [union@Foo], [fn@Foo], [bogus@Foo], [@Foo].
void user();
)cpp",
      {{"[text][Foo]", K::Class},
       {"[text][`Foo`]", K::Class},
       {"[`Foo::bar()`][`Foo::bar`]", K::Method},
       {"[some `text`][Foo]", K::Class},
       {"[struct@Foo]", K::Class},
       {"[class@Foo]", K::Class},
       {"[fn@thing]", K::Function},
       {"[function@thing]", K::Function},
       {"[struct@thing]", K::Class},
       {"[union@U]", K::Class},
       {"[enum@E]", K::Enum},
       {"[method@Foo::bar]", K::Method},
       {"[type@Foo]", K::Class},
       {"[namespace@N]", K::Namespace},
       {"[mod@N]", K::Namespace},
       {"[var@var]", K::Variable},
       {"[const@A]", K::EnumConstant},
       {"[macro@M]", K::Macro}});
}

TEST(SemanticHighlighting, DocCommentNoLinks) {
  checkDocLinks(
      R"cpp(
struct Foo {};
namespace ns { struct Bar {}; }

/// A definition has no link:
/// [Foo]: https://example.com/Foo
///   [ns::Bar]: ../Bar.html
/// A link to an address [Foo](https://example.com), an image ![Foo](x.png),
/// an autolink <https://example.com/[Foo]> and a tag <a href="[Foo]">.
/// Code spans `[Foo]` and ``a [Foo] b``, an escaped \[Foo] and text [some text]
/// or [] or [[Foo and [ns::Bar and [missing] and [Foo::missing] and
/// [missing::Foo] and [Foo::] and [::] and [Foo::Bar::Baz] and [a b].
/// Brackets after a word: array[Foo] are links, like markdown ones that have
/// no definition.
void user();
)cpp",
      {{"[Foo]", HighlightingKind::Class}});
}

TEST(SemanticHighlighting, DocCommentLinkInCode) {
  // Nothing in fenced code is a link, whether it is highlighted or not (no
  // language is C++, like in rust-analyzer), and nor in an indented code block.
  checkDocLinks(
      R"cpp(
struct Foo {};

/// [Foo]
/// ```cpp
/// int x = a[Foo]; // [Foo]
/// ```
/// ```text
/// [Foo]
/// ```
/// ```
/// [Foo]
/// ```
/// [Foo]
///
///     [Foo]
void user();
)cpp",
      {{"[Foo]", HighlightingKind::Class}, {"[Foo]", HighlightingKind::Class}});
}

TEST(SemanticHighlighting, DocCommentLinkPrimitive) {
  using K = HighlightingKind;
  checkDocLinks(R"cpp(
/// The types [`int`], [`unsigned`], [`void`], [bool] and [type@char]. Not
/// [`auto`], [`int`x] and [int::x].
void user();
)cpp",
                {{"[`int`]", K::Primitive},
                 {"[`unsigned`]", K::Primitive},
                 {"[`void`]", K::Primitive},
                 {"[bool]", K::Primitive},
                 {"[type@char]", K::Primitive}});
}

TEST(SemanticHighlighting, DocCommentLinkInHtml) {
  // Only what is in brackets is a link, not what is around it (the example of
  // rust-analyzer's capture).
  checkDocLinks(R"cpp(
struct Option {};
struct Box {};
//! the optional owned box, <code>[Option]<[Box\<T>]></code>.
//!
//! [Box\<T>]: ../../std/boxed/struct.Box.html
)cpp",
                {{"[Option]", HighlightingKind::Class}});
}

TEST(SemanticHighlighting, DocCommentLinkScopes) {
  using K = HighlightingKind;
  // A doc comment sees what the declaration it documents sees: the names of a
  // class for the comment of a class and of its members.
  checkDocLinks(
      R"cpp(
namespace a { struct X {}; void y(); }
namespace b {
/// [X] is not visible, [a::X] is.
void g();

/// A class sees its members: [member], [S::member], [helper], [other].
struct S {
  /// And so does the member: [member], [helper], [g].
  void f();
  int member;
  static void helper();
};
void other();
/// And from outside: [S::member], [b::S::member], [S::S], [S::f].
void tail();
}
namespace c {
using namespace a;
/// The using directive: [y], [X].
void h();
}
)cpp",
      {{"[a::X]", K::Class},
       {"[member]", K::Field},
       {"[S::member]", K::Field},
       {"[helper]", K::StaticMethod},
       {"[other]", K::Function},
       {"[member]", K::Field},
       {"[helper]", K::StaticMethod},
       {"[g]", K::Function},
       {"[S::member]", K::Field},
       {"[b::S::member]", K::Field},
       {"[S::S]", K::Class},
       {"[S::f]", K::Method},
       {"[y]", K::Function},
       {"[X]", K::Class}});
}

TEST(SemanticHighlighting, DocCommentLinkTemplatesAndIncomplete) {
  using K = HighlightingKind;
  // Nothing in what cannot be looked up: incomplete classes, dependent bases,
  // template parameters, locals, and names with template arguments.
  checkDocLinks(
      R"cpp(
struct Fwd;
union U;
template <class T> struct Base { void inherited(); };
/// [Fwd] and [Fwd::x] and [Fwd::Fwd] and [U::x] and [Tmpl] and [Tmpl::member]
/// and [Tmpl::Nested] and [Tmpl::inherited] and [Tmpl<int>] and [T].
template <class T> struct Tmpl : Base<T> {
  /// [member] and [Nested] and [inherited] and [T] and [Tmpl] and [Tmpl::T].
  void member();
  struct Nested {};
};
/// Not in the function: [local] and [x]. A parameter: [param].
int fn(int param) { struct local {}; int x; return x; }
template <class T> T var = T();
/// [var] and [fn] and [Tmpl::member::x]
void user();
)cpp",
      {{"[Fwd]", K::Class},
       {"[Tmpl]", K::Class},
       {"[Tmpl::member]", K::Method},
       {"[Tmpl::Nested]", K::Class},
       {"[member]", K::Method},
       {"[Nested]", K::Class},
       {"[Tmpl]", K::Class},
       {"[var]", K::Variable},
       {"[fn]", K::Function}});
}

TEST(SemanticHighlighting, DocCommentLinkInnerComments) {
  using K = HighlightingKind;
  // `//!` is the documentation of the context that the comment is in.
  checkDocLinks(
      R"cpp(
//! The file: [ns2::Hidden], but not [Hidden], and [Outer::mem].
namespace ns2 {
//! Inside the namespace: [Hidden], [ns2::Hidden], [Outer].
struct Hidden {};
}
struct Outer {
  //! Inside the class: [mem], [Outer], [Hidden] and [ns2::Hidden].
  int mem;
  /*! In a block comment: [mem]. */
};
/*! At the end of the file, [Outer] */
)cpp",
      {{"[ns2::Hidden]", K::Class},
       {"[Outer::mem]", K::Field},
       {"[Hidden]", K::Class},
       {"[ns2::Hidden]", K::Class},
       {"[Outer]", K::Class},
       {"[mem]", K::Field},
       {"[Outer]", K::Class},
       {"[ns2::Hidden]", K::Class},
       {"[mem]", K::Field},
       {"[Outer]", K::Class}});
}

TEST(SemanticHighlighting, DocCommentLinkBlockComments) {
  using K = HighlightingKind;
  checkDocLinks(R"cpp(
struct Foo {};
/** A [Foo] in the first line
 * and one at the end of the second [Foo]
 * [text][Foo]
 */
void a();
/*! [Foo] */
void b();
)cpp",
                {{"[Foo]", K::Class},
                 {"[Foo]", K::Class},
                 {"[text][Foo]", K::Class},
                 {"[Foo]", K::Class}});
}

TEST(SemanticHighlighting, DocCommentLinkConfig) {
  Config Cfg;
  Cfg.SemanticTokens.IntraDocLinks = false;
  WithContextValue WithCfg(Config::Key, std::move(Cfg));
  // The comment is a token all over, even where the link was.
  checkDocLinks(R"cpp(
struct Foo {};
/// A [Foo].
void a();
)cpp",
                {});
}

// The names in the code of fenced code blocks (#598, phase 3). The
// highlightings of a file the way the server gets them: parsed with a preamble,
// and with the inputs of the parse so that the code of the snippets can be
// parsed as well.
void checkSnippetHighlightings(
    llvm::StringRef Code, bool WithInputs = true,
    std::vector<std::pair<llvm::StringRef, llvm::StringRef>> AdditionalFiles =
        {},
    std::vector<std::string> ExtraArgs = {}) {
  Annotations Test(Code);
  TestTU TU;
  TU.Code = std::string(Test.code());
  TU.ExtraArgs.push_back("-std=c++20");
  TU.ExtraArgs.insert(TU.ExtraArgs.end(), ExtraArgs.begin(), ExtraArgs.end());
  for (auto File : AdditionalFiles)
    TU.AdditionalFiles.insert({File.first, std::string(File.second)});
  MockFS FS;
  auto Inputs = TU.inputs(FS);
  StoreDiags Diags;
  auto CI = buildCompilerInvocation(Inputs, Diags);
  ASSERT_TRUE(CI);
  auto Preamble = buildPreamble(testPath(TU.Filename), *CI, Inputs,
                                /*StoreInMemory=*/true,
                                /*PreambleCallback=*/nullptr);
  auto AST = ParsedAST::build(testPath(TU.Filename), Inputs, std::move(CI),
                              Diags.take(), Preamble);
  ASSERT_TRUE(AST);
  auto Actual =
      getSemanticHighlightings(*AST, /*IncludeInactiveRegionTokens=*/true,
                               WithInputs ? &Inputs : nullptr);
  for (auto &Token : Actual)
    Token.Modifiers &= ~ScopeModifierMask;
  EXPECT_EQ(Code, annotate(Test.code(), Actual));
  // The same again: the second time the analysis is not run again.
  auto Again =
      getSemanticHighlightings(*AST, /*IncludeInactiveRegionTokens=*/true,
                               WithInputs ? &Inputs : nullptr);
  for (auto &Token : Again)
    Token.Modifiers &= ~ScopeModifierMask;
  EXPECT_EQ(Code, annotate(Test.code(), Again));
}

TEST(SemanticHighlighting, DocSnippetNames) {
  // Without parsing: names are looked up from the scope of the documented
  // declaration. What the lookup does not find, a member for example, is what
  // the spelling is in the rest of the file. A name that the snippet declares
  // is not looked up.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] {
struct $Class_def[[Widget]] { void $Method_decl_readonly[[draw]]() const; static int $StaticField_decl_static[[count]]; };
int $Function_decl[[helper]](int);
enum $Enum_decl[[Color]] { $EnumConstant_decl_readonly[[Red]] };
}
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] w;
$Comment_documentation[[/// ]]w$Operator_injected[[.]]$Method_readonly_injected[[draw]]();
$Comment_documentation[[/// ]]$Primitive_injected[[int]] n $Operator_injected[[=]] $Namespace_injected[[ns]]$Operator_injected[[::]]$Function_injected[[helper]]($Namespace_injected[[ns]]$Operator_injected[[::]]$EnumConstant_readonly_injected[[Red]]);
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]]$Operator_injected[[::]]$StaticField_static_injected[[count]];
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp",
                            /*WithInputs=*/false);
}

TEST(SemanticHighlighting, DocSnippetNamesShadowedBySnippet) {
  // The name of a declaration in the snippet is not the one of the same name in
  // the file, and neither are the names that nothing declares.
  checkSnippetHighlightings(R"cpp(
int $Variable_def[[count]];
struct $Class_def[[Foo]] {};
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] count $Operator_injected[[=]] $Number_injected[[1]];
$Comment_documentation[[/// ]]count$Operator_injected[[++]];
$Comment_documentation[[/// ]]$Class_injected[[Foo]] f;
$Comment_documentation[[/// ]]unknown_name(f);
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp",
                            /*WithInputs=*/false);
}

TEST(SemanticHighlighting, DocSnippetNamesQualified) {
  // A qualified name is looked up in what is in front of it, and what is not
  // found there (the scope of `vector<int>` is not known) falls back to the
  // spelling.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[a]] { namespace $Namespace_decl[[b]] { struct $Class_def[[C]] { static void $StaticMethod_decl_static[[run]](); }; } }
template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]] struct $Class_def[[Vec]] { using $Typedef_decl[[iterator]] = $TemplateParameter[[T]] *; };
struct $Class_def[[Other]] { static void $StaticMethod_decl_static[[run]](); };
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[a]]$Operator_injected[[::]]$Namespace_injected[[b]]$Operator_injected[[::]]$Class_injected[[C]]$Operator_injected[[::]]$StaticMethod_static_injected[[run]]();
$Comment_documentation[[/// ]]$Operator_injected[[::]]$Namespace_injected[[a]]$Operator_injected[[::]]$Namespace_injected[[b]]$Operator_injected[[::]]$Class_injected[[C]] c;
$Comment_documentation[[/// ]]$Namespace_injected[[a]]$Operator_injected[[::]]nothing$Operator_injected[[::]]$StaticMethod_static_injected[[run]]();
$Comment_documentation[[/// ]]$Class_injected[[Vec]]$Operator_injected[[<]]$Primitive_injected[[int]]$Operator_injected[[>]]$Operator_injected[[::]]$Typedef_injected[[iterator]] it;
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp",
                            /*WithInputs=*/false);
}

TEST(SemanticHighlighting, DocSnippetParsedLocals) {
  // The code is parsed: locals, members and deduced types are what the AST
  // says. The template brackets and `auto` are not what the lexer thinks.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] {
struct $Class_def[[Widget]] {
  $Class_decl_constrDestr[[Widget]](int);
  void $Method_decl_readonly[[draw]]() const;
  int $Field_decl[[size]];
};
template $Bracket[[<]]class $TemplateParameter_def[[T]]$Bracket[[>]] struct $Class_def[[Box]] { $TemplateParameter[[T]] $Field_decl[[value]]; $TemplateParameter[[T]] $Method_decl_readonly[[get]]() const; };
}
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] $LocalVariable_def_injected[[w]]($Number_injected[[3]]);
$Comment_documentation[[/// ]]$LocalVariable_injected[[w]]$Operator_injected[[.]]$Method_readonly_injected[[draw]]();
$Comment_documentation[[/// ]]$Primitive_deduced_defaultLibrary_injected[[auto]] $LocalVariable_def_injected[[n]] $Operator_injected[[=]] $LocalVariable_injected[[w]]$Operator_injected[[.]]$Field_injected[[size]];
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Box]]$Bracket_injected[[<]]$Primitive_injected[[int]]$Bracket_injected[[>]] $LocalVariable_def_injected[[b]];
$Comment_documentation[[/// ]]$Primitive_injected[[int]] $LocalVariable_def_injected[[v]] $Operator_injected[[=]] $LocalVariable_injected[[b]]$Operator_injected[[.]]$Method_readonly_injected[[get]]() $Operator_injected[[+]] $LocalVariable_injected[[n]];
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp");
}

TEST(SemanticHighlighting, DocSnippetParsedScope) {
  // The code sees what the documented declaration sees: the names of its
  // namespace, but not those of namespaces it is not in.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] {
int $Function_decl[[inner]]();
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Function_injected[[inner]]();
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
}
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]inner();
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Function_injected[[inner]]();
$Comment_documentation[[/// ```]]
void $Function_decl[[outer]]();
)cpp");
}

TEST(SemanticHighlighting, DocSnippetParsedInClass) {
  // The documentation of a member is looked at from the namespace of the class,
  // which is complete: the class and what is declared after it are visible.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] {
struct $Class_def[[S]] {
  $Comment_documentation[[/// ```cpp]]
  $Comment_documentation[[/// ]]$Class_injected[[S]] $LocalVariable_def_injected[[s]];
  $Comment_documentation[[/// ]]$LocalVariable_injected[[s]]$Operator_injected[[.]]$Method_injected[[run]]($Function_injected[[later]]());
  $Comment_documentation[[/// ```]]
  void $Method_decl[[run]](int);
};
int $Function_decl[[later]]();
}
)cpp");
}

TEST(SemanticHighlighting, DocSnippetParsedBeforeTheDeclarations) {
  // A comment in the preamble (before the first declaration, after the
  // includes) is parsed at the end of the file: the declarations that come
  // later, and those of the headers, are visible.
  checkSnippetHighlightings(R"cpp(
#include "header.h"
$Comment_documentation[[//! ```cpp]]
$Comment_documentation[[//! ]]$Class_injected[[FromHeader]] $LocalVariable_def_injected[[h]];
$Comment_documentation[[//! ]]$Class_injected[[Later]] $LocalVariable_def_injected[[l]] $Operator_injected[[=]] $Function_injected[[make]]($LocalVariable_injected[[h]]);
$Comment_documentation[[//! ```]]
struct $Class_def[[Later]] {};
$Class[[Later]] $Function_decl[[make]]($Class[[FromHeader]]);
)cpp",
                            /*WithInputs=*/true,
                            {{"header.h", "struct FromHeader {};"}});
}

TEST(SemanticHighlighting, DocSnippetParsedDirectivesAreNotRun) {
  // The directives of the snippet are text: an include would put the header
  // into the function.
  checkSnippetHighlightings(R"cpp(
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Keyword_injected[[#include]] $String_injected[["snippet.h"]]
$Comment_documentation[[/// ]]$Keyword_injected[[#define]] LOCAL $Number_injected[[1]]
$Comment_documentation[[/// ]]Included $LocalVariable_def_injected[[i]];
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp",
                            /*WithInputs=*/true,
                            {{"snippet.h", "struct Included {};"}});
}

TEST(SemanticHighlighting, DocSnippetParsedMacros) {
  // Macros are what the preprocessor of the file says they are.
  checkSnippetHighlightings(R"cpp(
#define $Macro_decl[[SQUARE]](x) ((x) * (x))
#define $Macro_decl[[LIMIT]] 8
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Primitive_injected[[int]] $LocalVariable_def_injected[[a]] $Operator_injected[[=]] $Macro_injected[[SQUARE]]($Macro_injected[[LIMIT]]);
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp");
}

TEST(SemanticHighlighting, DocSnippetNotCode) {
  // What cannot be the body of a function is not parsed: the names in it are
  // looked up as without the inputs. An extra `}`, a comment that is not
  // closed, and an unterminated string.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] { struct $Class_def[[Widget]] {}; }
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] w; }
$Comment_documentation[[/// ```]]
void $Function_decl[[a]]();
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] w; $Comment_injected[[/* never closed]]
$Comment_documentation[[/// ```]]
void $Function_decl[[b]]();
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] w( ;
$Comment_documentation[[/// ```]]
void $Function_decl[[c]]();
)cpp");
}

TEST(SemanticHighlighting, DocSnippetParsedConfig) {
  const char *Code = R"cpp(
namespace $Namespace_decl[[ns]] { struct $Class_def[[Widget]] { void $Method_decl[[draw]](); }; }
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] w;
$Comment_documentation[[/// ]]w$Operator_injected[[.]]$Method_injected[[draw]]();
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp";
  {
    // Without parsing the names are looked up: `w` is declared by the code
    // and not found, `draw` is what its spelling says.
    Config Cfg;
    Cfg.SemanticTokens.SnippetParse = false;
    WithContextValue WithCfg(Config::Key, std::move(Cfg));
    checkSnippetHighlightings(Code);
  }
  {
    // Without names the code has its lexical tokens only.
    Config Cfg;
    Cfg.SemanticTokens.SnippetNames = false;
    WithContextValue WithCfg(Config::Key, std::move(Cfg));
    checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] { struct $Class_def[[Widget]] { void $Method_decl[[draw]](); }; }
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]ns$Operator_injected[[::]]Widget w;
$Comment_documentation[[/// ]]w$Operator_injected[[.]]draw();
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp");
  }
  {
    // The kinds that are disabled are not in the code either.
    Config Cfg;
    Cfg.SemanticTokens.DisabledKinds = {"Class", "Method"};
    WithContextValue WithCfg(Config::Key, std::move(Cfg));
    checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] { struct Widget { void draw(); }; }
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]Widget $LocalVariable_def_injected[[w]];
$Comment_documentation[[/// ]]$LocalVariable_injected[[w]]$Operator_injected[[.]]draw();
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp");
  }
}

TEST(SemanticHighlighting, DocSnippetOldStandard) {
  // The function that holds the code returns `auto`: it needs C++14. Before
  // that the names are looked up.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] { struct $Class_def[[Widget]] {}; }
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Namespace_injected[[ns]]$Operator_injected[[::]]$Class_injected[[Widget]] w;
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
)cpp",
                            /*WithInputs=*/true, {}, {"-std=c++11"});
}

TEST(SemanticHighlighting, DocSnippetParsedNested) {
  // `>>` closes two template argument lists: two brackets, not an operator.
  // Overlapping tokens would break the deltas of the protocol.
  Annotations Test(R"cpp(
template <class T> struct Box { T v; };
/// ```cpp
/// Box<Box<int>> b;
/// ```
void doc();
)cpp");
  TestTU TU;
  TU.Code = std::string(Test.code());
  TU.ExtraArgs.push_back("-std=c++20");
  MockFS FS;
  auto Inputs = TU.inputs(FS);
  StoreDiags Diags;
  auto CI = buildCompilerInvocation(Inputs, Diags);
  ASSERT_TRUE(CI);
  auto Preamble = buildPreamble(testPath(TU.Filename), *CI, Inputs, true,
                                /*PreambleCallback=*/nullptr);
  auto AST = ParsedAST::build(testPath(TU.Filename), Inputs, std::move(CI),
                              Diags.take(), Preamble);
  ASSERT_TRUE(AST);
  auto Tokens = getSemanticHighlightings(*AST, true, &Inputs);
  unsigned Brackets = 0;
  for (size_t I = 0; I < Tokens.size(); ++I) {
    if (Tokens[I].Kind == HighlightingKind::Bracket &&
        Tokens[I].R.start.line == 3)
      ++Brackets;
    if (I + 1 < Tokens.size() &&
        Tokens[I].R.start.line == Tokens[I + 1].R.start.line)
      EXPECT_LE(Tokens[I].R.end.character, Tokens[I + 1].R.start.character)
          << "tokens overlap: " << I;
  }
  EXPECT_EQ(Brackets, 4u);
  // And the tokens are encodable.
  auto Encoded = toSemanticTokens(Tokens, Test.code());
  EXPECT_EQ(Encoded.size(), Tokens.size());
}

TEST(SemanticHighlighting, DocSnippetParsedOperatorsInTheFile) {
  // Functions that have no identifier for a name (operators, conversions,
  // literals) are among the declarations the code is looked for in.
  checkSnippetHighlightings(R"cpp(
namespace $Namespace_decl[[ns]] {
struct $Class_def[[V]] {
  $Class_decl_constrDestr[[V]]();
  ~$Class_decl_constrDestr[[V]]();
  bool operator$Operator_decl[[==]]($Class[[V]]) const;
  operator int() const;
};
int operator""_v(unsigned long long);
$Comment_documentation[[/// ```cpp]]
$Comment_documentation[[/// ]]$Class_injected[[V]] $LocalVariable_def_injected[[v]];
$Comment_documentation[[/// ]]$Class_injected[[V]] $LocalVariable_def_injected[[w]] $Operator_injected[[=]] $LocalVariable_injected[[v]];
$Comment_documentation[[/// ```]]
void $Function_decl[[doc]]();
}
)cpp");
}

/// Keeps the thread of the analyses busy with an analysis until it is
/// released: what is deferred meanwhile is queued, and how it is queued does
/// not depend on how long the calls take (no pause is relied upon).
class HeldAnalysis {
public:
  /// The analysis to defer. It returns \p Found when it is released.
  std::function<bool()> analysis(bool Found = false) {
    return [this, Found] {
      std::unique_lock<std::mutex> Lock(Mu);
      Entered = true;
      CV.notify_all();
      CV.wait(Lock, [&] { return Released; });
      return Found;
    };
  }

  /// Waits until the analysis is running (and nothing else can start).
  void waitUntilRunning() {
    std::unique_lock<std::mutex> Lock(Mu);
    ASSERT_TRUE(
        CV.wait_for(Lock, std::chrono::seconds(30), [&] { return Entered; }));
  }

  void release() {
    std::lock_guard<std::mutex> Lock(Mu);
    Released = true;
    CV.notify_all();
  }

private:
  std::mutex Mu;
  std::condition_variable CV;
  bool Entered = false;
  bool Released = false;
};

TEST(DeferredSnippetAnalyses, OnlyTheLatestAnalysisOfAFileRuns) {
  std::mutex Mu;
  std::vector<std::string> Ran, Told;
  {
    DeferredSnippetAnalyses Deferred(
        [&](PathRef File) {
          std::lock_guard<std::mutex> Lock(Mu);
          Told.push_back(File.str());
        },
        std::chrono::milliseconds(0));
    auto Run = [&](std::string Name, bool Found) {
      return [&Mu, &Ran, Name, Found] {
        std::lock_guard<std::mutex> Lock(Mu);
        Ran.push_back(Name);
        return Found;
      };
    };
    HeldAnalysis Held;
    Deferred.defer("held.cpp", Held.analysis());
    Held.waitUntilRunning();
    // Nothing starts while the analysis is held: the second analysis of a.cpp
    // comes before any of them could.
    Deferred.defer("a.cpp", Run("a1", true));
    Deferred.defer("a.cpp", Run("a2", false));
    Deferred.defer("b.cpp", Run("b", true));
    Held.release();
    ASSERT_TRUE(Deferred.blockUntilIdle(timeoutSeconds(30)));
  }
  // The first analysis of a.cpp was replaced, and the owner is told about what
  // found something only.
  EXPECT_THAT(Ran, ElementsAre("a2", "b"));
  EXPECT_THAT(Told, ElementsAre("b.cpp"));
}

TEST(DeferredSnippetAnalyses, ForgottenFilesAreNotAnalysedNorReported) {
  std::mutex Mu;
  std::vector<std::string> Ran, Told;
  {
    DeferredSnippetAnalyses Deferred(
        [&](PathRef File) {
          std::lock_guard<std::mutex> Lock(Mu);
          Told.push_back(File.str());
        },
        std::chrono::milliseconds(0));
    auto Run = [&](std::string Name) {
      return [&Mu, &Ran, Name] {
        std::lock_guard<std::mutex> Lock(Mu);
        Ran.push_back(Name);
        return true;
      };
    };
    // What has not started is dropped, and what is not known is ignored.
    HeldAnalysis Held;
    Deferred.defer("a.cpp", Held.analysis(/*Found=*/true));
    Held.waitUntilRunning();
    Deferred.defer("b.cpp", Run("b"));
    Deferred.defer("c.cpp", Run("c"));
    Deferred.forget("b.cpp");
    Deferred.forget("unknown.cpp");
    // The analysis that is running goes on, but nobody is told about what it
    // found: the file is closed.
    Deferred.forget("a.cpp");
    Held.release();
    ASSERT_TRUE(Deferred.blockUntilIdle(timeoutSeconds(30)));
    EXPECT_THAT(Ran, ElementsAre("c"));
    EXPECT_THAT(Told, ElementsAre("c.cpp"));

    // A file that is opened again is analysed and reported again.
    Deferred.defer("a.cpp", Run("a"));
    ASSERT_TRUE(Deferred.blockUntilIdle(timeoutSeconds(30)));
  }
  EXPECT_THAT(Ran, ElementsAre("c", "a"));
  EXPECT_THAT(Told, ElementsAre("c.cpp", "a.cpp"));
}

TEST(DeferredSnippetAnalyses, WhatHasNotStartedIsDropped) {
  std::atomic<bool> Ran{false};
  auto Start = std::chrono::steady_clock::now();
  {
    DeferredSnippetAnalyses Deferred(nullptr, std::chrono::seconds(60));
    Deferred.defer("a.cpp", [&] {
      Ran = true;
      return false;
    });
  }
  EXPECT_FALSE(Ran);
  // The destructor did not wait for the pause.
  EXPECT_LT(std::chrono::steady_clock::now() - Start, std::chrono::seconds(30));
}

TEST(SemanticHighlighting, DocSnippetDeferred) {
  // A request that finds no analysis for the text answers with what it knows
  // and leaves the parse to the analyses that run later.
  struct Built {
    ParseInputs Inputs;
    std::unique_ptr<ParsedAST> AST;
  };
  MockFS FS;
  auto Build = [&](llvm::StringRef Code) {
    TestTU TU;
    TU.Filename = "deferred-snippet-test.cpp";
    TU.Code = std::string(Code);
    TU.ExtraArgs.push_back("-std=c++20");
    Built B;
    B.Inputs = TU.inputs(FS);
    StoreDiags Diags;
    auto CI = buildCompilerInvocation(B.Inputs, Diags);
    EXPECT_TRUE(CI);
    auto Preamble = buildPreamble(testPath(TU.Filename), *CI, B.Inputs,
                                  /*StoreInMemory=*/true,
                                  /*PreambleCallback=*/nullptr);
    auto AST = ParsedAST::build(testPath(TU.Filename), B.Inputs, std::move(CI),
                                Diags.take(), Preamble);
    B.AST = std::make_unique<ParsedAST>(std::move(*AST));
    return B;
  };
  auto Code = [](llvm::StringRef Snippet, llvm::StringRef Tail) {
    return ("\nnamespace ns { struct Widget { void draw() const; }; }\n"
            "/// ```cpp\n/// " +
            Snippet + "\n/// ```\nvoid doc();\n" + Tail)
        .str();
  };
  auto KindAt = [](llvm::ArrayRef<HighlightingToken> Tokens, int Line,
                   int Column) -> std::optional<HighlightingKind> {
    for (const HighlightingToken &T : Tokens)
      if (T.R.start.line == Line && T.R.start.character == Column)
        return T.Kind;
    return std::nullopt;
  };
  std::atomic<int> News{0};
  DeferredSnippetAnalyses Deferred([&](PathRef) { ++News; },
                                   std::chrono::milliseconds(0));
  const auto Wait = [&] {
    ASSERT_TRUE(Deferred.blockUntilIdle(timeoutSeconds(30)));
  };
  const std::string Original = Code("ns::Widget w;", "");

  // The name `w` is the code's own: nothing is known about it until the code
  // is parsed. `Widget` is looked up.
  Built A = Build(Original);
  auto First = getSemanticHighlightings(*A.AST, true, &A.Inputs, &Deferred);
  EXPECT_EQ(KindAt(First, 3, 8), HighlightingKind::Class);
  EXPECT_EQ(KindAt(First, 3, 15), std::nullopt);
  Wait();
  EXPECT_EQ(News, 1);
  auto Second = getSemanticHighlightings(*A.AST, true, &A.Inputs, &Deferred);
  EXPECT_EQ(KindAt(Second, 3, 15), HighlightingKind::LocalVariable);

  // An edit elsewhere in the file: the analysis of the text before it is what
  // the request uses until its own has run, and it finds the same.
  Built B = Build(Code("ns::Widget w;", "int unrelated;\n"));
  auto Third = getSemanticHighlightings(*B.AST, true, &B.Inputs, &Deferred);
  EXPECT_EQ(KindAt(Third, 3, 15), HighlightingKind::LocalVariable);
  Wait();
  EXPECT_EQ(News, 1);

  // An edit of the code: it is not known, until the analysis has run.
  Built C = Build(Code("ns::Widget v;", ""));
  auto Fourth = getSemanticHighlightings(*C.AST, true, &C.Inputs, &Deferred);
  EXPECT_EQ(KindAt(Fourth, 3, 15), std::nullopt);
  Wait();
  EXPECT_EQ(News, 2);
  auto Fifth = getSemanticHighlightings(*C.AST, true, &C.Inputs, &Deferred);
  EXPECT_EQ(KindAt(Fifth, 3, 15), HighlightingKind::LocalVariable);
}

TEST(SemanticHighlighting, DocNamesFromTheHeaders) {
  // A name that only a header declares is not in the table of identifiers of
  // the file until it is looked for: links and code find it all the same.
  TestTU TU = TestTU::withCode(
      "/// A [FromHeader] and [Fn].\n/// ```cpp\n/// FromHeader x;\n/// ```\n"
      "void doc();\n");
  TU.HeaderCode = "struct FromHeader {}; int Fn();";
  auto AST = TU.build();
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto KindAt = [&](int Line, int Column) -> std::optional<HighlightingKind> {
    for (const HighlightingToken &T : Tokens)
      if (T.R.start.line == Line && T.R.start.character == Column)
        return T.Kind;
    return std::nullopt;
  };
  EXPECT_EQ(KindAt(0, 6), HighlightingKind::Class);
  EXPECT_EQ(KindAt(0, 23), HighlightingKind::Function);
  EXPECT_EQ(KindAt(2, 4), HighlightingKind::Class);
}

TEST(SemanticHighlighting, DocCommentLinkLongLines) {
  // The links of a line are found in time linear to its length, and a line of
  // more than MaxDocLinkLineLength characters has none: text like `[[[[` or
  // `[`a [`a ` took minutes (the search for the end of every bracket and code
  // span went to the end of the line) and the request waited for them.
  auto Repeat = [](llvm::StringRef Unit, size_t Count) {
    std::string Result;
    Result.reserve(Unit.size() * Count);
    for (size_t I = 0; I < Count; ++I)
      Result += Unit;
    return Result;
  };
  const size_t Cap = MaxDocLinkLineLength;
  struct Line {
    std::string Text;
    /// How many links there are in it.
    unsigned Links;
  };
  const std::vector<Line> Lines = {
      // The text that the search looks at: as long as it can be, and one more.
      {std::string(Cap - 8, 'x') + "[Widget]", 1},
      {std::string(Cap - 7, 'x') + "[Widget]", 0},
      // Hostile lines that are looked at: the link that ends each is found.
      {Repeat("[", 2000) + "[Widget]", 1},
      {Repeat("[`a ", 800) + "[Widget]", 1},
      // (Not at the start of the line: that would be the fence of a code
      // block.)
      {"x" + Repeat("`", 2000) + "[Widget]", 1},
      {Repeat("<a ", 1300) + "[Widget]", 1},
      {Repeat("\\[", 1000) + "[Widget]", 1},
      {Repeat("[", 1000) + "[Widget]" + Repeat("]", 1000), 1},
      {Repeat("[x][", 400) + "[Widget]", 1},
      {Repeat("[x]: ", 500) + "[Widget]", 1},
      // Hostile lines that are not: nothing is waited for.
      {Repeat("[", 100000), 0},
      {Repeat("[`a ", 60000), 0},
      {Repeat("<a ", 100000) + "[Widget]", 0},
      {Repeat("[", 50000) + "[Widget]" + Repeat("]", 50000), 0},
      {Repeat("`[", 100000), 0},
      {Repeat("[x][", 50000), 0},
  };
  std::string Code = "struct Widget {};\n";
  for (const Line &L : Lines)
    Code += "/// " + L.Text + "\n";
  Code += "void doc();\n";
  auto AST = TestTU::withCode(Code).build();

  auto Start = std::chrono::steady_clock::now();
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto Elapsed = std::chrono::steady_clock::now() - Start;

  std::map<int, unsigned> LinksOnLine;
  for (const HighlightingToken &T : Tokens)
    if (T.Modifiers & (1u << unsigned(HighlightingModifier::IntraDocLink)))
      ++LinksOnLine[T.R.start.line];
  for (size_t I = 0; I < Lines.size(); ++I)
    EXPECT_EQ(LinksOnLine[I + 1], Lines[I].Links)
        << "line " << I << ": " << Lines[I].Text.substr(0, 20) << "...";
  // It takes milliseconds. (Before, minutes: the limit is far from both.)
  EXPECT_LT(Elapsed, std::chrono::seconds(5));
}

/// What a ClangdServer is told about the semantics of files.
class SemanticsRecorder : public ClangdServer::Callbacks {
public:
  void onSemanticsMaybeChanged(PathRef File) override {
    std::lock_guard<std::mutex> Lock(Mu);
    Files.push_back(File.str());
  }
  std::vector<std::string> files() {
    std::lock_guard<std::mutex> Lock(Mu);
    return Files;
  }

private:
  std::mutex Mu;
  std::vector<std::string> Files;
};

/// The code of a file with a snippet in a doc comment (`Widget w<N>;` on line
/// 2, the name starts at column 11), different from the one of any other test
/// and of an earlier run: what is found for the code of a snippet is remembered
/// by the text of the file and by the code.
std::string uniqueSnippetCode() {
  static std::atomic<int> Counter{0};
  return "struct Widget {};\n/// ```cpp\n/// Widget w" +
         std::to_string(++Counter) + ";\n/// ```\nvoid doc();\n";
}

std::optional<HighlightingKind> kindAt(llvm::ArrayRef<HighlightingToken> Tokens,
                                       int Line, int Column) {
  for (const HighlightingToken &T : Tokens)
    if (T.R.start.line == Line && T.R.start.character == Column)
      return T.Kind;
  return std::nullopt;
}

TEST(ClangdServerSemanticTokens, SnippetsAreAnalysedAfterTheRequest) {
  // ClangdServer, the request for the tokens, the analysis that runs after it
  // and the notification, end to end: the name that the code declares is not
  // known when the request answers, the analysis finds it, and the client is
  // told once, for the file, to ask again.
  MockFS FS;
  MockCompilationDatabase CDB;
  CDB.ExtraClangFlags.push_back("-std=c++20");
  SemanticsRecorder Callbacks;
  auto Opts = ClangdServer::optsForTest();
  Opts.SnippetAnalysisPause = std::chrono::milliseconds(0);
  ClangdServer Server(CDB, FS, Opts, &Callbacks);
  const std::string File = testPath("doc-snippets-server.cpp");
  const std::string Code = uniqueSnippetCode();
  runAddDocument(Server, File, Code);
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  // The publication of the preamble tells as well.
  const size_t Before = Callbacks.files().size();

  auto First = runSemanticHighlights(Server, File);
  ASSERT_TRUE(bool(First)) << First.takeError();
  // The name of the type is looked up, `w` is the code's own.
  EXPECT_EQ(kindAt(*First, 2, 4), HighlightingKind::Class);
  EXPECT_EQ(kindAt(*First, 2, 11), std::nullopt);
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Callbacks.files(), SizeIs(Before + 1));
  EXPECT_EQ(Callbacks.files().back(), File);

  auto Second = runSemanticHighlights(Server, File);
  ASSERT_TRUE(bool(Second)) << Second.takeError();
  EXPECT_EQ(kindAt(*Second, 2, 11), HighlightingKind::LocalVariable);
  // Nothing new was found, nobody is told.
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Callbacks.files(), SizeIs(Before + 1));

  // An edit elsewhere: the code is analysed again for the new text, finds what
  // it found before (which the request answers with meanwhile), and nobody is
  // told.
  runAddDocument(Server, File, Code + "int unrelated;\n");
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  const size_t AfterEdit = Callbacks.files().size();
  auto Third = runSemanticHighlights(Server, File);
  ASSERT_TRUE(bool(Third)) << Third.takeError();
  EXPECT_EQ(kindAt(*Third, 2, 11), HighlightingKind::LocalVariable);
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  EXPECT_THAT(Callbacks.files(), SizeIs(AfterEdit));
}

TEST(ClangdServerSemanticTokens, NothingIsReportedForAClosedFile) {
  MockFS FS;
  MockCompilationDatabase CDB;
  CDB.ExtraClangFlags.push_back("-std=c++20");
  SemanticsRecorder Callbacks;
  auto Opts = ClangdServer::optsForTest();
  // The analysis would not start before the file is closed.
  Opts.SnippetAnalysisPause = std::chrono::minutes(1);
  ClangdServer Server(CDB, FS, Opts, &Callbacks);
  const std::string File = testPath("doc-snippets-closed.cpp");
  runAddDocument(Server, File, uniqueSnippetCode());
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  const size_t Before = Callbacks.files().size();

  ASSERT_TRUE(bool(runSemanticHighlights(Server, File)));
  Server.removeDocument(File);
  // The analysis that was waiting is gone: the server is idle at once (it
  // waits for the pause of a minute otherwise).
  ASSERT_TRUE(Server.blockUntilIdleForTest(/*TimeoutSeconds=*/10));
  EXPECT_THAT(Callbacks.files(), SizeIs(Before));
}

TEST(ClangdServerSemanticTokens, RequestAfterTheFileWasClosed) {
  // A request that was queued before the file was closed runs after it, and
  // must not start an analysis for a file that is not open.
  MockFS FS;
  MockCompilationDatabase CDB;
  CDB.ExtraClangFlags.push_back("-std=c++20");
  SemanticsRecorder Callbacks;
  auto Opts = ClangdServer::optsForTest();
  Opts.SnippetAnalysisPause = std::chrono::minutes(1);
  ClangdServer Server(CDB, FS, Opts, &Callbacks);
  const std::string File = testPath("doc-snippets-queued.cpp");
  runAddDocument(Server, File, uniqueSnippetCode());
  ASSERT_TRUE(Server.blockUntilIdleForTest());
  const size_t Before = Callbacks.files().size();

  // Holds the worker of the file, so that the request waits behind it.
  HeldAnalysis Held;
  auto Hold = Held.analysis();
  Server.customAction(File, "Hold", [&](llvm::Expected<InputsAndAST> AST) {
    EXPECT_TRUE(bool(AST));
    if (!AST)
      llvm::consumeError(AST.takeError());
    Hold();
  });
  Held.waitUntilRunning();
  std::promise<bool> Answered;
  Server.semanticHighlights(
      File, [&](llvm::Expected<std::vector<HighlightingToken>> Tokens) {
        const bool Ok = bool(Tokens);
        if (!Ok)
          llvm::consumeError(Tokens.takeError());
        Answered.set_value(Ok);
      });
  Server.removeDocument(File);
  Held.release();
  auto Future = Answered.get_future();
  ASSERT_EQ(Future.wait_for(std::chrono::seconds(30)),
            std::future_status::ready);
  ASSERT_TRUE(Server.blockUntilIdleForTest(/*TimeoutSeconds=*/10));
  EXPECT_THAT(Callbacks.files(), SizeIs(Before));
}

} // namespace
} // namespace clangd
} // namespace clang
