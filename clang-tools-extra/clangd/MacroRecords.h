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
/// A link record (K4) is kept only when both of its ends lie in the extent
/// of the invocation record of its expansion (a definition from a quote in
/// the macro's own body, or an invocation written in a #define body, gives
/// none). Its use agrees when every delivered expansion (status 0 or 1) of
/// that invocation links it to one and the same definition: two definitions
/// in one expansion, different ones in two, or a link that one delivered
/// expansion records and another does not, disagree. The groups are the
/// connected components of the use-definition graph of the kept links; one
/// disagreeing use makes its whole group disagree. A group with a member in
/// the extent of a truncated invocation is truncated: a link that the
/// invocation dropped may have joined other tokens to it. It is served as any
/// other group, but proves nothing to a rename.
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
    /// The expansion ids, parallel to Statuses (links find their invocation
    /// by them).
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

  /// A link record (K4): the token Use is a use of the DSL-local name that
  /// the token Def defines.
  struct Link {
    Extent Use;
    Extent Def;
  };
  /// Every agreeing link (deduplicated across expansions), by Use.Begin.
  llvm::ArrayRef<Link> links() const { return Links; }
  /// The definition of the agreeing link whose use covers Loc (half-open
  /// [B, E), as referenceAt). std::nullopt at a token that is only a
  /// definition, at an unlinked token, and in a disagreeing group.
  std::optional<Extent> link(SourceLocation Loc, const SourceManager &SM) const;
  /// Every member (definitions and uses) of the agreeing group covering Loc,
  /// in file order; empty when none, or when the group disagrees.
  llvm::SmallVector<Extent, 4> linkGroup(SourceLocation Loc,
                                         const SourceManager &SM) const;
  /// True when Loc covers a member of a group that has a disagreeing use.
  bool linksDisagree(SourceLocation Loc, const SourceManager &SM) const;
  /// True when Loc covers the definition of an agreeing link.
  bool isLinkDefinition(SourceLocation Loc, const SourceManager &SM) const;
  /// The member (a definition or a use, agreeing or not) covering Loc.
  std::optional<Extent> linkMember(SourceLocation Loc,
                                   const SourceManager &SM) const;
  /// True when Loc covers a member of a truncated group (agreeing or not).
  bool linksTruncated(SourceLocation Loc, const SourceManager &SM) const;
  /// The extent of the invocation that recorded the links of the group
  /// covering Loc (agreeing or not): of the invocations whose expansions
  /// recorded them, the outermost, which holds the others when nested
  /// invocations link one group.
  std::optional<Extent> linkInvocation(SourceLocation Loc,
                                       const SourceManager &SM) const;
  /// Every agreeing group that has a root (its definition that is no use; a
  /// cycle has none): the root, and the group's members in file order. In
  /// the order links() first names each root as a definition.
  std::vector<std::pair<Extent, llvm::ArrayRef<Extent>>> linkRoots() const;
  /// The cursor variants of the five members above. They try the spelled
  /// token on the cursor's right, then the one on its left, as
  /// referenceTouching does; the first token a member (agreeing or not)
  /// covers decides. With no token touching the cursor, Loc itself.
  std::optional<Extent> link(SourceLocation Loc,
                             const syntax::TokenBuffer &TB) const;
  llvm::SmallVector<Extent, 4> linkGroup(SourceLocation Loc,
                                         const syntax::TokenBuffer &TB) const;
  bool linksDisagree(SourceLocation Loc, const syntax::TokenBuffer &TB) const;
  bool isLinkDefinition(SourceLocation Loc,
                        const syntax::TokenBuffer &TB) const;
  std::optional<Extent> linkMember(SourceLocation Loc,
                                   const syntax::TokenBuffer &TB) const;
  struct Unproven {
    unsigned Offset;
    std::string Reason;
  };
  /// The tokens spelled Name inside invocation extents (Spelled is the main
  /// file's spelled tokens, scanned by macroInvocationExtents) that a rename
  /// of Name cannot prove, in file order, each with the reason. Name is
  /// spelled like an identifier; the tokens are identifiers, or keywords (a
  /// DSL-local name can be spelled like one). The innermost extent decides. A
  /// token is proven when an agreeing reference record covers it, when a
  /// member of an agreeing group that is not truncated covers it (the group's
  /// rename decides it), when Proven(its offset) holds, or when its
  /// invocation expanded (status 0, statuses 3 ignored) and kept all its
  /// records. A token covered by disagreeing reference records is never
  /// proven; disagreeing links prove nothing. A member of a truncated group
  /// that nothing else proves is refused as truncated even when its
  /// innermost invocation kept all its records: the truncated invocation can
  /// be an outer one.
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

  /// A token of the link records: a use, a definition, or both (a chain).
  /// Def is the definition a use agrees on, in an agreeing group only.
  struct LinkMember {
    Extent Range;
    unsigned Group;
    std::optional<Extent> Def;
    bool IsDefinition = false;
  };
  /// A connected component of the use-definition graph of the kept links.
  /// It disagrees as a whole when one of its uses does. Invocation is the
  /// outermost extent of the invocations that recorded its links.
  struct LinkGroup {
    llvm::SmallVector<Extent, 4> Members; // in file order
    Extent Invocation = {0, 0};
    bool Disagree = false;
    bool Truncated = false;
  };
  /// A link record with both ends in the main file.
  struct LinkRecord {
    Extent Use;
    Extent Def;
    unsigned Expansion;
  };
  /// Builds Links, LinkMembers, LinkGroups and LinkRoots from the link
  /// records, once Invocations is built.
  void buildLinks(llvm::ArrayRef<LinkRecord> Records);
  /// The member at Loc (the innermost one), or null.
  const LinkMember *linkMemberAt(SourceLocation Loc,
                                 const SourceManager &SM) const;
  /// The member covering a main-file offset (the innermost one), or null.
  const LinkMember *linkMemberAtOffset(unsigned Offset) const;
  /// The location the cursor variants ask about (see link(Loc, TB)); an
  /// invalid location when tokens touch the cursor and no member covers any.
  SourceLocation linkTouching(SourceLocation Loc,
                              const syntax::TokenBuffer &TB) const;

  std::vector<Invocation> Invocations;    // by extent
  std::vector<ReferenceGroup> References; // by extent
  std::vector<HoverGroup> Hovers;         // by extent
  std::vector<Link> Links;                // agreeing, by Use.Begin
  std::vector<LinkMember> LinkMembers;    // by extent
  std::vector<LinkGroup> LinkGroups;
  /// The roots of linkRoots(), each with its group's index.
  std::vector<std::pair<Extent, unsigned>> LinkRoots;
  /// True when no two members overlap (each is one token), so that the member
  /// covering an offset can be found by binary search.
  bool LinkMembersDisjoint = true;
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
