//===--- MacroRecords.h - Expression-macro record table ---------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_TOOLS_EXTRA_CLANGD_MACRORECORDS_H
#define LLVM_CLANG_TOOLS_EXTRA_CLANGD_MACRORECORDS_H

#include "Diagnostics.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Tooling/Syntax/Tokens.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace clang {
class NamedDecl;
class SourceManager;
namespace clangd {

/// The expression-macro records (-Rmacro-record) of the main file, keyed by
/// main-file offsets. A record whose extent is not in the main file never
/// reaches the table: records of a header in the preamble are never
/// re-evaluated, and those of a header parsed with the main file, or of an
/// implicit module build, are dropped.
///
/// An invocation's statuses are those of remark_macro_invocation: 0 expanded,
/// 1 located error and the body returned (its records are delivered), 2 any
/// other failure (no records), 3 deferred to instantiation. An invocation
/// counts as unproven when it is truncated (records were dropped) or has a
/// status 2 or 3: its records may then be incomplete. Truncation is computed
/// before the status is known, so it can sit on a status 2 or 3 record.
class MacroRecordTable {
public:
  struct Extent {
    unsigned Begin, End; // main-file offsets, [Begin, End)
  };
  struct Invocation {
    Extent Range;
    /// One MacroInvocationStatus per expansion, by expansion id.
    llvm::SmallVector<unsigned, 2> Statuses;
    /// The expansion ids, parallel to Statuses (slice 3 groups K4 by them).
    std::vector<unsigned> Expansions;
    bool Truncated = false; // any expansion truncated
  };
  struct Reference {
    Extent Range;
    /// The entity as clangd's features target it: for a template, its
    /// templated declaration; for an implicit instantiation, its pattern.
    const NamedDecl *Entity;
    bool RenameThrough;
    /// The declaration the records name, a template as its templated
    /// declaration (hover shows it: a specialization as itself, as at a C++
    /// use of it); Entity when they name different ones.
    const NamedDecl *Recorded;
  };
  /// What the reference records say at a location.
  struct ReferenceLookup {
    /// The expansions recording the innermost extent name different
    /// entities: the location means nothing that clangd can tell.
    bool Disagree = false;
    /// The reference, when the records of the innermost extent agree.
    std::optional<Reference> Ref;
    /// The innermost extent, when Disagree or Ref.
    Extent Range = {0, 0};
  };

  static MacroRecordTable build(const SourceManager &SM,
                                llvm::ArrayRef<MacroRecordRemark> Remarks);
  /// True when a reference or hover record covers Loc (agreeing or not).
  bool contains(SourceLocation Loc, const SourceManager &SM) const;
  /// The innermost reference at Loc; std::nullopt when none, or when the
  /// expansions recording that extent name different entities.
  std::optional<Reference> entity(SourceLocation Loc,
                                  const SourceManager &SM) const;
  /// True when reference records at Loc disagree on the entity.
  bool referencesDisagree(SourceLocation Loc, const SourceManager &SM) const;
  /// The innermost reference extent covering Loc.
  ReferenceLookup referenceAt(SourceLocation Loc,
                              const SourceManager &SM) const;
  /// The reference at a cursor, tried as SelectionTree::createEach tries it:
  /// the spelled token on its right, then the one on its left (a cursor right
  /// after a token). The first of them that a reference extent covers
  /// decides. With no token touching the cursor, Loc itself.
  ReferenceLookup referenceTouching(SourceLocation Loc,
                                    const syntax::TokenBuffer &TB) const;
  /// Every agreeing reference whose canonical entity is D's canonical decl
  /// (normalised as Reference::Entity is).
  llvm::SmallVector<Reference, 4> refsTo(const NamedDecl *D) const;
  /// Every agreeing reference, by extent.
  std::vector<Reference> references() const;
  /// Hover texts covering Loc, innermost extent first (extents of one length
  /// in the order they were recorded); an extent whose expansions recorded
  /// different texts contributes nothing.
  std::vector<std::string> hoverTexts(SourceLocation Loc,
                                      const SourceManager &SM) const;
  llvm::ArrayRef<Invocation> invocations() const { return Invocations; }
  /// The invocation whose extent begins at HeadOffset (its macro name).
  const Invocation *invocationAt(unsigned HeadOffset) const;
  struct Unproven {
    unsigned Offset;
    std::string Reason;
  };
  /// The identifier tokens spelled Name inside invocation extents (Spelled
  /// is the main file's spelled tokens, scanned by macroInvocationExtents)
  /// that a rename of Name cannot prove, in file order, each with the reason.
  /// The innermost extent decides. A token is proven when an agreeing
  /// reference record covers it, when Proven(its offset) holds, or when its
  /// invocation expanded (status 0, statuses 3 ignored) and kept all its
  /// records. A token covered by disagreeing reference records is never
  /// proven.
  std::vector<Unproven>
  unprovenOccurrences(llvm::StringRef Name,
                      llvm::ArrayRef<syntax::Token> Spelled,
                      const SourceManager &SM,
                      llvm::function_ref<bool(unsigned Offset)> Proven) const;

private:
  /// The reference records of one extent. Entity is the first expansion's
  /// entity; Disagree is set when another expansion names a different
  /// canonical entity. RenameThrough holds only when every record says so.
  /// Recorded is the declaration the records name, or Entity when they name
  /// different ones.
  struct ReferenceGroup {
    Extent Range;
    const NamedDecl *Entity = nullptr;
    const NamedDecl *Recorded = nullptr;
    bool RenameThrough = true;
    bool Disagree = false;
  };
  /// The hover records of one extent: each expansion's texts, in arrival
  /// order, by expansion id. Arrival is when its first record arrived.
  struct HoverGroup {
    Extent Range;
    std::vector<std::pair<uint64_t, std::vector<std::string>>> Texts;
    std::pair<uint64_t, uint64_t> Arrival; // expansion id, sequence
  };

  std::vector<Invocation> Invocations;    // by extent
  std::vector<ReferenceGroup> References; // by extent
  std::vector<HoverGroup> Hovers;         // by extent
};

/// The range of a main-file extent.
Range extentRange(const MacroRecordTable::Extent &E, const SourceManager &SM);

/// [Begin, End) offsets of every `ident ! (`, `ident ! [`, `ident ! {` and
/// `ident ! < ... > (` in Toks, balanced on () [] {} (and <> before the
/// call bracket, counting `>>` as two). The head must be tok::identifier or
/// tok::raw_identifier: keywords (return, co_return, sizeof, ...) are never
/// heads, and neither is a directive's name (`#elif !(A)`, `#error !(x)`)
/// or the identifier right after `# define` (the name being defined:
/// `#define NEG !(x)` has no head). An unbalanced invocation extends to the
/// last token.
std::vector<std::pair<unsigned, unsigned>>
macroInvocationExtents(llvm::ArrayRef<syntax::Token> Toks,
                       const SourceManager &SM);

} // namespace clangd
} // namespace clang

#endif // LLVM_CLANG_TOOLS_EXTRA_CLANGD_MACRORECORDS_H
