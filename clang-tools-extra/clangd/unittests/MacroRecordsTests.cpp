//===-- MacroRecordsTests.cpp -----------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Annotations.h"
#include "Compiler.h"
#include "Diagnostics.h"
#include "Hover.h"
#include "MacroRecords.h"
#include "ParsedAST.h"
#include "QuoteToken.h"
#include "SemanticHighlighting.h"
#include "SourceCode.h"
#include "TestFS.h"
#include "TestTU.h"
#include "XRefs.h"
#include "clang/AST/Decl.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/DiagnosticIDs.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Format/Format.h"
#include "clang/Frontend/CompilerInvocation.h"
#include "clang/Index/IndexSymbol.h"
#include "clang/Lex/HeaderSearchOptions.h"
#include "clang/Tooling/Syntax/Tokens.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/ScopeExit.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/FileSystem.h"
#include "llvm/Support/ScopedPrinter.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace clang {
namespace clangd {
namespace {

using ::testing::Contains;
using ::testing::ElementsAre;
using ::testing::Field;
using ::testing::IsEmpty;
using ::testing::Not;
using ::testing::StartsWith;

// The [Begin, End) offsets of an annotated range.
std::pair<unsigned, unsigned> offsets(const Annotations &Test,
                                      llvm::StringRef Name) {
  llvm::Annotations::Range R = Test.llvm::Annotations::range(Name);
  return {R.Begin, R.End};
}

std::pair<unsigned, unsigned> offsets(const MacroRecordTable::Extent &E) {
  return {E.Begin, E.End};
}

const Diag *findDiag(const ParsedAST &AST, llvm::StringRef Message) {
  for (const Diag &D : AST.getDiagnostics())
    if (D.Message == Message)
      return &D;
  return nullptr;
}

TEST(MacroRecords, InvocationTable) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro ok(token_sequence ts) { return @@{ 1 }; }
__macro bad(token_sequence ts) { (void)mx::__error(ts[0], "bad"); return @@{ 2 }; }
int a = $a[[ok!(x)]];
int b = $b[[bad!(y)]]; // error-ok
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  llvm::ArrayRef<MacroRecordTable::Invocation> Invocations =
      AST.getMacroRecordTable().invocations();
  ASSERT_EQ(Invocations.size(), 2u);
  EXPECT_EQ(offsets(Invocations[0].Range), offsets(Test, "a"));
  EXPECT_THAT(Invocations[0].Statuses, ElementsAre(0u));
  EXPECT_FALSE(Invocations[0].Truncated);
  EXPECT_EQ(offsets(Invocations[1].Range), offsets(Test, "b"));
  EXPECT_THAT(Invocations[1].Statuses, ElementsAre(1u));
  EXPECT_FALSE(Invocations[1].Truncated);
}

TEST(MacroRecords, InvocationsDisagree) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The deferred invocation, then its two instantiations, the second of
  // which reports a located error.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2)
    (void)mx::__error(ts[0], "two refused");
  return @@{ 1 };
}
template <int N> int pick() { return $dep[[dep!(N, tok)]]; }
int i = pick<1>();
int j = pick<2>(); // error-ok
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  EXPECT_EQ(Table.invocations().size(), 1u);
  const MacroRecordTable::Invocation *Dep =
      Table.invocationAt(offsets(Test, "dep").first);
  ASSERT_NE(Dep, nullptr);
  EXPECT_EQ(offsets(Dep->Range), offsets(Test, "dep"));
  EXPECT_THAT(Dep->Statuses, ElementsAre(3u, 0u, 1u));
  // Expansion ids come from a process-wide counter, so the test pins them as
  // the -Rmacro-record run of this code does: E, E + 1, E + 2.
  ASSERT_EQ(Dep->Expansions.size(), 3u);
  unsigned E = Dep->Expansions.front();
  EXPECT_THAT(Dep->Expansions, ElementsAre(E, E + 1, E + 2));
  EXPECT_FALSE(Dep->Truncated);
}

TEST(MacroRecords, PreambleRecordsLost) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include "inc.h"
int m = $m[[ok!(w)]];
int r = $ri[[ref!($r[[target]])]];
int n = $ni[[hint!($n[[q]])]];
int ml = $mli[[lnk!($mlc[[c]] $mld[[d]])]];
int w = undeclared_name; // error-ok
// This comment makes the main file longer than the offsets of the header's
// hover and link, so that a header record keyed by its own offsets would
// land here. It is long enough for that, and then some more, and then some
// more again.
)cpp");
  // The header's hover comes first, so that its offsets are inside the main
  // file.
  Annotations Header(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro hint(token_sequence ts) { (void)mx::__hover(ts[0], "from the header"); return @@{ 1 }; }
int hh = hint!($hh[[z]]);
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int hl = lnk!($ha[[a]] $hb[[b]]);
namespace lib { int target = 1; }
__macro ok(token_sequence ts) { return @@{ 1 }; }
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); return @@{ 0 }; }
int h = ok!(z);
int hr = ref!(target);
)cpp");
  // A header's records never reach the table. In the preamble they are never
  // re-evaluated; after a declaration the header is parsed with the main
  // file, and the main-file filter drops them.
  for (llvm::StringRef Prefix : {"", "int first_decl;\n"}) {
    SCOPED_TRACE(Prefix);
    TestTU TU = TestTU::withCode(Prefix.str() +
                                 withReflectionOperator(Test.code()));
    useRealLibcxx(TU);
    TU.AdditionalFiles["inc.h"] = withReflectionOperator(Header.code());
    ParsedAST AST = TU.build();
    auto Shifted = [&](llvm::StringRef Name) {
      auto [Begin, End] = offsets(Test, Name);
      return std::make_pair(unsigned(Prefix.size() + Begin),
                            unsigned(Prefix.size() + End));
    };
    llvm::ArrayRef<MacroRecordTable::Invocation> Invocations =
        AST.getMacroRecordTable().invocations();
    ASSERT_EQ(Invocations.size(), 4u);
    EXPECT_EQ(offsets(Invocations[0].Range), Shifted("m"));
    EXPECT_EQ(offsets(Invocations[1].Range), Shifted("ri"));
    EXPECT_EQ(offsets(Invocations[2].Range), Shifted("ni"));
    EXPECT_EQ(offsets(Invocations[3].Range), Shifted("mli"));
    // The header's reference to lib::target is lost as well.
    auto Refs = AST.getMacroRecordTable().refsTo(&findDecl(AST, "lib::target"));
    ASSERT_EQ(Refs.size(), 1u);
    EXPECT_EQ(offsets(Refs[0].Range), Shifted("r"));
    // So is the header's hover: the main file has a text only where its own
    // invocation of the header's macro recorded one.
    const SourceManager &SM = AST.getSourceManager();
    auto [HeaderBegin, HeaderEnd] = offsets(Header, "hh");
    ASSERT_LT(HeaderEnd, SM.getBufferData(SM.getMainFileID()).size());
    auto TextsAt = [&](unsigned Offset) {
      return AST.getMacroRecordTable().hoverTexts(
          SM.getComposedLoc(SM.getMainFileID(), Offset), SM);
    };
    EXPECT_THAT(TextsAt(Shifted("n").first), ElementsAre("from the header"));
    EXPECT_THAT(TextsAt(HeaderBegin), IsEmpty());
    // And the header's link: the main file has only its own invocation's.
    llvm::ArrayRef<MacroRecordTable::Link> Links =
        AST.getMacroRecordTable().links();
    ASSERT_EQ(Links.size(), 1u);
    EXPECT_EQ(offsets(Links[0].Use), Shifted("mld"));
    EXPECT_EQ(offsets(Links[0].Def), Shifted("mlc"));
    auto [HeaderLinkBegin, HeaderLinkEnd] = offsets(Header, "hb");
    ASSERT_LT(HeaderLinkEnd, SM.getBufferData(SM.getMainFileID()).size());
    EXPECT_FALSE(AST.getMacroRecordTable().link(
        SM.getComposedLoc(SM.getMainFileID(), HeaderLinkBegin), SM));
    EXPECT_THAT(AST.getDiagnostics(),
                Not(Contains(Field(&Diag::Message, StartsWith("macro ")))));
    EXPECT_THAT(AST.getDiagnostics(),
                ElementsAre(Field(
                    &Diag::Message,
                    "use of undeclared identifier 'undeclared_name'")));
  }
}

// The offsets of each extent, for comparing a link group.
std::vector<std::pair<unsigned, unsigned>>
offsets(llvm::ArrayRef<MacroRecordTable::Extent> Extents) {
  std::vector<std::pair<unsigned, unsigned>> Result;
  for (const MacroRecordTable::Extent &E : Extents)
    Result.push_back(offsets(E));
  return Result;
}

std::optional<std::pair<unsigned, unsigned>>
offsets(const std::optional<MacroRecordTable::Extent> &E) {
  if (!E)
    return std::nullopt;
  return offsets(*E);
}

// The header of the link tests' code.
constexpr llvm::StringLiteral LinkPrelude = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
)cpp";

TEST(MacroRecords, LinkTable) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test((LinkPrelude + R"cpp(
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int $a[[a]] = lnk!($def[[d]] $use[[u]]);
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const syntax::TokenBuffer &TB = AST.getTokens();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  auto At = [&](unsigned Offset) {
    return SM.getComposedLoc(SM.getMainFileID(), Offset);
  };
  unsigned DefBegin = offsets(Test, "def").first;
  auto [UseBegin, UseEnd] = offsets(Test, "use");
  ASSERT_EQ(Table.links().size(), 1u);
  EXPECT_EQ(offsets(Table.links()[0].Use), offsets(Test, "use"));
  EXPECT_EQ(offsets(Table.links()[0].Def), offsets(Test, "def"));
  // The members are half-open, as reference records are.
  EXPECT_EQ(offsets(Table.link(At(UseBegin), SM)), offsets(Test, "def"));
  EXPECT_EQ(offsets(Table.link(At(UseEnd), SM)), std::nullopt);
  // The cursor variant takes the token on the cursor's left too.
  EXPECT_EQ(offsets(Table.link(At(UseEnd), TB)), offsets(Test, "def"));
  EXPECT_EQ(offsets(Table.link(At(DefBegin), SM)), std::nullopt);
  EXPECT_TRUE(Table.isLinkDefinition(At(DefBegin), SM));
  EXPECT_FALSE(Table.isLinkDefinition(At(UseBegin), SM));
  for (unsigned Offset : {DefBegin, UseBegin})
    EXPECT_THAT(offsets(Table.linkGroup(At(Offset), SM)),
                ElementsAre(offsets(Test, "def"), offsets(Test, "use")))
        << Offset;
  EXPECT_THAT(Table.linkGroup(At(offsets(Test, "a").first), SM), IsEmpty());
  EXPECT_FALSE(Table.linksDisagree(At(UseBegin), SM));
}

TEST(MacroRecords, LinkChainIsOneGroup) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test((LinkPrelude + R"cpp(
__macro chain(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__link(ts[2], ts[1]); return @@{ 0 }; }
int v = chain!($a[[a]] $b[[b]] $c[[c]]);
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  auto At = [&](llvm::StringRef Name) {
    return SM.getComposedLoc(SM.getMainFileID(), offsets(Test, Name).first);
  };
  EXPECT_THAT(offsets(Table.linkGroup(At("c"), SM)),
              ElementsAre(offsets(Test, "a"), offsets(Test, "b"),
                          offsets(Test, "c")));
  EXPECT_EQ(offsets(Table.link(At("c"), SM)), offsets(Test, "b"));
  EXPECT_EQ(offsets(Table.link(At("b"), SM)), offsets(Test, "a"));
  EXPECT_EQ(offsets(Table.link(At("a"), SM)), std::nullopt);
  EXPECT_TRUE(Table.isLinkDefinition(At("a"), SM));
  EXPECT_TRUE(Table.isLinkDefinition(At("b"), SM));
  EXPECT_FALSE(Table.isLinkDefinition(At("c"), SM));
}

// Two expansions of one invocation link its use: the first to ts[0], the
// second, which reports an error, to ts[1].
constexpr llvm::StringLiteral DisagreeingLinkCode = R"cpp(
__macro dep_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
  (void)mx::__link(ts[2], two ? ts[1] : ts[0]);
  if (two)
    (void)mx::__error(ts[0], "two refused");
  return @@{ 1 };
}
template <int N> int pick_link() { return $inv[[dep_link!(N, $d1[[a]] $d2[[b]] $u[[a]])]]; }
int p1 = pick_link<1>();
int p2 = pick_link<2>(); // error-ok
)cpp";

TEST(MacroRecords, LinksDisagree) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test((LinkPrelude + DisagreeingLinkCode).str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  // The two delivered expansions (statuses 0 and 1) after the deferred one.
  const MacroRecordTable::Invocation *Dep =
      Table.invocationAt(offsets(Test, "inv").first);
  ASSERT_NE(Dep, nullptr);
  EXPECT_THAT(Dep->Statuses, ElementsAre(3u, 0u, 1u));
  // At the use (column 60) and at both definitions (56, 58).
  for (llvm::StringRef Name : {"u", "d1", "d2"}) {
    SCOPED_TRACE(Name);
    SourceLocation Loc =
        SM.getComposedLoc(SM.getMainFileID(), offsets(Test, Name).first);
    EXPECT_TRUE(Table.linksDisagree(Loc, SM));
    EXPECT_EQ(offsets(Table.link(Loc, SM)), std::nullopt);
    EXPECT_THAT(Table.linkGroup(Loc, SM), IsEmpty());
    EXPECT_FALSE(Table.isLinkDefinition(Loc, SM));
  }
  EXPECT_THAT(Table.links(), IsEmpty());
}

TEST(MacroRecords, LinkAbsentInOneExpansionDisagrees) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The second expansion reports an error and links nothing: the use is
  // linked in one delivered expansion and absent from the other.
  Annotations Test((LinkPrelude + R"cpp(
__macro dep_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
  if (two)
    (void)mx::__error(ts[0], "two refused");
  else
    (void)mx::__link(ts[2], ts[0]);
  return @@{ 1 };
}
template <int N> int pick_link() { return $inv[[dep_link!(N, $d1[[a]] b $u[[a]])]]; }
int p1 = pick_link<1>();
int p2 = pick_link<2>(); // error-ok
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  const MacroRecordTable::Invocation *Dep =
      Table.invocationAt(offsets(Test, "inv").first);
  ASSERT_NE(Dep, nullptr);
  EXPECT_THAT(Dep->Statuses, ElementsAre(3u, 0u, 1u));
  SourceLocation Use =
      SM.getComposedLoc(SM.getMainFileID(), offsets(Test, "u").first);
  EXPECT_TRUE(Table.linksDisagree(Use, SM));
  EXPECT_EQ(offsets(Table.link(Use, SM)), std::nullopt);
  EXPECT_THAT(Table.links(), IsEmpty());
}

TEST(MacroRecords, LinkOutsideInvocationDropped) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The compiler records a definition from a quote in the macro's own body,
  // and the ends of an invocation written in a #define body (which has no
  // invocation record). A link counts only inside its own invocation.
  Annotations Test((LinkPrelude + R"cpp(
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
#define PAIR(a, b) lnk!(a b)
__macro body_link(token_sequence ts) { constexpr auto q = @@{ zz }; return mx::__link(ts[0], q[0]) ? @@{ 1 } : @@{ 0 }; }
static_assert(body_link!($a[[a]]) == 1);
int p = PAIR($d[[d]], $u[[u]]);
int k = lnk!($kd[[d]] $ku[[u]]);
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  ASSERT_EQ(Table.links().size(), 1u);
  EXPECT_EQ(offsets(Table.links()[0].Use), offsets(Test, "ku"));
  EXPECT_EQ(offsets(Table.links()[0].Def), offsets(Test, "kd"));
  for (llvm::StringRef Name : {"a", "d", "u"}) {
    SCOPED_TRACE(Name);
    SourceLocation Loc =
        SM.getComposedLoc(SM.getMainFileID(), offsets(Test, Name).first);
    EXPECT_FALSE(Table.linksDisagree(Loc, SM));
    EXPECT_EQ(offsets(Table.link(Loc, SM)), std::nullopt);
    EXPECT_THAT(Table.linkGroup(Loc, SM), IsEmpty());
  }
}

TEST(MacroRecords, LinksAgree) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Two delivered expansions of one invocation that link the use to one
  // definition agree: a template instantiated twice, and an invocation in a
  // preprocessor macro argument that the macro uses twice.
  Annotations Test((LinkPrelude + R"cpp(
#define TWICE(x) ((x) + (x))
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro agree_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  (void)mx::__link(ts[2], ts[0]);
  return @@{ 1 };
}
template <int N> int pick_link() { return $inv[[agree_link!(N, $d[[a]] b $u[[a]])]]; }
int p1 = pick_link<1>();
int p2 = pick_link<2>();
int t = TWICE($tinv[[lnk!($td[[a]] $tu[[a]])]]);
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  const MacroRecordTable::Invocation *Dep =
      Table.invocationAt(offsets(Test, "inv").first);
  ASSERT_NE(Dep, nullptr);
  EXPECT_THAT(Dep->Statuses, ElementsAre(3u, 0u, 0u));
  const MacroRecordTable::Invocation *Twice =
      Table.invocationAt(offsets(Test, "tinv").first);
  ASSERT_NE(Twice, nullptr);
  EXPECT_EQ(offsets(Twice->Range), offsets(Test, "tinv"));
  EXPECT_THAT(Twice->Statuses, ElementsAre(0u, 0u));
  ASSERT_EQ(Table.links().size(), 2u);
  EXPECT_EQ(offsets(Table.links()[0].Use), offsets(Test, "u"));
  EXPECT_EQ(offsets(Table.links()[0].Def), offsets(Test, "d"));
  EXPECT_EQ(offsets(Table.links()[1].Use), offsets(Test, "tu"));
  EXPECT_EQ(offsets(Table.links()[1].Def), offsets(Test, "td"));
  auto At = [&](llvm::StringRef Name) {
    return SM.getComposedLoc(SM.getMainFileID(), offsets(Test, Name).first);
  };
  for (auto [Use, Def] : {std::pair{"u", "d"}, std::pair{"tu", "td"}}) {
    SCOPED_TRACE(Use);
    EXPECT_FALSE(Table.linksDisagree(At(Use), SM));
    EXPECT_EQ(offsets(Table.link(At(Use), SM)), offsets(Test, Def));
    EXPECT_TRUE(Table.isLinkDefinition(At(Def), SM));
    EXPECT_THAT(offsets(Table.linkGroup(At(Use), SM)),
                ElementsAre(offsets(Test, Def), offsets(Test, Use)));
  }
}

TEST(MacroRecords, LinkTwoDefinitionsInOneExpansionDisagree) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // One expansion links the use to two definitions: it means neither.
  Annotations Test((LinkPrelude + R"cpp(
__macro two_defs(token_sequence ts) { (void)mx::__link(ts[2], ts[0]); (void)mx::__link(ts[2], ts[1]); return @@{ 0 }; }
int d = $inv[[two_defs!($d1[[a]] $d2[[b]] $u[[a]])]];
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  const MacroRecordTable::Invocation *Inv =
      Table.invocationAt(offsets(Test, "inv").first);
  ASSERT_NE(Inv, nullptr);
  EXPECT_THAT(Inv->Statuses, ElementsAre(0u));
  for (llvm::StringRef Name : {"u", "d1", "d2"}) {
    SCOPED_TRACE(Name);
    SourceLocation Loc =
        SM.getComposedLoc(SM.getMainFileID(), offsets(Test, Name).first);
    EXPECT_TRUE(Table.linksDisagree(Loc, SM));
    EXPECT_EQ(offsets(Table.link(Loc, SM)), std::nullopt);
    EXPECT_THAT(Table.linkGroup(Loc, SM), IsEmpty());
    EXPECT_FALSE(Table.isLinkDefinition(Loc, SM));
  }
  EXPECT_THAT(Table.links(), IsEmpty());
}

TEST(MacroRecords, LinkTruncatedGroup) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // split's last link, which joins its two pairs, is past the cap: each pair
  // is a group, and both are truncated. So is a group with a member in the
  // extent of a truncated invocation, whoever recorded its links: trunc
  // dropped a link between wrap's two `a`. The links are still served. A
  // group's invocation is the one that recorded its links: outer's, not the
  // nested invocation (never expanded) that holds its tokens.
  Annotations Test((LinkPrelude + R"cpp(
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro split(token_sequence ts) {
  for (int i = 0; i != 4095; ++i) (void)mx::__link(ts[1], ts[0]);
  (void)mx::__link(ts[3], ts[2]); (void)mx::__link(ts[2], ts[0]);
  return @@{ 0 }; }
__macro trunc(token_sequence ts) {
  for (int i = 0; i != 4096; ++i) (void)mx::__link(ts[3], ts[2]);
  (void)mx::__link(ts[1], ts[0]);
  return @@{ 0 }; }
__macro wrap(token_sequence ts) { (void)mx::__link(ts[4], ts[3]); return @@{ \(ts) }; }
__macro outer(token_sequence ts) { (void)mx::__link(ts[4], ts[3]); return @@{ 0 }; }
int s = $sinv[[split!($a1[[a]] $a2[[a]] $a3[[a]] $a4[[a]])]];
int w = $winv[[wrap!($tinv[[trunc!($w1[[a]] $w2[[a]] $c1[[c]] $c2[[c]])]])]];
int o = $oinv[[outer!(lnk!($o1[[a]] $o2[[a]]) a)]];
int k = $kinv[[lnk!($k1[[a]] $k2[[a]])]];
)cpp").str());
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  auto At = [&](llvm::StringRef Name) {
    return SM.getComposedLoc(SM.getMainFileID(), offsets(Test, Name).first);
  };
  auto Truncated = [&](llvm::StringRef Name) {
    const MacroRecordTable::Invocation *I =
        Table.invocationAt(offsets(Test, Name).first);
    return I && I->Truncated;
  };
  EXPECT_TRUE(Truncated("sinv"));
  EXPECT_TRUE(Truncated("tinv"));
  EXPECT_FALSE(Truncated("winv"));
  EXPECT_FALSE(Truncated("oinv"));
  EXPECT_FALSE(Truncated("kinv"));
  // Use, definition, the recording invocation, truncated.
  for (auto [Use, Def, Invocation, IsTruncated] :
       {std::tuple{"a2", "a1", "sinv", true},
        std::tuple{"a4", "a3", "sinv", true},
        std::tuple{"w2", "w1", "winv", true},
        std::tuple{"c2", "c1", "tinv", true},
        std::tuple{"o2", "o1", "oinv", false},
        std::tuple{"k2", "k1", "kinv", false}}) {
    SCOPED_TRACE(Use);
    EXPECT_FALSE(Table.linksDisagree(At(Use), SM));
    EXPECT_EQ(offsets(Table.link(At(Use), SM)), offsets(Test, Def));
    EXPECT_THAT(offsets(Table.linkGroup(At(Use), SM)),
                ElementsAre(offsets(Test, Def), offsets(Test, Use)));
    for (llvm::StringRef Member : {Def, Use}) {
      EXPECT_EQ(Table.linksTruncated(At(Member), SM), IsTruncated) << Member;
      EXPECT_EQ(offsets(Table.linkInvocation(At(Member), SM)),
                offsets(Test, Invocation))
          << Member;
    }
  }
  EXPECT_FALSE(Table.linksTruncated(At("kinv"), SM));
  EXPECT_EQ(offsets(Table.linkInvocation(At("kinv"), SM)), std::nullopt);
}

TEST(MacroRecords, HoverTexts) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Texts of one extent keep their order; nested extents give the innermost
  // first; extents of one length are taken in the order they were recorded.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro nest(token_sequence ts) {
  (void)mx::__hover(ts[0], ts[1], "pair");
  (void)mx::__hover(ts[0], "first");
  (void)mx::__hover(ts[0], "second");
  return @@{ 0 };
}
__macro overlap(token_sequence ts) {
  (void)mx::__hover(ts[1], ts[2], "recorded first");
  (void)mx::__hover(ts[0], ts[1], "recorded second");
  return @@{ 0 };
}
int a = $head^nest!(x$x^1 y$y^1);
int b = overlap!(p q$q^1 r);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  auto TextsAt = [&](llvm::StringRef Point) {
    auto Loc = sourceLocationInMainFile(SM, Test.point(Point));
    EXPECT_TRUE(static_cast<bool>(Loc)) << Point;
    return Loc ? Table.hoverTexts(*Loc, SM) : std::vector<std::string>();
  };
  EXPECT_THAT(TextsAt("x"), ElementsAre("first", "second", "pair"));
  EXPECT_THAT(TextsAt("y"), ElementsAre("pair"));
  EXPECT_THAT(TextsAt("head"), IsEmpty());
  EXPECT_THAT(TextsAt("q"), ElementsAre("recorded first", "recorded second"));
}

TEST(MacroRecords, InnermostReference) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A reference of two tokens and one of the first token: at a token, the
  // shortest extent that covers it says what it means.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int target = 1; struct widget {}; }
__macro nest(token_sequence ts) {
  (void)mx::__refers_to(ts[0], ts[1], @@lib::widget);
  (void)mx::__refers_to(ts[0], @@lib::target);
  return @@{ 0 };
}
int v = $head^nest!($pair[[$a[[al$ap^pha]] $b[[be$bp^ta]]]]);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Table = AST.getMacroRecordTable();
  auto At = [&](llvm::StringRef Point) {
    auto Loc = sourceLocationInMainFile(SM, Test.point(Point));
    EXPECT_TRUE(static_cast<bool>(Loc)) << Point;
    return Loc ? *Loc : SourceLocation();
  };
  std::optional<MacroRecordTable::Reference> Alpha = Table.entity(At("ap"), SM);
  ASSERT_TRUE(Alpha);
  EXPECT_EQ(Alpha->Entity->getQualifiedNameAsString(), "lib::target");
  EXPECT_EQ(offsets(Alpha->Range), offsets(Test, "a"));
  std::optional<MacroRecordTable::Reference> Beta = Table.entity(At("bp"), SM);
  ASSERT_TRUE(Beta);
  EXPECT_EQ(Beta->Entity->getQualifiedNameAsString(), "lib::widget");
  EXPECT_EQ(offsets(Beta->Range), offsets(Test, "pair"));
  EXPECT_FALSE(Table.referencesDisagree(At("ap"), SM));
  EXPECT_TRUE(Table.contains(At("ap"), SM));
  EXPECT_TRUE(Table.contains(At("bp"), SM));
  EXPECT_FALSE(Table.contains(At("head"), SM));
  // Each entity has its own reference.
  auto Widget = Table.refsTo(&findDecl(AST, "lib::widget"));
  ASSERT_EQ(Widget.size(), 1u);
  EXPECT_EQ(offsets(Widget[0].Range), offsets(Test, "pair"));
  auto Target = Table.refsTo(&findDecl(AST, "lib::target"));
  ASSERT_EQ(Target.size(), 1u);
  EXPECT_EQ(offsets(Target[0].Range), offsets(Test, "a"));
}

TEST(MacroRecords, DisagreementServesNothing) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Two records of one expansion name different entities for a token that
  // the body splices, so the AST resolves it (plain! is the control).
  // Nothing is served there: no guess from the AST.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int target = 1; struct widget {}; }
using lib::target;
__macro both(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::widget);
  (void)mx::__refers_to(ts[0], @@lib::target);
  return @@{ \(ts[0]) };
}
__macro plain(token_sequence ts) { return @@{ \(ts[0]) }; }
int k = both!($both[[tar$bothp^get]]);
int p = plain!(tar$plainp^get);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  auto Loc = sourceLocationInMainFile(SM, Test.point("bothp"));
  ASSERT_TRUE(static_cast<bool>(Loc));
  EXPECT_TRUE(AST.getMacroRecordTable().referencesDisagree(*Loc, SM));

  // Without a record the AST resolves the token.
  auto Control =
      getHover(AST, Test.point("plainp"), format::getLLVMStyle(), nullptr);
  ASSERT_TRUE(Control);
  EXPECT_EQ(Control->Name, "target");
  EXPECT_FALSE(locateSymbolAt(AST, Test.point("plainp"), nullptr).empty());
  EXPECT_FALSE(findDocumentHighlights(AST, Test.point("plainp")).empty());
  EXPECT_FALSE(
      findReferences(AST, Test.point("plainp"), 0, nullptr).References.empty());

  auto HI = getHover(AST, Test.point("bothp"), format::getLLVMStyle(), nullptr);
  EXPECT_FALSE(HI) << HI->Name;
  // At the token and right after it.
  for (Position P : {Test.point("bothp"), Test.range("both").end}) {
    SCOPED_TRACE(llvm::to_string(P));
    EXPECT_THAT(locateSymbolAt(AST, P, nullptr), IsEmpty());
    EXPECT_THAT(findDocumentHighlights(AST, P), IsEmpty());
    EXPECT_THAT(findReferences(AST, P, 0, nullptr).References, IsEmpty());
  }
  // No colour from the records (the first names a class): the token keeps
  // its AST kind.
  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto Token = llvm::find_if(Tokens, [&](const HighlightingToken &T) {
    return T.R == Test.range("both");
  });
  ASSERT_NE(Token, Tokens.end());
  EXPECT_EQ(Token->Kind, HighlightingKind::Variable);
}

TEST(MacroRecords, DisagreementAtQuoteToken) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The records name different entities for a token of a quote in the macro
  // body. Go-to-definition gives nothing there, ahead of the quote-token
  // answer that the same token gives without records (one! is the control).
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int $tdecl[[target]] = 1; struct widget {}; }
using lib::target;
__macro both2(token_sequence ts) {
  auto q = @@{ tar$both2^get };
  (void)mx::__refers_to(q[0], @@lib::widget);
  (void)mx::__refers_to(q[0], @@lib::target);
  return q;
}
__macro one(token_sequence ts) { auto q = @@{ tar$one^get }; return q; }
int k = both2!(x);
int m = one!(x);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  auto Both = sourceLocationInMainFile(SM, Test.point("both2"));
  ASSERT_TRUE(static_cast<bool>(Both));
  EXPECT_TRUE(AST.getMacroRecordTable().referencesDisagree(*Both, SM));
  EXPECT_TRUE(AST.getQuoteTokenTable().contains(*Both, SM));

  auto Control = locateSymbolAt(AST, Test.point("one"), nullptr);
  ASSERT_EQ(Control.size(), 1u);
  EXPECT_EQ(Control[0].Name, "target");
  EXPECT_EQ(Control[0].PreferredDeclaration.range, Test.range("tdecl"));

  EXPECT_THAT(locateSymbolAt(AST, Test.point("both2"), nullptr), IsEmpty());
}

TEST(MacroRecords, UnnamedEntity) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // An unnamed parameter is an entity without a name (entity='' in the
  // remark). The reference is served as any other: the declaration has a
  // location where the name would be.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
void f(int$param^);
__macro param(token_sequence ts) {
  (void)mx::__refers_to(ts[0], std::meta::parameters_of(@@f)[0]);
  return @@{ 0 };
}
int a = param!($rec[[p$recp^p]]);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const SourceManager &SM = AST.getSourceManager();
  auto Loc = sourceLocationInMainFile(SM, Test.point("recp"));
  ASSERT_TRUE(static_cast<bool>(Loc));
  auto Ref = AST.getMacroRecordTable().entity(*Loc, SM);
  ASSERT_TRUE(Ref);
  EXPECT_EQ(Ref->Entity->getName(), "");

  auto HI = getHover(AST, Test.point("recp"), format::getLLVMStyle(), nullptr);
  ASSERT_TRUE(HI);
  EXPECT_EQ(HI->Kind, index::SymbolKind::Parameter);
  EXPECT_EQ(HI->Name, "(anonymous)");
  EXPECT_EQ(HI->SymRange, Test.range("rec"));

  auto Symbols = locateSymbolAt(AST, Test.point("recp"), nullptr);
  ASSERT_EQ(Symbols.size(), 1u);
  EXPECT_EQ(Symbols[0].PreferredDeclaration.range.start, Test.point("param"));

  EXPECT_THAT(findDocumentHighlights(AST, Test.point("recp")),
              ElementsAre(Field(&DocumentHighlight::range, Test.range("rec"))));
  EXPECT_THAT(findReferences(AST, Test.point("recp"), 0, nullptr).References,
              IsEmpty());

  auto Tokens =
      getSemanticHighlightings(AST, /*IncludeInactiveRegionTokens=*/true);
  auto Token = llvm::find_if(Tokens, [&](const HighlightingToken &T) {
    return T.R == Test.range("rec");
  });
  ASSERT_NE(Token, Tokens.end());
  EXPECT_EQ(Token->Kind, HighlightingKind::Parameter);
}

TEST(MacroRecords, ImplicitModuleRecordsIgnored) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The module is built while the main file is parsed. That build reports
  // through the same StoreDiags, with its own SourceManager.
  TestTU TU = TestTU::withCode(R"cpp(
#include "modular.h"
int use = ok!(w);
)cpp");
  useRealLibcxx(TU);
  TU.ExtraArgs.push_back("-fmodule-map-file=" + testPath("m.modulemap"));
  TU.ExtraArgs.push_back("-fmodules");
  TU.ExtraArgs.push_back("-fimplicit-modules");
  // libc++'s own module map would make <__meta/token_locations.h> a module
  // import; keep it textual.
  TU.ExtraArgs.push_back("-fno-implicit-module-maps");
  TU.AdditionalFiles["modular.h"] = withReflectionOperator(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro ok(token_sequence ts) {
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  return @@{ 1 };
}
inline int in_module = ok!(m);
)cpp");
  TU.AdditionalFiles["m.modulemap"] = R"modulemap(
    module M {
      header "modular.h"
    }
)modulemap";
  // No preamble: a preamble would build the module itself (its remarks go to
  // the preamble's StoreDiags), and a main-file parse after a preamble turns
  // the predefined macros off, so a module it builds cannot include libc++.
  MockFS FS;
  ParseInputs Inputs = TU.inputs(FS);
  StoreDiags Diags;
  std::unique_ptr<CompilerInvocation> CI =
      buildCompilerInvocation(Inputs, Diags);
  ASSERT_TRUE(CI);
  llvm::SmallString<128> ModuleCache;
  ASSERT_FALSE(
      llvm::sys::fs::createUniqueDirectory("module-cache", ModuleCache));
  llvm::scope_exit DeleteModuleCache(
      [&] { llvm::sys::fs::remove_directories(ModuleCache); });
  CI->getHeaderSearchOpts().ModuleCachePath = ModuleCache.str().str();
  std::optional<ParsedAST> AST =
      ParsedAST::build(testPath(TU.Filename), Inputs, std::move(CI),
                       Diags.take(), /*Preamble=*/nullptr);
  ASSERT_TRUE(AST);
  // The module's build reports its role and invocation here too (before the
  // SourceManager check, its role was recorded). Only the main file's remain;
  // its invocation expanded, so the module was imported.
  EXPECT_EQ(AST->getMacroRoleTable().Records.size(), 1u);
  EXPECT_EQ(AST->getMacroRecordTable().invocations().size(), 1u);
}

TEST(MacroRecords, OutOfRangeRecordsDropped) {
  // A record carries only the values the transport defines: a status above
  // 3, or a truncated or rename flag above 1, is no record at all (no record
  // leaves the invocation or the token unproven).
  TestTU TU = TestTU::withCode("int target;");
  ParsedAST AST = TU.build();
  SourceManager &SM = AST.getSourceManager();
  const NamedDecl &Target = findDecl(AST, "target");
  std::vector<MacroRecordRemark> Records;
  StoreDiags Store;
  Store.setMacroRecordCollector(&Records);
  DiagnosticOptions Opts;
  DiagnosticsEngine Engine(DiagnosticIDs::create(), Opts, &Store,
                           /*ShouldOwnClient=*/false);
  Engine.setSourceManager(&SM);
  ASSERT_FALSE(Engine.setSeverityForGroup(diag::Flavor::Remark, "macro-record",
                                          diag::Severity::Remark));
  SourceLocation Begin = SM.getLocForStartOfFile(SM.getMainFileID());
  CharSourceRange Extent =
      CharSourceRange::getCharRange(Begin, Begin.getLocWithOffset(3));
  auto Invocation = [&](unsigned Status, unsigned Truncated) {
    Engine.Report(Begin, diag::remark_macro_invocation)
        << Status << 1u << Truncated << Extent;
  };
  auto Reference = [&](unsigned Rename) {
    Engine.Report(Begin, diag::remark_macro_reference)
        << &Target << Rename << 1u << Extent;
  };
  Invocation(3, 1);
  Invocation(4, 0);
  Invocation(0, 2);
  Reference(1);
  Reference(2);
  ASSERT_EQ(Records.size(), 2u);
  EXPECT_EQ(Records[0].K, MacroRecordRemark::Kind::Invocation);
  EXPECT_EQ(Records[0].Status, 3u);
  EXPECT_TRUE(Records[0].Truncated);
  EXPECT_EQ(Records[1].K, MacroRecordRemark::Kind::Reference);
  EXPECT_TRUE(Records[1].RenameThrough);
}

TEST(MacroRecords, SwallowedRemarkTakesItsNotes) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A role recorded in a template instantiation must not hand the
  // instantiation context to the warning before it.
  TestTU TU = TestTU::withCode(withReflectionOperator(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro roled(token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  return @@{ 1 };
}
#warning first
template <class T> int f() { return roled!(t); }
int x = f<int>();
)cpp"));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const Diag *Warning = findDiag(AST, "first");
  ASSERT_NE(Warning, nullptr);
  EXPECT_THAT(Warning->Notes, Not(Contains(Field(&Note::Message,
                                                 StartsWith("in instantiation "
                                                            "of")))));
}

TEST(MacroRecords, ReplayedRoleTakesItsNotes) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A role recorded while template arguments are deduced is replayed when
  // the specialization is used, followed by the deduction context it was
  // recorded in. Those notes belong to the swallowed remark, as
  // DiagnosticsEngine drops them after the remark when it is ignored.
  // (n is not constant at the definition, so the invocation is deferred.)
  TestTU TU = TestTU::withCode(withReflectionOperator(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n))
    (void)mx::__role(ts[0], mx::__semantic_token_kind::type);
  return @@{ 1 };
}
template <int N, class = decltype(dep!(N, tok))> int d(int) { return 0; }
#warning first
int e = d<1>(0);
)cpp"));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const Diag *Warning = findDiag(AST, "first");
  ASSERT_NE(Warning, nullptr);
  EXPECT_THAT(Warning->Notes, IsEmpty());
}

TEST(MacroRecords, RecordKeepsFollowingNote) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The outer macro's "in expansion of" note comes after the inner
  // invocation's record. Without -Rmacro-record the record is not reported
  // at all, so the note stays with the error; so it does in clangd.
  TestTU TU = TestTU::withCode(withReflectionOperator(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro wrap(token_sequence ts) { return @@{ \(ts) + 1 }; }
__macro inner(token_sequence ts) { (void)mx::__error(ts[0], "located"); return @@{ 0 }; }
int w = wrap!(inner!(x)); // error-ok
)cpp"));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  const Diag *Error = findDiag(AST, "located");
  ASSERT_NE(Error, nullptr);
  EXPECT_THAT(Error->Notes,
              Contains(Field(&Note::Message,
                             "in expansion of expression macro 'wrap'")));
}

TEST(MacroRecords, DeducedInvocationHasNoRecord) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // An invocation evaluated during template argument deduction records
  // nothing. Replayed at the use, its record would come with the deduction
  // context as notes, which had no diagnostic to belong to here. The deferred
  // record of the definition remains, so the invocation stays unproven.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro dep(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  if (is_constant_expression(n) && extract<int>(constant_of(n)) == 2)
    (void)mx::__error(ts[0], "two refused");
  return @@{ 1 };
}
template <int N, class = decltype($dep[[dep!(N, tok2)]])> int d(int) { return 0; }
template <int N> long d(long) { return 0; }
int e = d<1>(0);
long f = d<2>(0);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  EXPECT_THAT(AST.getDiagnostics(), IsEmpty());
  const MacroRecordTable::Invocation *Dep =
      AST.getMacroRecordTable().invocationAt(offsets(Test, "dep").first);
  ASSERT_NE(Dep, nullptr);
  EXPECT_EQ(offsets(Dep->Range), offsets(Test, "dep"));
  EXPECT_THAT(Dep->Statuses, ElementsAre(3u));
}

// A located note belongs to the located error or warning that its macro body
// reported before it. One without such a diagnostic (a lone note) is shown on
// its own, never as a note of another diagnostic. (The invocation of plain!
// leaves its record as the last diagnostic, so the note is reported.)
TEST(MacroRecords, LoneLocatedNoteStandsAlone) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro plain(token_sequence ts) { return @@{ 0 }; }
__macro lone(token_sequence ts) {
  (void)mx::__note(ts[0], "a note");
  return @@{ 0 };
}
int a = plain!(x);
int b = lone!($tok[[t]]);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  ASSERT_EQ(AST.getDiagnostics().size(), 1u);
  const Diag &Note = AST.getDiagnostics().front();
  EXPECT_EQ(Note.Message, "a note");
  EXPECT_EQ(Note.Severity, DiagnosticsEngine::Note);
  EXPECT_EQ(Note.Range, Test.range("tok"));
  EXPECT_THAT(Note.Notes, IsEmpty());
}

TEST(MacroRecords, LoneDeclarationNoteStandsAlone) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The same for a note at a declaration (mx::__note(info, message)).
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int $decl[[target]] = 1; }
__macro plain(token_sequence ts) { return @@{ 0 }; }
__macro lone(token_sequence ts) {
  (void)mx::__note(@@lib::target, "declared here");
  return @@{ 0 };
}
int a = plain!(x);
int b = lone!(t);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  ASSERT_EQ(AST.getDiagnostics().size(), 1u);
  const Diag &Note = AST.getDiagnostics().front();
  EXPECT_EQ(Note.Message, "declared here");
  EXPECT_EQ(Note.Severity, DiagnosticsEngine::Note);
  EXPECT_EQ(Note.Range, Test.range("decl"));
  EXPECT_THAT(Note.Notes, IsEmpty());
}

TEST(MacroRecords, LoneNoteAfterUnrelatedDiagnostic) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A lone note after an unrelated diagnostic is not that diagnostic's note;
  // neither is the note of a located warning that is disabled. A note after
  // its own located error stays with it.
  Annotations Test(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro lone(token_sequence ts) {
  (void)mx::__note(ts[0], "a note");
  return @@{ 0 };
}
__macro warned(token_sequence ts) {
  (void)mx::__warning(ts[0], "disabled warning");
  (void)mx::__note(ts[0], "its note");
  return @@{ 0 };
}
__macro owned(token_sequence ts) {
  (void)mx::__error(ts[0], "located error");
  (void)mx::__note(ts[0], "the error's note");
  return @@{ 0 };
}
using separator = int; // the checks of the body above come before the warning
#warning first
int b = lone!($lone[[t]]);
#warning second
int c = warned!($warned[[w]]);
int d = owned!(e); // error-ok
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Test.code()));
  useRealLibcxx(TU);
  TU.ExtraArgs.push_back("-Wno-macro-located-diagnostics");
  ParsedAST AST = TU.build();
  for (llvm::StringRef Warning : {"first", "second"}) {
    SCOPED_TRACE(Warning);
    const Diag *D = findDiag(AST, Warning);
    ASSERT_NE(D, nullptr);
    EXPECT_THAT(D->Notes, IsEmpty());
  }
  const Diag *Lone = findDiag(AST, "a note");
  ASSERT_NE(Lone, nullptr);
  EXPECT_EQ(Lone->Severity, DiagnosticsEngine::Note);
  EXPECT_EQ(Lone->Range, Test.range("lone"));
  const Diag *Kept = findDiag(AST, "its note");
  ASSERT_NE(Kept, nullptr);
  EXPECT_EQ(Kept->Severity, DiagnosticsEngine::Note);
  EXPECT_EQ(Kept->Range, Test.range("warned"));
  EXPECT_EQ(findDiag(AST, "disabled warning"), nullptr);
  const Diag *Error = findDiag(AST, "located error");
  ASSERT_NE(Error, nullptr);
  EXPECT_THAT(Error->Notes,
              ElementsAre(Field(&Note::Message, "the error's note")));
}

TEST(MacroRecords, HeaderLoneNoteKeepsIncludedError) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A located note shown on its own is never an error: from a header it does
  // not take the #include line, which belongs to the header's first error.
  // (The note of a hidden warning has no located diagnostic to follow.)
  Annotations Main(R"cpp(#include $inc[["hdr.h"]]
int main() { return 0; } // error-ok
)cpp");
  llvm::StringRef Header = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro warned(token_sequence ts) {
  (void)mx::__warning(ts[0], "hidden warning");
  (void)mx::__note(ts[0], "warning's note");
  return @@{ 0 };
}
inline int b = warned!(w);
inline int c = undeclared_name;
)cpp";
  TestTU TU = TestTU::withCode(Main.code());
  useRealLibcxx(TU);
  TU.ExtraArgs.push_back("-Wno-macro-located-diagnostics");
  TU.AdditionalFiles["hdr.h"] = withReflectionOperator(Header);
  ParsedAST AST = TU.build();
  const Diag *Error = findDiag(
      AST, "in included file: use of undeclared identifier 'undeclared_name'");
  ASSERT_NE(Error, nullptr);
  EXPECT_EQ(Error->Severity, DiagnosticsEngine::Error);
  EXPECT_EQ(Error->Range, Main.range("inc"));
  for (const Diag &D : AST.getDiagnostics())
    EXPECT_EQ(llvm::StringRef(D.Message).find("warning's note"),
              llvm::StringRef::npos)
        << D.Message;
}

TEST(MacroRecords, HeaderLoneNoteIsNotPublished) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A lone note at a declaration in a header is, like a header's warnings,
  // not published: it is not moved to the #include line.
  Annotations Main(R"cpp(
#include <__meta/token_locations.h>
#include "hdr.h"
namespace mx = std::meta::__x;
using std::meta::token_sequence;
__macro plain(token_sequence ts) { return @@{ 0 }; }
__macro lone(token_sequence ts) {
  (void)mx::__note(@@hdr::thing, "declared in header");
  return @@{ 0 };
}
int a = plain!(x);
int b = lone!(t);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Main.code()));
  useRealLibcxx(TU);
  TU.AdditionalFiles["hdr.h"] = "namespace hdr { inline int thing = 0; }\n";
  ParsedAST AST = TU.build();
  EXPECT_THAT(AST.getDiagnostics(), IsEmpty());
}

// The [Begin, End) offsets of the first occurrence of Text in Code.
std::pair<unsigned, unsigned> span(llvm::StringRef Code, llvm::StringRef Text) {
  size_t Begin = Code.find(Text);
  EXPECT_NE(Begin, llvm::StringRef::npos) << Text;
  return {unsigned(Begin), unsigned(Begin + Text.size())};
}

std::vector<std::pair<unsigned, unsigned>> extents(llvm::StringRef Code) {
  SourceManagerForFile Owner("t.cpp", Code);
  const SourceManager &SM = Owner.get();
  LangOptions LangOpts;
  LangOpts.CPlusPlus = true;
  LangOpts.CPlusPlus20 = true;
  return macroInvocationExtents(
      syntax::tokenize(SM.getMainFileID(), SM, LangOpts), SM);
}

TEST(MacroRecords, ExtentsScan) {
  llvm::StringRef Code = "int a = f!(x (y) z); int b = g!<n<1>>(q); return "
                         "!(count); h![k]; m!{ }; t!(open";
  EXPECT_THAT(extents(Code),
              ElementsAre(span(Code, "f!(x (y) z)"), span(Code, "g!<n<1>>(q)"),
                          span(Code, "h![k]"), span(Code, "m!{ }"),
                          span(Code, "t!(open")));

  // The name a #define defines is never a head.
  llvm::StringRef Defines = "#define NEG !(x)\n#define CALL ignore!(target)\n";
  EXPECT_THAT(extents(Defines), ElementsAre(span(Defines, "ignore!(target)")));

  // Nor is the name of any other directive.
  llvm::StringRef Directives = "#if X\n#elif !(A)\n#endif\n  #  error !(x)\n"
                               "#warning !(y)\nint v = w!(z);\n";
  EXPECT_THAT(extents(Directives), ElementsAre(span(Directives, "w!(z)")));

  // An invocation inside another has its own extent.
  llvm::StringRef Nested = "int v = wrap!(inner!(x));";
  EXPECT_THAT(extents(Nested), ElementsAre(span(Nested, "wrap!(inner!(x))"),
                                           span(Nested, "inner!(x)")));
}

} // namespace
} // namespace clangd
} // namespace clang
