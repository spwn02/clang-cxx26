//===--- MacroRecords.cpp - Expression-macro record table -----------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "MacroRecords.h"
#include "SourceCode.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Metafunction.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TokenKinds.h"
#include "llvm/ADT/STLExtras.h"
#include <map>
#include <numeric>
#include <set>

namespace clang::clangd {
namespace {

using Extent = MacroRecordTable::Extent;

/// The main-file offsets of a record's extent; std::nullopt when it is not a
/// character range within the main file.
std::optional<Extent> mainFileExtent(const CharSourceRange &R,
                                     const SourceManager &SM) {
  if (!R.isCharRange() || !R.getBegin().isFileID() || !R.getEnd().isFileID())
    return std::nullopt;
  auto [BeginFID, Begin] = SM.getDecomposedLoc(R.getBegin());
  auto [EndFID, End] = SM.getDecomposedLoc(R.getEnd());
  if (BeginFID != SM.getMainFileID() || EndFID != BeginFID || End < Begin)
    return std::nullopt;
  return Extent{Begin, End};
}

/// The main-file offset of Loc; std::nullopt outside the main file.
std::optional<unsigned> mainFileOffset(SourceLocation Loc,
                                       const SourceManager &SM) {
  if (Loc.isInvalid())
    return std::nullopt;
  auto [FID, Offset] = SM.getDecomposedLoc(SM.getFileLoc(Loc));
  if (FID != SM.getMainFileID())
    return std::nullopt;
  return Offset;
}

/// A template's templated declaration, which clangd's features (hover's
/// template parameters among them) take for the template; every other
/// declaration stays itself.
const NamedDecl *templatedEntity(const NamedDecl *D) {
  if (const auto *TD = dyn_cast<TemplateDecl>(D))
    if (const NamedDecl *Templated = TD->getTemplatedDecl())
      return Templated;
  return D;
}

/// The declaration that clangd's features take for an entity, as FindTarget
/// (with its TemplatePattern relation) and the index report it: a template's
/// templated declaration, and an implicit instantiation's pattern. An
/// explicit specialization stays itself.
const NamedDecl *normalizedEntity(const NamedDecl *D) {
  D = templatedEntity(D);
  if (const auto *RD = dyn_cast<CXXRecordDecl>(D)) {
    if (const CXXRecordDecl *Pattern = RD->getTemplateInstantiationPattern())
      return Pattern;
    // A specialization that was never instantiated has no pattern yet: its
    // primary template's, as FindTarget falls back to.
    if (RD->getTemplateSpecializationKind() == TSK_Undeclared)
      if (const auto *Spec = dyn_cast<ClassTemplateSpecializationDecl>(RD))
        return Spec->getSpecializedTemplate()->getTemplatedDecl();
  } else if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (const FunctionDecl *Pattern = FD->getTemplateInstantiationPattern())
      return Pattern;
  } else if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (const VarDecl *Pattern = VD->getTemplateInstantiationPattern())
      return Pattern;
  }
  return D;
}

bool covers(const Extent &E, unsigned Offset) {
  return E.Begin <= Offset && Offset < E.End;
}

/// The group with the shortest extent that covers Offset, or null.
template <class Group>
const Group *innermost(const std::vector<Group> &Groups, unsigned Offset) {
  const Group *Best = nullptr;
  for (const Group &G : Groups)
    if (covers(G.Range, Offset) &&
        (!Best ||
         G.Range.End - G.Range.Begin < Best->Range.End - Best->Range.Begin))
      Best = &G;
  return Best;
}

/// The group with the shortest extent that covers Loc, or null.
template <class Group>
const Group *innermost(const std::vector<Group> &Groups, SourceLocation Loc,
                       const SourceManager &SM) {
  std::optional<unsigned> Offset = mainFileOffset(Loc, SM);
  if (!Offset)
    return nullptr;
  return innermost(Groups, *Offset);
}

bool isOpenBracket(tok::TokenKind K) {
  return K == tok::l_paren || K == tok::l_square || K == tok::l_brace;
}

bool isCloseBracket(tok::TokenKind K) {
  return K == tok::r_paren || K == tok::r_square || K == tok::r_brace;
}

} // namespace

MacroRecordTable
MacroRecordTable::build(const SourceManager &SM,
                        llvm::ArrayRef<MacroRecordRemark> Remarks) {
  // The main file's records by extent, in arrival order.
  using ByExtent = std::map<std::pair<unsigned, unsigned>,
                            std::vector<const MacroRecordRemark *>>;
  ByExtent Invocations, References, Hovers;
  std::vector<LinkRecord> LinkRecords;
  for (const MacroRecordRemark &R : Remarks) {
    std::optional<Extent> E = mainFileExtent(R.Extent, SM);
    if (!E)
      continue;
    std::pair<unsigned, unsigned> Key{E->Begin, E->End};
    switch (R.K) {
    case MacroRecordRemark::Kind::Invocation:
      Invocations[Key].push_back(&R);
      break;
    case MacroRecordRemark::Kind::Reference:
      References[Key].push_back(&R);
      break;
    case MacroRecordRemark::Kind::Hover:
      Hovers[Key].push_back(&R);
      break;
    case MacroRecordRemark::Kind::Link:
      if (std::optional<Extent> Def = mainFileExtent(R.DefExtent, SM))
        LinkRecords.push_back({*E, *Def, static_cast<unsigned>(R.Expansion)});
      break;
    }
  }

  MacroRecordTable Table;
  for (auto &[Key, Records] : Invocations) {
    llvm::stable_sort(Records, [](const MacroRecordRemark *A,
                                  const MacroRecordRemark *B) {
      return A->Expansion < B->Expansion;
    });
    Invocation &I = Table.Invocations.emplace_back();
    I.Range = {Key.first, Key.second};
    for (const MacroRecordRemark *R : Records) {
      I.Statuses.push_back(R->Status);
      I.Expansions.push_back(static_cast<unsigned>(R->Expansion));
      I.Truncated |= R->Truncated;
    }
  }
  for (const auto &[Key, Records] : References) {
    ReferenceGroup &G = Table.References.emplace_back();
    G.Range = {Key.first, Key.second};
    for (const MacroRecordRemark *R : Records) {
      const NamedDecl *Entity = normalizedEntity(R->Entity);
      const NamedDecl *Recorded = templatedEntity(R->Entity);
      if (!G.Entity) {
        G.Entity = Entity;
        G.Recorded = Recorded;
      } else if (G.Entity->getCanonicalDecl() != Entity->getCanonicalDecl()) {
        G.Disagree = true;
      } else if (G.Recorded->getCanonicalDecl() !=
                 Recorded->getCanonicalDecl()) {
        G.Recorded = G.Entity;
      }
      G.RenameThrough &= R->RenameThrough;
    }
  }
  for (const auto &[Key, Records] : Hovers) {
    HoverGroup &G = Table.Hovers.emplace_back();
    G.Range = {Key.first, Key.second};
    G.Arrival = {Records.front()->Expansion, Records.front()->Sequence};
    for (const MacroRecordRemark *R : Records) {
      auto It = llvm::find_if(
          G.Texts, [&](const auto &E) { return E.first == R->Expansion; });
      if (It == G.Texts.end())
        G.Texts.push_back({R->Expansion, {R->Text}});
      else
        It->second.push_back(R->Text);
    }
  }
  Table.buildLinks(LinkRecords);
  return Table;
}

void MacroRecordTable::buildLinks(llvm::ArrayRef<LinkRecord> Records) {
  using Key = std::pair<unsigned, unsigned>;
  auto KeyOf = [](const Extent &E) { return Key{E.Begin, E.End}; };
  auto Contains = [](const Extent &Outer, const Extent &Inner) {
    return Outer.Begin <= Inner.Begin && Inner.End <= Outer.End;
  };
  auto Delivered = [](unsigned Status) {
    return Status == MIS_Expanded || Status == MIS_LocatedError;
  };
  // The invocation and the status of each expansion.
  std::map<unsigned, std::pair<const Invocation *, unsigned>> ByExpansion;
  for (const Invocation &I : Invocations)
    for (auto [Expansion, Status] : llvm::zip(I.Expansions, I.Statuses))
      ByExpansion[Expansion] = {&I, Status};

  // Keep: both ends inside the extent of the invocation of the link's
  // expansion. Per use, the definitions each expansion recorded (identical
  // records count once) and the invocations that link it.
  std::map<Key, std::map<unsigned, std::set<Key>>> DefsByUse;
  std::map<Key, std::set<const Invocation *>> InvocationsByUse;
  struct Edge {
    Key Use, Def;
    const Invocation *Recorder; // the invocation of the link's expansion
  };
  std::vector<Edge> Edges;
  for (const LinkRecord &L : Records) {
    auto It = ByExpansion.find(L.Expansion);
    if (It == ByExpansion.end())
      continue;
    const Invocation &I = *It->second.first;
    if (!Delivered(It->second.second) || !Contains(I.Range, L.Use) ||
        !Contains(I.Range, L.Def) || KeyOf(L.Use) == KeyOf(L.Def))
      continue;
    DefsByUse[KeyOf(L.Use)][L.Expansion].insert(KeyOf(L.Def));
    InvocationsByUse[KeyOf(L.Use)].insert(&I);
    Edges.push_back({KeyOf(L.Use), KeyOf(L.Def), &I});
  }

  // Agreement: every delivered expansion of each invocation that links the
  // use records exactly one definition for it, and all are the same.
  std::map<Key, std::optional<Key>> DefOfUse; // std::nullopt: disagrees
  for (const auto &Entry : DefsByUse) {
    const Key &Use = Entry.first;
    const std::map<unsigned, std::set<Key>> &PerExpansion = Entry.second;
    std::optional<Key> Def;
    bool Agree = true;
    for (const Invocation *I : InvocationsByUse[Use]) {
      for (auto [Expansion, Status] : llvm::zip(I->Expansions, I->Statuses)) {
        if (!Delivered(Status))
          continue;
        auto It = PerExpansion.find(Expansion);
        if (It == PerExpansion.end() || It->second.size() != 1 ||
            (Def && *Def != *It->second.begin())) {
          Agree = false;
          break;
        }
        Def = *It->second.begin();
      }
      if (!Agree)
        break;
    }
    DefOfUse[Use] = Agree ? Def : std::nullopt;
  }

  // Groups: the connected components of the use-definition graph.
  std::map<Key, unsigned> Node; // by extent, so in file order
  for (const Edge &E : Edges) {
    Node.try_emplace(E.Use, 0);
    Node.try_emplace(E.Def, 0);
  }
  unsigned NodeCount = 0;
  for (auto &[K, Index] : Node)
    Index = NodeCount++;
  std::vector<unsigned> Parent(NodeCount);
  std::iota(Parent.begin(), Parent.end(), 0u);
  auto Find = [&](unsigned X) {
    while (Parent[X] != X)
      X = Parent[X] = Parent[Parent[X]];
    return X;
  };
  std::set<Key> Definitions;
  for (const Edge &E : Edges) {
    Parent[Find(Node[E.Use])] = Find(Node[E.Def]);
    Definitions.insert(E.Def);
  }
  std::vector<int> GroupOfRoot(NodeCount, -1);
  for (const auto &[K, Index] : Node) {
    int &Group = GroupOfRoot[Find(Index)];
    if (Group < 0) {
      Group = LinkGroups.size();
      LinkGroups.emplace_back();
    }
    LinkGroups[Group].Members.push_back({K.first, K.second});
    LinkMember &M = LinkMembers.emplace_back();
    M.Range = {K.first, K.second};
    M.Group = Group;
    M.IsDefinition = Definitions.count(K);
  }
  for (const auto &[Use, Def] : DefOfUse)
    if (!Def)
      LinkGroups[GroupOfRoot[Find(Node[Use])]].Disagree = true;
  // A group's invocation: the outermost one that recorded a link of it. The
  // invocations recording one group all hold one of its members, so they
  // nest, and the outermost holds them all.
  for (const Edge &E : Edges) {
    LinkGroup &G = LinkGroups[GroupOfRoot[Find(Node[E.Use])]];
    const Extent &R = E.Recorder->Range;
    if (G.Invocation.End - G.Invocation.Begin < R.End - R.Begin)
      G.Invocation = R;
  }
  // A link that a truncated invocation dropped has both ends in its extent:
  // it may have joined any group with a member there to other tokens.
  for (const Invocation &I : Invocations)
    if (I.Truncated)
      for (const LinkMember &M : LinkMembers)
        if (Contains(I.Range, M.Range))
          LinkGroups[M.Group].Truncated = true;
  // Members are tokens, so they never overlap; if they did, the linear
  // search would find the innermost one.
  for (size_t I = 1; I < LinkMembers.size(); ++I)
    if (LinkMembers[I].Range.Begin < LinkMembers[I - 1].Range.End)
      LinkMembersDisjoint = false;
  // In an agreeing group every use has its definition.
  for (LinkMember &M : LinkMembers) {
    if (LinkGroups[M.Group].Disagree)
      continue;
    auto It = DefOfUse.find(KeyOf(M.Range));
    if (It == DefOfUse.end() || !It->second)
      continue;
    M.Def = Extent{It->second->first, It->second->second};
    Links.push_back({M.Range, *M.Def});
  }
  // The roots: a link's definition whose member is no use, in the order of
  // the links.
  std::set<Key> Rooted;
  for (const Link &L : Links) {
    const LinkMember *M = linkMemberAtOffset(L.Def.Begin);
    if (!M || M->Def || LinkGroups[M->Group].Disagree ||
        !Rooted.insert(KeyOf(L.Def)).second)
      continue;
    LinkRoots.push_back({L.Def, M->Group});
  }
}

bool MacroRecordTable::contains(SourceLocation Loc,
                                const SourceManager &SM) const {
  return innermost(References, Loc, SM) || innermost(Hovers, Loc, SM);
}

std::optional<MacroRecordTable::Reference>
MacroRecordTable::entity(SourceLocation Loc, const SourceManager &SM) const {
  return referenceAt(Loc, SM).Ref;
}

bool MacroRecordTable::referencesDisagree(SourceLocation Loc,
                                          const SourceManager &SM) const {
  return referenceAt(Loc, SM).Disagree;
}

MacroRecordTable::ReferenceLookup
MacroRecordTable::referenceAt(SourceLocation Loc,
                              const SourceManager &SM) const {
  ReferenceLookup Result;
  if (const ReferenceGroup *G = innermost(References, Loc, SM)) {
    if (G->Disagree)
      Result.Disagree = true;
    else
      Result.Ref =
          Reference{G->Range, G->Entity, G->RenameThrough, G->Recorded};
    Result.Range = G->Range;
  }
  return Result;
}

MacroRecordTable::ReferenceLookup
MacroRecordTable::referenceTouching(SourceLocation Loc,
                                    const syntax::TokenBuffer &TB) const {
  const SourceManager &SM = TB.sourceManager();
  if (!Loc.isFileID() || SM.getFileID(Loc) != SM.getMainFileID())
    return referenceAt(Loc, SM);
  llvm::ArrayRef<syntax::Token> Touching =
      syntax::spelledTokensTouching(Loc, TB);
  if (Touching.empty())
    return referenceAt(Loc, SM);
  for (const syntax::Token &Tok : llvm::reverse(Touching)) {
    ReferenceLookup Result = referenceAt(Tok.location(), SM);
    if (Result.Disagree || Result.Ref)
      return Result;
  }
  return {};
}

llvm::SmallVector<MacroRecordTable::Reference, 4>
MacroRecordTable::refsTo(const NamedDecl *D) const {
  llvm::SmallVector<Reference, 4> Result;
  if (!D)
    return Result;
  const Decl *Canonical = normalizedEntity(D)->getCanonicalDecl();
  for (const ReferenceGroup &G : References)
    if (!G.Disagree && G.Entity->getCanonicalDecl() == Canonical)
      Result.push_back({G.Range, G.Entity, G.RenameThrough, G.Recorded});
  return Result;
}

std::vector<MacroRecordTable::Reference> MacroRecordTable::references() const {
  std::vector<Reference> Result;
  for (const ReferenceGroup &G : References)
    if (!G.Disagree)
      Result.push_back({G.Range, G.Entity, G.RenameThrough, G.Recorded});
  return Result;
}

std::vector<std::string>
MacroRecordTable::hoverTexts(SourceLocation Loc,
                             const SourceManager &SM) const {
  std::vector<std::string> Result;
  std::optional<unsigned> Offset = mainFileOffset(Loc, SM);
  if (!Offset)
    return Result;
  std::vector<const HoverGroup *> Covering;
  for (const HoverGroup &G : Hovers)
    if (covers(G.Range, *Offset))
      Covering.push_back(&G);
  llvm::sort(Covering, [](const HoverGroup *A, const HoverGroup *B) {
    return std::make_pair(A->Range.End - A->Range.Begin, A->Arrival) <
           std::make_pair(B->Range.End - B->Range.Begin, B->Arrival);
  });
  for (const HoverGroup *G : Covering) {
    const std::vector<std::string> &First = G->Texts.front().second;
    if (llvm::all_of(G->Texts,
                     [&](const auto &E) { return E.second == First; }))
      llvm::append_range(Result, First);
  }
  return Result;
}

const MacroRecordTable::Invocation *
MacroRecordTable::invocationAt(unsigned HeadOffset) const {
  auto It = llvm::lower_bound(Invocations, HeadOffset,
                              [](const Invocation &I, unsigned Offset) {
                                return I.Range.Begin < Offset;
                              });
  if (It == Invocations.end() || It->Range.Begin != HeadOffset)
    return nullptr;
  return &*It;
}

const MacroRecordTable::LinkMember *
MacroRecordTable::linkMemberAtOffset(unsigned Offset) const {
  if (!LinkMembersDisjoint)
    return innermost(LinkMembers, Offset);
  // The last member that begins at or before Offset is the only one that can
  // cover it.
  auto It = llvm::upper_bound(LinkMembers, Offset,
                              [](unsigned Offset, const LinkMember &M) {
                                return Offset < M.Range.Begin;
                              });
  if (It == LinkMembers.begin())
    return nullptr;
  --It;
  return covers(It->Range, Offset) ? &*It : nullptr;
}

const MacroRecordTable::LinkMember *
MacroRecordTable::linkMemberAt(SourceLocation Loc,
                               const SourceManager &SM) const {
  std::optional<unsigned> Offset = mainFileOffset(Loc, SM);
  if (!Offset)
    return nullptr;
  return linkMemberAtOffset(*Offset);
}

SourceLocation
MacroRecordTable::linkTouching(SourceLocation Loc,
                               const syntax::TokenBuffer &TB) const {
  const SourceManager &SM = TB.sourceManager();
  if (LinkMembers.empty() || !Loc.isFileID() ||
      SM.getFileID(Loc) != SM.getMainFileID())
    return Loc;
  llvm::ArrayRef<syntax::Token> Touching =
      syntax::spelledTokensTouching(Loc, TB);
  if (Touching.empty())
    return Loc;
  for (const syntax::Token &Tok : llvm::reverse(Touching))
    if (linkMemberAt(Tok.location(), SM))
      return Tok.location();
  return SourceLocation();
}

std::optional<MacroRecordTable::Extent>
MacroRecordTable::link(SourceLocation Loc, const SourceManager &SM) const {
  const LinkMember *M = linkMemberAt(Loc, SM);
  if (!M || LinkGroups[M->Group].Disagree)
    return std::nullopt;
  return M->Def;
}

llvm::SmallVector<MacroRecordTable::Extent, 4>
MacroRecordTable::linkGroup(SourceLocation Loc,
                            const SourceManager &SM) const {
  const LinkMember *M = linkMemberAt(Loc, SM);
  if (!M || LinkGroups[M->Group].Disagree)
    return {};
  return LinkGroups[M->Group].Members;
}

bool MacroRecordTable::linksDisagree(SourceLocation Loc,
                                     const SourceManager &SM) const {
  const LinkMember *M = linkMemberAt(Loc, SM);
  return M && LinkGroups[M->Group].Disagree;
}

bool MacroRecordTable::isLinkDefinition(SourceLocation Loc,
                                        const SourceManager &SM) const {
  const LinkMember *M = linkMemberAt(Loc, SM);
  return M && !LinkGroups[M->Group].Disagree && M->IsDefinition;
}

std::optional<MacroRecordTable::Extent>
MacroRecordTable::linkMember(SourceLocation Loc,
                             const SourceManager &SM) const {
  if (const LinkMember *M = linkMemberAt(Loc, SM))
    return M->Range;
  return std::nullopt;
}

bool MacroRecordTable::linksTruncated(SourceLocation Loc,
                                      const SourceManager &SM) const {
  const LinkMember *M = linkMemberAt(Loc, SM);
  return M && LinkGroups[M->Group].Truncated;
}

std::optional<MacroRecordTable::Extent>
MacroRecordTable::linkInvocation(SourceLocation Loc,
                                 const SourceManager &SM) const {
  if (const LinkMember *M = linkMemberAt(Loc, SM))
    return LinkGroups[M->Group].Invocation;
  return std::nullopt;
}

std::vector<std::pair<MacroRecordTable::Extent,
                      llvm::ArrayRef<MacroRecordTable::Extent>>>
MacroRecordTable::linkRoots() const {
  std::vector<std::pair<Extent, llvm::ArrayRef<Extent>>> Result;
  Result.reserve(LinkRoots.size());
  for (const auto &[Root, Group] : LinkRoots)
    Result.push_back({Root, LinkGroups[Group].Members});
  return Result;
}

std::optional<MacroRecordTable::Extent>
MacroRecordTable::link(SourceLocation Loc,
                       const syntax::TokenBuffer &TB) const {
  return link(linkTouching(Loc, TB), TB.sourceManager());
}

llvm::SmallVector<MacroRecordTable::Extent, 4>
MacroRecordTable::linkGroup(SourceLocation Loc,
                            const syntax::TokenBuffer &TB) const {
  return linkGroup(linkTouching(Loc, TB), TB.sourceManager());
}

bool MacroRecordTable::linksDisagree(SourceLocation Loc,
                                     const syntax::TokenBuffer &TB) const {
  return linksDisagree(linkTouching(Loc, TB), TB.sourceManager());
}

bool MacroRecordTable::isLinkDefinition(SourceLocation Loc,
                                        const syntax::TokenBuffer &TB) const {
  return isLinkDefinition(linkTouching(Loc, TB), TB.sourceManager());
}

std::optional<MacroRecordTable::Extent>
MacroRecordTable::linkMember(SourceLocation Loc,
                             const syntax::TokenBuffer &TB) const {
  return linkMember(linkTouching(Loc, TB), TB.sourceManager());
}

std::vector<MacroRecordTable::Unproven> MacroRecordTable::unprovenOccurrences(
    llvm::StringRef Name, llvm::ArrayRef<syntax::Token> Spelled,
    const SourceManager &SM,
    llvm::function_ref<bool(unsigned Offset)> Proven) const {
  std::vector<Unproven> Result;
  std::optional<std::vector<std::pair<unsigned, unsigned>>> Extents;
  for (const syntax::Token &Tok : Spelled) {
    if ((!tok::isAnyIdentifier(Tok.kind()) &&
         !tok::getKeywordSpelling(Tok.kind())) ||
        Tok.text(SM) != Name)
      continue;
    if (!Extents)
      Extents = macroInvocationExtents(Spelled, SM);
    unsigned Offset = SM.getFileOffset(Tok.location());
    const std::pair<unsigned, unsigned> *Innermost = nullptr;
    for (const auto &E : *Extents)
      if (E.first <= Offset && Offset < E.second &&
          (!Innermost ||
           E.second - E.first < Innermost->second - Innermost->first))
        Innermost = &E;
    if (!Innermost)
      continue;
    ReferenceLookup Records = referenceAt(Tok.location(), SM);
    if (Records.Disagree) {
      Result.push_back({Offset, "the records at the token disagree"});
      continue;
    }
    if (Records.Ref)
      continue;
    // A member of an agreeing link group is a DSL-local name (K4): its
    // group's rename decides it, and no other rename edits it. A truncated
    // group proves nothing, and the invocation that truncated it need not be
    // the innermost one.
    bool TruncatedMember = false;
    if (const LinkMember *M = linkMemberAt(Tok.location(), SM)) {
      const LinkGroup &G = LinkGroups[M->Group];
      if (!G.Disagree && !G.Truncated)
        continue;
      TruncatedMember = G.Truncated;
    }
    if (Proven(Offset))
      continue;
    // What the invocation's records say about a token they do not cover.
    const Invocation *I = invocationAt(Innermost->first);
    bool Expanded = false, Located = false, Failed = false;
    if (I)
      for (unsigned Status : I->Statuses) {
        Expanded |= Status == MIS_Expanded;
        Located |= Status == MIS_LocatedError;
        Failed |= Status == MIS_Failed;
      }
    if (!Expanded && !Located)
      Result.push_back({Offset, "the invocation did not expand"});
    else if (Failed)
      Result.push_back({Offset, "the invocation's expansions disagree"});
    else if (Located)
      Result.push_back({Offset,
                        "the invocation reported an error and the token has no "
                        "record"});
    else if (I->Truncated || TruncatedMember)
      Result.push_back({Offset, "the invocation's records were truncated"});
  }
  return Result;
}

Range extentRange(const MacroRecordTable::Extent &E, const SourceManager &SM) {
  FileID Main = SM.getMainFileID();
  return halfOpenToRange(
      SM, CharSourceRange::getCharRange(SM.getComposedLoc(Main, E.Begin),
                                        SM.getComposedLoc(Main, E.End)));
}

std::vector<std::pair<unsigned, unsigned>>
macroInvocationExtents(llvm::ArrayRef<syntax::Token> Toks,
                       const SourceManager &SM) {
  std::vector<std::pair<unsigned, unsigned>> Result;
  if (Toks.empty())
    return Result;
  auto Begin = [&](const syntax::Token &T) {
    return SM.getFileOffset(T.location());
  };
  auto End = [&](const syntax::Token &T) { return Begin(T) + T.length(); };
  // A `#` that starts its line.
  auto IsDirectiveHash = [&](size_t I) {
    return Toks[I].kind() == tok::hash &&
           (I == 0 || SM.getSpellingLineNumber(Toks[I - 1].location()) !=
                          SM.getSpellingLineNumber(Toks[I].location()));
  };
  const unsigned LastEnd = End(Toks.back());
  for (size_t I = 0; I + 2 < Toks.size(); ++I) {
    const syntax::Token &Head = Toks[I];
    if ((Head.kind() != tok::identifier &&
         Head.kind() != tok::raw_identifier) ||
        Toks[I + 1].kind() != tok::exclaim)
      continue;
    // A directive's name (`#elif !(A)`), and the name a #define defines.
    if (I >= 1 && IsDirectiveHash(I - 1))
      continue;
    if (I >= 2 && IsDirectiveHash(I - 2) && Toks[I - 1].text(SM) == "define")
      continue;
    size_t J = I + 2;
    if (Toks[J].kind() == tok::less) {
      // The template arguments before the call bracket.
      int Angles = 0, Brackets = 0;
      for (; J < Toks.size(); ++J) {
        tok::TokenKind K = Toks[J].kind();
        if (isOpenBracket(K))
          ++Brackets;
        else if (isCloseBracket(K))
          --Brackets;
        else if (Brackets > 0)
          continue;
        else if (K == tok::less)
          ++Angles;
        else if (K == tok::greater || K == tok::greatergreater) {
          Angles -= K == tok::greater ? 1 : 2;
          if (Angles <= 0)
            break;
        }
      }
      if (J == Toks.size()) {
        Result.push_back({Begin(Head), LastEnd});
        continue;
      }
      if (++J == Toks.size() || Toks[J].kind() != tok::l_paren)
        continue;
    } else if (!isOpenBracket(Toks[J].kind())) {
      continue;
    }
    // The call bracket, balanced on () [] {}.
    unsigned Depth = 0;
    size_t K = J;
    for (; K < Toks.size(); ++K) {
      if (isOpenBracket(Toks[K].kind()))
        ++Depth;
      else if (isCloseBracket(Toks[K].kind()) && --Depth == 0)
        break;
    }
    Result.push_back({Begin(Head), K < Toks.size() ? End(Toks[K]) : LastEnd});
  }
  return Result;
}

} // namespace clang::clangd
