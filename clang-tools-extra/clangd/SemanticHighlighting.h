//==-- SemanticHighlighting.h - Generating highlights from the AST-- C++ -*-==//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file supports semantic highlighting: categorizing tokens in the file so
// that the editor can color/style them differently.
// This is particularly valuable for C++: its complex and context-dependent
// grammar is a challenge for simple syntax-highlighting techniques.
//
// Semantic highlightings are calculated for an AST by visiting every AST node
// and classifying nodes that are interesting to highlight (variables/function
// calls etc.).
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_SEMANTICHIGHLIGHTING_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_SEMANTICHIGHLIGHTING_H

#include "Protocol.h"
#include "support/Path.h"
#include "support/Threading.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"
#include <chrono>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

namespace clang {
class NamedDecl;
namespace clangd {
class ParsedAST;
struct ParseInputs;

enum class HighlightingKind {
  Variable = 0,
  LocalVariable,
  Parameter,
  Function,
  Method,
  StaticMethod,
  Field,
  StaticField,
  Class,
  Interface,
  Enum,
  EnumConstant,
  Typedef,
  Type,
  Unknown,
  Namespace,
  TemplateParameter,
  Concept,
  Primitive,
  Macro,
  Modifier,
  Operator,
  Bracket,
  Label,

  // This one is different from the other kinds as it's a line style
  // rather than a token style.
  InactiveCode,

  // Kinds sent by expression macros (role kinds 23-28). They follow
  // InactiveCode so that the legend indices of the older kinds stay stable.
  String,
  Keyword,
  Number,
  Regexp,
  Decorator,
  Event,

  // Doc comment text. It follows Event so that the legend indices of the older
  // kinds stay stable. Only doc comments carry it (always with the
  // Documentation modifier), and so do the pieces of a doc comment around a
  // token that sits inside it, like an intra-doc link or a code snippet.
  Comment,

  LastKind = Comment
};

llvm::raw_ostream &operator<<(llvm::raw_ostream &OS, HighlightingKind K);
std::optional<HighlightingKind>
highlightingKindFromString(llvm::StringRef Name);

enum class HighlightingModifier {
  Declaration,
  Definition,
  Deprecated,
  Deduced,
  Readonly,
  Static,
  Abstract,
  Virtual,
  DependentName,
  DefaultLibrary,
  UsedAsMutableReference,
  UsedAsMutablePointer,
  ConstructorOrDestructor,
  UserDefined,

  FunctionScope,
  ClassScope,
  FileScope,
  GlobalScope,

  // Tokens inside doc comments (the names are the ones rust-analyzer uses).
  // Documentation is on every token of the text of a doc comment, Injected on
  // the tokens of a code snippet in a doc comment and on intra-doc links,
  // IntraDocLink on a name in square brackets that resolved to a declaration.
  Documentation,
  Injected,
  IntraDocLink,

  LastModifier = IntraDocLink
};
static_assert(static_cast<unsigned>(HighlightingModifier::LastModifier) < 32,
              "Increase width of modifiers bitfield!");
llvm::raw_ostream &operator<<(llvm::raw_ostream &OS, HighlightingModifier K);
std::optional<HighlightingModifier>
highlightingModifierFromString(llvm::StringRef Name);

// Contains all information needed for the highlighting a token.
struct HighlightingToken {
  HighlightingKind Kind;
  uint32_t Modifiers = 0;
  Range R;

  HighlightingToken &addModifier(HighlightingModifier M) {
    Modifiers |= 1 << static_cast<unsigned>(M);
    return *this;
  }
};

bool operator==(const HighlightingToken &L, const HighlightingToken &R);
bool operator<(const HighlightingToken &L, const HighlightingToken &R);

/// Runs the analyses of the code in fenced code blocks of doc comments that a
/// request for tokens does not wait for.
///
/// Parsing that code takes about as long as parsing the file, so a request that
/// finds no result for the text of the file at hand hands the analysis to this,
/// and answers with what it knows (the names looked up, and what an earlier
/// analysis found for the same code). The analyses run one at a time, on a
/// thread of their own, once the requests have paused, and only the latest
/// analysis of a file is run. When one has found something new the owner is
/// told, so that it can ask the client to request the tokens again.
class DeferredSnippetAnalyses {
public:
  /// Called when an analysis of \p File found something new. It runs on the
  /// thread of the analyses.
  using ChangedFn = std::function<void(PathRef File)>;

  explicit DeferredSnippetAnalyses(
      ChangedFn Changed,
      std::chrono::milliseconds Pause = std::chrono::milliseconds(300));
  /// Stops the thread: what is not started is dropped.
  ~DeferredSnippetAnalyses();
  DeferredSnippetAnalyses(const DeferredSnippetAnalyses &) = delete;
  DeferredSnippetAnalyses &operator=(const DeferredSnippetAnalyses &) = delete;

  /// Runs \p Analysis later, unless a later call for the same file replaces it
  /// first. \p Analysis returns whether it found something new.
  void defer(PathRef File, std::function<bool()> Analysis);

  /// Drops the analysis of \p File that has not started, and does not tell
  /// about what the one that is running for it finds (the file is closed).
  void forget(PathRef File);

  /// Waits until nothing is waiting or running.
  [[nodiscard]] bool blockUntilIdle(Deadline Timeout);

private:
  void run();

  const ChangedFn Changed;
  const std::chrono::milliseconds Pause;
  std::mutex Mu;
  std::condition_variable CV;
  llvm::StringMap<std::function<bool()>> Pending;
  /// The files in Pending, the one that came first first.
  std::vector<std::string> Order;
  std::chrono::steady_clock::time_point NotBefore;
  bool Busy = false;
  /// The file of the analysis that is running, and whether it was forgotten.
  std::string Running;
  bool RunningForgotten = false;
  bool Stop = false;
  std::thread Worker;
};

// Returns all HighlightingTokens from an AST. Only generates highlights for the
// main AST.
// The names in the code of fenced code blocks in doc comments are looked up in
// the scope of the documented declaration. If \p Inputs, the inputs that \p AST
// was built from, is given, that code is also parsed (as the body of a function
// in a copy of the main file, with the preamble of \p AST) to find out what
// the names refer to. That parse runs in the call, unless \p Deferred is given:
// then it is left to it, and the call uses what is known until it has run.
std::vector<HighlightingToken>
getSemanticHighlightings(ParsedAST &AST, bool IncludeInactiveRegionTokens,
                         const ParseInputs *Inputs = nullptr,
                         DeferredSnippetAnalyses *Deferred = nullptr);

/// The links in doc comments are looked for in the lines of at most this many
/// characters (what follows the comment marker). The search takes time linear
/// in the length of the line, but nobody writes a link in a text of that
/// length, and a request should not wait for a generated or hostile line of
/// 200,000 brackets: in a longer line there are no links.
constexpr size_t MaxDocLinkLineLength = 4096;

/// A link in a doc comment ("[Name]", "[text][Name]") that refers to
/// declarations, the way it is highlighted. Navigating from or to it follows
/// the configuration of the highlighting (CodeInComments and IntraDocLinks).
struct DocCommentLink {
  /// The text of the link, including the brackets.
  Range R;
  /// What the link refers to: the templated declaration for a template.
  std::vector<const NamedDecl *> Decls;
};

/// The link in a doc comment that the position is in or touches, if any.
std::optional<DocCommentLink> findDocCommentLinkAt(ParsedAST &AST,
                                                   Position Pos);

/// All the links in the doc comments of the main file that refer to
/// declarations.
std::vector<DocCommentLink> findDocCommentLinks(ParsedAST &AST);

std::vector<SemanticToken> toSemanticTokens(llvm::ArrayRef<HighlightingToken>,
                                            llvm::StringRef Code);
llvm::StringRef toSemanticTokenType(HighlightingKind Kind);
llvm::StringRef toSemanticTokenModifier(HighlightingModifier Modifier);
std::vector<SemanticTokensEdit> diffTokens(llvm::ArrayRef<SemanticToken> Before,
                                           llvm::ArrayRef<SemanticToken> After);

// Returns ranges of the file that are inside an inactive preprocessor branch.
// The preprocessor directives at the beginning and end of a branch themselves
// are not included.
std::vector<Range> getInactiveRegions(ParsedAST &AST);

} // namespace clangd
} // namespace clang

#endif
