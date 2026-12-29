//===--- SemanticHighlighting.cpp - ------------------------- ---*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "SemanticHighlighting.h"
#include "AST.h"
#include "Compiler.h"
#include "Config.h"
#include "FindTarget.h"
#include "MacroRecords.h"
#include "ParsedAST.h"
#include "Preamble.h"
#include "Protocol.h"
#include "QuoteToken.h"
#include "SourceCode.h"
#include "SymbolDocumentation.h"
#include "support/Context.h"
#include "support/Logger.h"
#include "support/Trace.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclObjC.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DeclarationName.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/Type.h"
#include "clang/AST/TypeLoc.h"
#include "clang/Basic/Diagnostic.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Basic/TokenKinds.h"
#include "clang/Lex/Lexer.h"
#include "clang/Lex/Preprocessor.h"
#include "clang/Lex/Token.h"
#include "clang/Sema/HeuristicResolver.h"
#include "clang/Sema/Lookup.h"
#include "clang/Sema/Sema.h"
#include "clang/Tooling/Syntax/Tokens.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/ADT/StringSet.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Threading.h"
#include "llvm/Support/xxhash.h"
#include <algorithm>
#include <map>
#include <mutex>
#include <optional>

namespace clang {
namespace clangd {
namespace {

std::optional<HighlightingKind> macroRoleKind(unsigned Kind) {
  // These numeric values are the private libc++ role ABI. Keep the mapping
  // explicit so changes to either enum cannot silently change semantics.
  switch (Kind) {
  case 0: return HighlightingKind::Variable;
  case 1: return HighlightingKind::LocalVariable;
  case 2: return HighlightingKind::Parameter;
  case 3: return HighlightingKind::Function;
  case 4: return HighlightingKind::Method;
  case 5: return HighlightingKind::StaticMethod;
  case 6: return HighlightingKind::Field;
  case 7: return HighlightingKind::StaticField;
  case 8: return HighlightingKind::Class;
  case 9: return HighlightingKind::Interface;
  case 10: return HighlightingKind::Enum;
  case 11: return HighlightingKind::EnumConstant;
  case 12: return HighlightingKind::Typedef;
  case 13: return HighlightingKind::Type;
  case 14: return HighlightingKind::Namespace;
  case 15: return HighlightingKind::TemplateParameter;
  case 16: return HighlightingKind::Concept;
  case 17: return HighlightingKind::Primitive;
  case 18: return HighlightingKind::Macro;
  case 19: return HighlightingKind::Modifier;
  case 20: return HighlightingKind::Operator;
  case 21: return HighlightingKind::Bracket;
  case 22: return HighlightingKind::Label;
  case 23: return HighlightingKind::String;
  case 24: return HighlightingKind::Keyword;
  case 25: return HighlightingKind::Number;
  case 26: return HighlightingKind::Regexp;
  case 27: return HighlightingKind::Decorator;
  case 28: return HighlightingKind::Event;
  }
  return std::nullopt;
}

uint32_t macroRoleModifiers(uint32_t Modifiers) {
  uint32_t Result = 0;
  auto Add = [&](unsigned RoleBit, HighlightingModifier Modifier) {
    if (Modifiers & (1u << RoleBit))
      Result |= 1u << static_cast<unsigned>(Modifier);
  };
  Add(0, HighlightingModifier::Declaration);
  Add(1, HighlightingModifier::Definition);
  Add(2, HighlightingModifier::Deprecated);
  Add(3, HighlightingModifier::Deduced);
  Add(4, HighlightingModifier::Readonly);
  Add(5, HighlightingModifier::Static);
  Add(6, HighlightingModifier::Abstract);
  Add(7, HighlightingModifier::Virtual);
  Add(8, HighlightingModifier::DependentName);
  Add(9, HighlightingModifier::DefaultLibrary);
  Add(10, HighlightingModifier::UsedAsMutableReference);
  Add(11, HighlightingModifier::UsedAsMutablePointer);
  Add(12, HighlightingModifier::ConstructorOrDestructor);
  Add(13, HighlightingModifier::UserDefined);
  Add(14, HighlightingModifier::FunctionScope);
  Add(15, HighlightingModifier::ClassScope);
  Add(16, HighlightingModifier::FileScope);
  Add(17, HighlightingModifier::GlobalScope);
  return Result;
}

std::optional<Range> macroRoleRange(const ParsedAST &AST, SourceLocation Loc) {
  const SourceManager &SM = AST.getSourceManager();
  if (!Loc.isValid() || Loc.isMacroID() || !SM.isWrittenInMainFile(Loc))
    return std::nullopt;
  const syntax::Token *Tok = AST.getTokens().spelledTokenContaining(Loc);
  if (!Tok || !SM.isWrittenInMainFile(Tok->location()))
    return std::nullopt;
  return halfOpenToRange(SM, Tok->range(SM).toCharRange(SM));
}

/// Get the last Position on a given line.
llvm::Expected<Position> endOfLine(llvm::StringRef Code, int Line) {
  auto StartOfLine = positionToOffset(Code, Position{Line, 0});
  if (!StartOfLine)
    return StartOfLine.takeError();
  StringRef LineText = Code.drop_front(*StartOfLine).take_until([](char C) {
    return C == '\n';
  });
  return Position{Line, static_cast<int>(lspLength(LineText))};
}

/// Some names are not written in the source code and cannot be highlighted,
/// e.g. anonymous classes. This function detects those cases.
bool canHighlightName(DeclarationName Name) {
  switch (Name.getNameKind()) {
  case DeclarationName::Identifier: {
    auto *II = Name.getAsIdentifierInfo();
    return II && !II->getName().empty();
  }
  case DeclarationName::CXXConstructorName:
  case DeclarationName::CXXDestructorName:
    return true;
  case DeclarationName::ObjCZeroArgSelector:
  case DeclarationName::ObjCOneArgSelector:
  case DeclarationName::ObjCMultiArgSelector:
    // Multi-arg selectors need special handling, and we handle 0/1 arg
    // selectors there too.
    return false;
  case DeclarationName::CXXConversionFunctionName:
  case DeclarationName::CXXOperatorName:
  case DeclarationName::CXXDeductionGuideName:
  case DeclarationName::CXXLiteralOperatorName:
  case DeclarationName::CXXUsingDirective:
    return false;
  }
  llvm_unreachable("invalid name kind");
}

bool isUniqueDefinition(const NamedDecl *Decl) {
  if (auto *Func = dyn_cast<FunctionDecl>(Decl))
    return Func->isThisDeclarationADefinition();
  if (auto *Klass = dyn_cast<CXXRecordDecl>(Decl))
    return Klass->isThisDeclarationADefinition();
  if (auto *Iface = dyn_cast<ObjCInterfaceDecl>(Decl))
    return Iface->isThisDeclarationADefinition();
  if (auto *Proto = dyn_cast<ObjCProtocolDecl>(Decl))
    return Proto->isThisDeclarationADefinition();
  if (auto *Var = dyn_cast<VarDecl>(Decl))
    return Var->isThisDeclarationADefinition();
  return isa<TemplateTypeParmDecl>(Decl) ||
         isa<NonTypeTemplateParmDecl>(Decl) ||
         isa<TemplateTemplateParmDecl>(Decl) || isa<ObjCCategoryDecl>(Decl) ||
         isa<ObjCImplDecl>(Decl);
}

std::optional<HighlightingKind> kindForType(const Type *TP,
                                            const HeuristicResolver *Resolver);
std::optional<HighlightingKind> kindForDecl(const NamedDecl *D,
                                            const HeuristicResolver *Resolver) {
  if (auto *USD = dyn_cast<UsingShadowDecl>(D)) {
    if (auto *Target = USD->getTargetDecl())
      D = Target;
  }
  if (auto *TD = dyn_cast<TemplateDecl>(D)) {
    if (auto *Templated = TD->getTemplatedDecl())
      D = Templated;
  }
  if (auto *TD = dyn_cast<TypedefNameDecl>(D)) {
    // We try to highlight typedefs as their underlying type.
    if (auto K =
            kindForType(TD->getUnderlyingType().getTypePtrOrNull(), Resolver))
      return K;
    // And fallback to a generic kind if this fails.
    return HighlightingKind::Typedef;
  }
  // We highlight class decls, constructor decls and destructor decls as
  // `Class` type. The destructor decls are handled in `VisitTagTypeLoc` (we
  // will visit a TypeLoc where the underlying Type is a CXXRecordDecl).
  if (auto *RD = llvm::dyn_cast<RecordDecl>(D)) {
    // We don't want to highlight lambdas like classes.
    if (RD->isLambda())
      return std::nullopt;
    return HighlightingKind::Class;
  }
  if (isa<ClassTemplateDecl, RecordDecl, CXXConstructorDecl, ObjCInterfaceDecl,
          ObjCImplementationDecl>(D))
    return HighlightingKind::Class;
  if (isa<ObjCProtocolDecl>(D))
    return HighlightingKind::Interface;
  if (isa<ObjCCategoryDecl, ObjCCategoryImplDecl>(D))
    return HighlightingKind::Namespace;
  // An expression macro (`__macro`), where it is declared and where it is
  // invoked, a member macro included.
  if (const auto *FD = dyn_cast<FunctionDecl>(D); FD && FD->isExpressionMacro())
    return HighlightingKind::Macro;
  if (auto *MD = dyn_cast<CXXMethodDecl>(D))
    return MD->isStatic() ? HighlightingKind::StaticMethod
                          : HighlightingKind::Method;
  if (auto *OMD = dyn_cast<ObjCMethodDecl>(D))
    return OMD->isClassMethod() ? HighlightingKind::StaticMethod
                                : HighlightingKind::Method;
  if (isa<FieldDecl, IndirectFieldDecl, ObjCPropertyDecl>(D))
    return HighlightingKind::Field;
  if (isa<EnumDecl>(D))
    return HighlightingKind::Enum;
  if (isa<EnumConstantDecl>(D))
    return HighlightingKind::EnumConstant;
  if (isa<ParmVarDecl>(D))
    return HighlightingKind::Parameter;
  if (auto *VD = dyn_cast<VarDecl>(D)) {
    if (isa<ImplicitParamDecl>(VD)) // e.g. ObjC Self
      return std::nullopt;
    return VD->isStaticDataMember()
               ? HighlightingKind::StaticField
               : VD->isLocalVarDecl() ? HighlightingKind::LocalVariable
                                      : HighlightingKind::Variable;
  }
  if (const auto *BD = dyn_cast<BindingDecl>(D))
    return BD->getDeclContext()->isFunctionOrMethod()
               ? HighlightingKind::LocalVariable
               : HighlightingKind::Variable;
  if (isa<FunctionDecl>(D))
    return HighlightingKind::Function;
  if (isa<NamespaceDecl>(D) || isa<NamespaceAliasDecl>(D) ||
      isa<UsingDirectiveDecl>(D))
    return HighlightingKind::Namespace;
  if (isa<TemplateTemplateParmDecl>(D) || isa<TemplateTypeParmDecl>(D) ||
      isa<NonTypeTemplateParmDecl>(D))
    return HighlightingKind::TemplateParameter;
  if (isa<ConceptDecl>(D))
    return HighlightingKind::Concept;
  if (isa<LabelDecl>(D))
    return HighlightingKind::Label;
  if (const auto *UUVD = dyn_cast<UnresolvedUsingValueDecl>(D)) {
    auto Targets = Resolver->resolveUsingValueDecl(UUVD);
    if (!Targets.empty() && Targets[0] != UUVD) {
      return kindForDecl(Targets[0], Resolver);
    }
    return HighlightingKind::Unknown;
  }
  return std::nullopt;
}
std::optional<HighlightingKind> kindForType(const Type *TP,
                                            const HeuristicResolver *Resolver) {
  if (!TP)
    return std::nullopt;
  if (TP->isBuiltinType()) // Builtins are special, they do not have decls.
    return HighlightingKind::Primitive;
  if (auto *TD = dyn_cast<TemplateTypeParmType>(TP))
    return kindForDecl(TD->getDecl(), Resolver);
  if (isa<ObjCObjectPointerType>(TP))
    return HighlightingKind::Class;
  if (auto *TD = TP->getAsTagDecl())
    return kindForDecl(TD, Resolver);
  return std::nullopt;
}

// Whether T is const in a loose sense - is a variable with this type readonly?
bool isConst(QualType T) {
  if (T.isNull())
    return false;
  T = T.getNonReferenceType();
  if (T.isConstQualified())
    return true;
  if (const auto *AT = T->getAsArrayTypeUnsafe())
    return isConst(AT->getElementType());
  if (isConst(T->getPointeeType()))
    return true;
  return false;
}

// Whether D is const in a loose sense (should it be highlighted as such?)
// FIXME: This is separate from whether *a particular usage* can mutate D.
//        We may want V in V.size() to be readonly even if V is mutable.
bool isConst(const Decl *D) {
  if (llvm::isa<EnumConstantDecl>(D) || llvm::isa<NonTypeTemplateParmDecl>(D))
    return true;
  if (llvm::isa<FieldDecl>(D) || llvm::isa<VarDecl>(D) ||
      llvm::isa<MSPropertyDecl>(D) || llvm::isa<BindingDecl>(D)) {
    if (isConst(llvm::cast<ValueDecl>(D)->getType()))
      return true;
  }
  if (const auto *OCPD = llvm::dyn_cast<ObjCPropertyDecl>(D)) {
    if (OCPD->isReadOnly())
      return true;
  }
  if (const auto *MPD = llvm::dyn_cast<MSPropertyDecl>(D)) {
    if (!MPD->hasSetter())
      return true;
  }
  if (const auto *CMD = llvm::dyn_cast<CXXMethodDecl>(D)) {
    if (CMD->isConst())
      return true;
  }
  return false;
}

// "Static" means many things in C++, only some get the "static" modifier.
//
// Meanings that do:
// - Members associated with the class rather than the instance.
//   This is what 'static' most often means across languages.
// - static local variables
//   These are similarly "detached from their context" by the static keyword.
//   In practice, these are rarely used inside classes, reducing confusion.
//
// Meanings that don't:
// - Namespace-scoped variables, which have static storage class.
//   This is implicit, so the keyword "static" isn't so strongly associated.
//   If we want a modifier for these, "global scope" is probably the concept.
// - Namespace-scoped variables/functions explicitly marked "static".
//   There the keyword changes *linkage* , which is a totally different concept.
//   If we want to model this, "file scope" would be a nice modifier.
//
// This is confusing, and maybe we should use another name, but because "static"
// is a standard LSP modifier, having one with that name has advantages.
bool isStatic(const Decl *D) {
  if (const auto *CMD = llvm::dyn_cast<CXXMethodDecl>(D))
    return CMD->isStatic();
  if (const VarDecl *VD = llvm::dyn_cast<VarDecl>(D))
    return VD->isStaticDataMember() || VD->isStaticLocal();
  if (const auto *OPD = llvm::dyn_cast<ObjCPropertyDecl>(D))
    return OPD->isClassProperty();
  if (const auto *OMD = llvm::dyn_cast<ObjCMethodDecl>(D))
    return OMD->isClassMethod();
  return false;
}

bool isAbstract(const Decl *D) {
  if (const auto *CMD = llvm::dyn_cast<CXXMethodDecl>(D))
    return CMD->isPureVirtual();
  if (const auto *CRD = llvm::dyn_cast<CXXRecordDecl>(D))
    return CRD->hasDefinition() && CRD->isAbstract();
  return false;
}

bool isVirtual(const Decl *D) {
  if (const auto *CMD = llvm::dyn_cast<CXXMethodDecl>(D))
    return CMD->isVirtual();
  return false;
}

bool isDependent(const Decl *D) {
  if (isa<UnresolvedUsingValueDecl>(D))
    return true;
  return false;
}

/// Returns true if `Decl` is considered to be from a default/system library.
/// This currently checks the systemness of the file by include type, although
/// different heuristics may be used in the future (e.g. sysroot paths).
bool isDefaultLibrary(const Decl *D) {
  SourceLocation Loc = D->getLocation();
  if (!Loc.isValid())
    return false;
  return D->getASTContext().getSourceManager().isInSystemHeader(Loc);
}

bool isDefaultLibrary(const Type *T) {
  if (!T)
    return false;
  const Type *Underlying = T->getPointeeOrArrayElementType();
  if (Underlying->isBuiltinType())
    return true;
  if (auto *TD = dyn_cast<TemplateTypeParmType>(Underlying))
    return isDefaultLibrary(TD->getDecl());
  if (auto *TD = Underlying->getAsTagDecl())
    return isDefaultLibrary(TD);
  return false;
}

// For a macro usage `DUMP(foo)`, we want:
//  - DUMP --> "macro"
//  - foo --> "variable".
SourceLocation getHighlightableSpellingToken(SourceLocation L,
                                             const SourceManager &SM) {
  if (L.isFileID())
    return SM.isWrittenInMainFile(L) ? L : SourceLocation{};
  // Tokens expanded from the macro body contribute no highlightings.
  if (!SM.isMacroArgExpansion(L))
    return {};
  // Tokens expanded from macro args are potentially highlightable.
  return getHighlightableSpellingToken(SM.getImmediateSpellingLoc(L), SM);
}

unsigned evaluateHighlightPriority(const HighlightingToken &Tok) {
  enum HighlightPriority { Dependent = 0, Resolved = 1 };
  return (Tok.Modifiers & (1 << uint32_t(HighlightingModifier::DependentName)))
             ? Dependent
             : Resolved;
}

// Sometimes we get multiple tokens at the same location:
//
// - findExplicitReferences() returns a heuristic result for a dependent name
//   (e.g. Method) and CollectExtraHighlighting returning a fallback dependent
//   highlighting (e.g. Unknown+Dependent).
// - macro arguments are expanded multiple times and have different roles
// - broken code recovery produces several AST nodes at the same location
//
// We should either resolve these to a single token, or drop them all.
// Our heuristics are:
//
// - token kinds that come with "dependent-name" modifiers are less reliable
//   (these tend to be vague, like Type or Unknown)
// - if we have multiple equally reliable kinds, drop token rather than guess
// - take the union of modifiers from all tokens
//
// In particular, heuristically resolved dependent names get their heuristic
// kind, plus the dependent modifier.
std::optional<HighlightingToken> resolveConflict(const HighlightingToken &A,
                                                 const HighlightingToken &B) {
  unsigned Priority1 = evaluateHighlightPriority(A);
  unsigned Priority2 = evaluateHighlightPriority(B);
  if (Priority1 == Priority2 && A.Kind != B.Kind)
    return std::nullopt;
  auto Result = Priority1 > Priority2 ? A : B;
  Result.Modifiers = A.Modifiers | B.Modifiers;
  return Result;
}
std::optional<HighlightingToken>
resolveConflict(ArrayRef<HighlightingToken> Tokens) {
  if (Tokens.size() == 1)
    return Tokens[0];

  assert(Tokens.size() >= 2);
  std::optional<HighlightingToken> Winner =
      resolveConflict(Tokens[0], Tokens[1]);
  for (size_t I = 2; Winner && I < Tokens.size(); ++I)
    Winner = resolveConflict(*Winner, Tokens[I]);
  return Winner;
}

/// Filter to remove particular kinds of highlighting tokens and modifiers from
/// the output.
class HighlightingFilter {
public:
  HighlightingFilter() {
    for (auto &Active : ActiveKindLookup)
      Active = true;

    ActiveModifiersMask = ~0;
  }

  void disableKind(HighlightingKind Kind) {
    ActiveKindLookup[static_cast<size_t>(Kind)] = false;
  }

  void disableModifier(HighlightingModifier Modifier) {
    ActiveModifiersMask &= ~(1 << static_cast<uint32_t>(Modifier));
  }

  bool isHighlightKindActive(HighlightingKind Kind) const {
    return ActiveKindLookup[static_cast<size_t>(Kind)];
  }

  uint32_t maskModifiers(uint32_t Modifiers) const {
    return Modifiers & ActiveModifiersMask;
  }

  static HighlightingFilter fromCurrentConfig() {
    const Config &C = Config::current();
    HighlightingFilter Filter;
    for (const auto &Kind : C.SemanticTokens.DisabledKinds)
      if (auto K = highlightingKindFromString(Kind))
        Filter.disableKind(*K);
    for (const auto &Modifier : C.SemanticTokens.DisabledModifiers)
      if (auto M = highlightingModifierFromString(Modifier))
        Filter.disableModifier(*M);

    return Filter;
  }

private:
  bool ActiveKindLookup[static_cast<size_t>(HighlightingKind::LastKind) + 1];
  uint32_t ActiveModifiersMask;
};

/// Consumes source locations and maps them to text ranges for highlightings.
class HighlightingsBuilder {
public:
  HighlightingsBuilder(const ParsedAST &AST, const HighlightingFilter &Filter)
      : AST(AST), TB(AST.getTokens()), SourceMgr(AST.getSourceManager()),
        LangOpts(AST.getLangOpts()), Filter(Filter),
        Resolver(AST.getHeuristicResolver()) {}

  HighlightingToken &addToken(SourceLocation Loc, HighlightingKind Kind) {
    auto Range = getRangeForSourceLocation(Loc);
    if (!Range)
      return InvalidHighlightingToken;

    return addToken(*Range, Kind);
  }

  // Most of this function works around
  // https://github.com/clangd/clangd/issues/871.
  void addAngleBracketTokens(SourceLocation LLoc, SourceLocation RLoc) {
    if (!LLoc.isValid() || !RLoc.isValid())
      return;

    auto LRange = getRangeForSourceLocation(LLoc);
    if (!LRange)
      return;

    // RLoc might be pointing at a virtual buffer when it's part of a `>>`
    // token.
    RLoc = SourceMgr.getFileLoc(RLoc);
    // Make sure token is part of the main file.
    RLoc = getHighlightableSpellingToken(RLoc, SourceMgr);
    if (!RLoc.isValid())
      return;

    const auto *RTok = TB.spelledTokenContaining(RLoc);
    // Handle `>>`. RLoc is either part of `>>` or a spelled token on its own
    // `>`. If it's the former, slice to have length of 1, if latter use the
    // token as-is.
    if (!RTok || RTok->kind() == tok::greatergreater) {
      Position Begin = sourceLocToPosition(SourceMgr, RLoc);
      Position End = sourceLocToPosition(SourceMgr, RLoc.getLocWithOffset(1));
      addToken(*LRange, HighlightingKind::Bracket);
      addToken({Begin, End}, HighlightingKind::Bracket);
      return;
    }

    // Easy case, we have the `>` token directly available.
    if (RTok->kind() == tok::greater) {
      if (auto RRange = getRangeForSourceLocation(RLoc)) {
        addToken(*LRange, HighlightingKind::Bracket);
        addToken(*RRange, HighlightingKind::Bracket);
      }
      return;
    }
  }

  HighlightingToken &addToken(Range R, HighlightingKind Kind) {
    if (!Filter.isHighlightKindActive(Kind))
      return InvalidHighlightingToken;

    HighlightingToken HT;
    HT.R = std::move(R);
    HT.Kind = Kind;
    Tokens.push_back(std::move(HT));
    return Tokens.back();
  }

  void addExtraModifier(SourceLocation Loc, HighlightingModifier Modifier) {
    if (auto Range = getRangeForSourceLocation(Loc))
      ExtraModifiers[*Range].push_back(Modifier);
  }

  std::vector<HighlightingToken> collect(ParsedAST &AST) && {
    // Initializer lists can give duplicates of tokens, therefore all tokens
    // must be deduplicated.
    llvm::sort(Tokens);
    auto Last = llvm::unique(Tokens);
    Tokens.erase(Last, Tokens.end());

    // Macros can give tokens that have the same source range but conflicting
    // kinds. In this case all tokens sharing this source range should be
    // removed.
    std::vector<HighlightingToken> NonConflicting;
    NonConflicting.reserve(Tokens.size());
    for (ArrayRef<HighlightingToken> TokRef = Tokens; !TokRef.empty();) {
      ArrayRef<HighlightingToken> Conflicting =
          TokRef.take_while([&](const HighlightingToken &T) {
            // TokRef is guaranteed at least one element here because otherwise
            // this predicate would never fire.
            return T.R == TokRef.front().R;
          });
      if (auto Resolved = resolveConflict(Conflicting)) {
        // Apply extra collected highlighting modifiers
        auto Modifiers = ExtraModifiers.find(Resolved->R);
        if (Modifiers != ExtraModifiers.end()) {
          for (HighlightingModifier Mod : Modifiers->second) {
            Resolved->addModifier(Mod);
          }
        }

        Resolved->Modifiers = Filter.maskModifiers(Resolved->Modifiers);
        NonConflicting.push_back(*Resolved);
      }
      // TokRef[Conflicting.size()] is the next token with a different range (or
      // the end of the Tokens).
      TokRef = TokRef.drop_front(Conflicting.size());
    }

    if (!Filter.isHighlightKindActive(HighlightingKind::InactiveCode))
      return NonConflicting;

    const auto &SM = AST.getSourceManager();
    StringRef MainCode = SM.getBufferOrFake(SM.getMainFileID()).getBuffer();

    // Merge token stream with "inactive line" markers.
    std::vector<HighlightingToken> WithInactiveLines;
    auto SortedInactiveRegions = getInactiveRegions(AST);
    llvm::sort(SortedInactiveRegions);
    auto It = NonConflicting.begin();
    for (const Range &R : SortedInactiveRegions) {
      // Create one token for each line in the inactive range, so it works
      // with line-based diffing.
      assert(R.start.line <= R.end.line);
      for (int Line = R.start.line; Line <= R.end.line; ++Line) {
        // Copy tokens before the inactive line
        for (; It != NonConflicting.end() && It->R.start.line < Line; ++It)
          WithInactiveLines.push_back(std::move(*It));
        // Add a token for the inactive line itself.
        auto EndOfLine = endOfLine(MainCode, Line);
        if (EndOfLine) {
          HighlightingToken HT;
          WithInactiveLines.emplace_back();
          WithInactiveLines.back().Kind = HighlightingKind::InactiveCode;
          WithInactiveLines.back().R.start.line = Line;
          WithInactiveLines.back().R.end = *EndOfLine;
        } else {
          elog("Failed to determine end of line: {0}", EndOfLine.takeError());
        }

        // Skip any other tokens on the inactive line. e.g.
        // `#ifndef Foo` is considered as part of an inactive region when Foo is
        // defined, and there is a Foo macro token.
        // FIXME: we should reduce the scope of the inactive region to not
        // include the directive itself.
        while (It != NonConflicting.end() && It->R.start.line == Line)
          ++It;
      }
    }
    // Copy tokens after the last inactive line
    for (; It != NonConflicting.end(); ++It)
      WithInactiveLines.push_back(std::move(*It));
    return WithInactiveLines;
  }

  const HeuristicResolver *getResolver() const { return Resolver; }
  const HighlightingFilter &getFilter() const { return Filter; }
  const QuoteTokenTable &getQuoteTokenTable() const {
    return AST.getQuoteTokenTable();
  }
  const SourceManager &getSourceManager() const { return SourceMgr; }

  /// The token that is written in the main file before the one at \p Loc, or
  /// before the macro that it comes from.
  const syntax::Token *getTokenBefore(SourceLocation Loc) const {
    Loc = SourceMgr.getFileLoc(Loc);
    if (Loc.isInvalid() || !isInsideMainFile(Loc, SourceMgr))
      return nullptr;
    auto Tokens = TB.spelledTokens(SourceMgr.getMainFileID());
    auto *Next = llvm::partition_point(
        Tokens, [&](const syntax::Token &Tok) { return Tok.location() < Loc; });
    return Next == Tokens.begin() ? nullptr : std::prev(Next);
  }

private:
  std::optional<Range> getRangeForSourceLocation(SourceLocation Loc) {
    Loc = getHighlightableSpellingToken(Loc, SourceMgr);
    if (Loc.isInvalid())
      return std::nullopt;
    // We might have offsets in the main file that don't correspond to any
    // spelled tokens.
    const auto *Tok = TB.spelledTokenContaining(Loc);
    if (!Tok)
      return std::nullopt;
    return halfOpenToRange(SourceMgr,
                           Tok->range(SourceMgr).toCharRange(SourceMgr));
  }

  const ParsedAST &AST;
  const syntax::TokenBuffer &TB;
  const SourceManager &SourceMgr;
  const LangOptions &LangOpts;
  HighlightingFilter Filter;
  std::vector<HighlightingToken> Tokens;
  std::map<Range, llvm::SmallVector<HighlightingModifier, 1>> ExtraModifiers;
  const HeuristicResolver *Resolver;
  // returned from addToken(InvalidLoc)
  HighlightingToken InvalidHighlightingToken;
};

std::optional<HighlightingModifier> scopeModifier(const NamedDecl *D) {
  const DeclContext *DC = D->getDeclContext();
  // Injected "Foo" within the class "Foo" has file scope, not class scope.
  if (auto *R = dyn_cast_or_null<CXXRecordDecl>(D))
    if (R->isInjectedClassName())
      DC = DC->getParent();
  // Lambda captures are considered function scope, not class scope.
  if (llvm::isa<FieldDecl>(D))
    if (const auto *RD = llvm::dyn_cast<RecordDecl>(DC))
      if (RD->isLambda())
        return HighlightingModifier::FunctionScope;
  // Walk up the DeclContext hierarchy until we find something interesting.
  for (; !DC->isFileContext(); DC = DC->getParent()) {
    if (DC->isFunctionOrMethod())
      return HighlightingModifier::FunctionScope;
    if (DC->isRecord())
      return HighlightingModifier::ClassScope;
  }
  // Some template parameters (e.g. those for variable templates) don't have
  // meaningful DeclContexts. That doesn't mean they're global!
  if (DC->isTranslationUnit() && D->isTemplateParameter())
    return std::nullopt;
  // ExternalLinkage threshold could be tweaked, e.g. module-visible as global.
  if (llvm::to_underlying(D->getLinkageInternal()) <
      llvm::to_underlying(Linkage::External))
    return HighlightingModifier::FileScope;
  return HighlightingModifier::GlobalScope;
}

std::optional<HighlightingModifier> scopeModifier(const Type *T) {
  if (!T)
    return std::nullopt;
  if (T->isBuiltinType())
    return HighlightingModifier::GlobalScope;
  if (auto *TD = dyn_cast<TemplateTypeParmType>(T))
    return scopeModifier(TD->getDecl());
  if (auto *TD = T->getAsTagDecl())
    return scopeModifier(TD);
  return std::nullopt;
}

void addResolvedQuoteToken(HighlightingsBuilder &H, SourceLocation Loc,
                           const QuoteTokenTable::Target &Target) {
  const NamedDecl *Decl = Target.Decl;
  auto Kind = kindForDecl(Decl, H.getResolver());
  if (!Kind)
    return;
  auto &Tok = H.addToken(Loc, *Kind);
  if (auto *TD = dyn_cast<TemplateDecl>(Decl))
    if (auto *Templated = TD->getTemplatedDecl())
      Decl = Templated;
  if (auto Mod = scopeModifier(Decl))
    Tok.addModifier(*Mod);
  if (isConst(Decl))
    Tok.addModifier(HighlightingModifier::Readonly);
  if (isStatic(Decl))
    Tok.addModifier(HighlightingModifier::Static);
  if (isAbstract(Decl))
    Tok.addModifier(HighlightingModifier::Abstract);
  if (isVirtual(Decl))
    Tok.addModifier(HighlightingModifier::Virtual);
  if (isDependent(Decl))
    Tok.addModifier(HighlightingModifier::DependentName);
  if (isDefaultLibrary(Decl))
    Tok.addModifier(HighlightingModifier::DefaultLibrary);
  if (Decl->isDeprecated())
    Tok.addModifier(HighlightingModifier::Deprecated);
  if (isa<CXXConstructorDecl>(Decl))
    Tok.addModifier(HighlightingModifier::ConstructorOrDestructor);
  if (Target.Role == QuoteTokenRole::Declaration &&
      !isa<UnresolvedUsingValueDecl>(Decl))
    Tok.addModifier(HighlightingModifier::Declaration);
  if (Target.Role == QuoteTokenRole::Declaration &&
      !isa<UnresolvedUsingValueDecl>(Decl) && isUniqueDefinition(Decl))
    Tok.addModifier(HighlightingModifier::Definition);
}

/// Adds the modifiers that every reference to \p Decl has to \p Tok. Returns
/// the declaration that these are the modifiers of: the templated declaration
/// of a template.
const NamedDecl *addDeclModifiers(HighlightingToken &Tok,
                                  const NamedDecl *Decl) {
  // The attribute tests don't want to look at the template.
  if (auto *TD = dyn_cast<TemplateDecl>(Decl)) {
    if (auto *Templated = TD->getTemplatedDecl())
      Decl = Templated;
  }
  if (auto Mod = scopeModifier(Decl))
    Tok.addModifier(*Mod);
  if (isConst(Decl))
    Tok.addModifier(HighlightingModifier::Readonly);
  if (isStatic(Decl))
    Tok.addModifier(HighlightingModifier::Static);
  if (isAbstract(Decl))
    Tok.addModifier(HighlightingModifier::Abstract);
  if (isVirtual(Decl))
    Tok.addModifier(HighlightingModifier::Virtual);
  if (isDependent(Decl))
    Tok.addModifier(HighlightingModifier::DependentName);
  if (isDefaultLibrary(Decl))
    Tok.addModifier(HighlightingModifier::DefaultLibrary);
  if (Decl->isDeprecated())
    Tok.addModifier(HighlightingModifier::Deprecated);
  if (isa<CXXConstructorDecl>(Decl))
    Tok.addModifier(HighlightingModifier::ConstructorOrDestructor);
  return Decl;
}

/// Produces highlightings, which are not captured by findExplicitReferences,
/// e.g. highlights dependent names and 'auto' as the underlying type.
class CollectExtraHighlightings
    : public RecursiveASTVisitor<CollectExtraHighlightings> {
  using Base = RecursiveASTVisitor<CollectExtraHighlightings>;

public:
  CollectExtraHighlightings(HighlightingsBuilder &H) : H(H) {}

  bool VisitCXXConstructExpr(CXXConstructExpr *E) {
    highlightMutableReferenceArguments(E->getConstructor(),
                                       {E->getArgs(), E->getNumArgs()});

    return true;
  }

  bool TraverseConstructorInitializer(CXXCtorInitializer *Init) {
    if (Init->isMemberInitializer())
      if (auto *Member = Init->getMember())
        highlightMutableReferenceArgument(Member->getType(), Init->getInit());
    return Base::TraverseConstructorInitializer(Init);
  }

  bool TraverseTypeConstraint(const TypeConstraint *C) {
    if (auto *Args = C->getTemplateArgsAsWritten())
      H.addAngleBracketTokens(Args->getLAngleLoc(), Args->getRAngleLoc());
    return Base::TraverseTypeConstraint(C);
  }

  bool VisitPredefinedExpr(PredefinedExpr *E) {
    H.addToken(E->getLocation(), HighlightingKind::LocalVariable)
        .addModifier(HighlightingModifier::Static)
        .addModifier(HighlightingModifier::Readonly)
        .addModifier(HighlightingModifier::FunctionScope);
    return true;
  }

  bool VisitConceptSpecializationExpr(ConceptSpecializationExpr *E) {
    if (auto *Args = E->getTemplateArgsAsWritten())
      H.addAngleBracketTokens(Args->getLAngleLoc(), Args->getRAngleLoc());
    return true;
  }

  bool VisitTemplateDecl(TemplateDecl *D) {
    if (auto *TPL = D->getTemplateParameters())
      H.addAngleBracketTokens(TPL->getLAngleLoc(), TPL->getRAngleLoc());
    return true;
  }

  bool VisitTagDecl(TagDecl *D) {
    for (unsigned i = 0; i < D->getNumTemplateParameterLists(); ++i) {
      if (auto *TPL = D->getTemplateParameterList(i))
        H.addAngleBracketTokens(TPL->getLAngleLoc(), TPL->getRAngleLoc());
    }
    return true;
  }

  bool
  VisitClassTemplateSpecializationDecl(ClassTemplateSpecializationDecl *D) {
    if (auto *Args = D->getTemplateArgsAsWritten())
      H.addAngleBracketTokens(Args->getLAngleLoc(), Args->getRAngleLoc());
    return true;
  }

  bool VisitClassTemplatePartialSpecializationDecl(
      ClassTemplatePartialSpecializationDecl *D) {
    if (auto *TPL = D->getTemplateParameters())
      H.addAngleBracketTokens(TPL->getLAngleLoc(), TPL->getRAngleLoc());
    return true;
  }

  bool VisitVarTemplateSpecializationDecl(VarTemplateSpecializationDecl *D) {
    if (auto *Args = D->getTemplateArgsAsWritten())
      H.addAngleBracketTokens(Args->getLAngleLoc(), Args->getRAngleLoc());
    return true;
  }

  bool VisitVarTemplatePartialSpecializationDecl(
      VarTemplatePartialSpecializationDecl *D) {
    if (auto *TPL = D->getTemplateParameters())
      H.addAngleBracketTokens(TPL->getLAngleLoc(), TPL->getRAngleLoc());
    return true;
  }

  bool VisitDeclRefExpr(DeclRefExpr *E) {
    H.addAngleBracketTokens(E->getLAngleLoc(), E->getRAngleLoc());
    return true;
  }
  bool VisitMemberExpr(MemberExpr *E) {
    H.addAngleBracketTokens(E->getLAngleLoc(), E->getRAngleLoc());
    return true;
  }

  bool VisitFunctionDecl(FunctionDecl *D) {
    if (D->isOverloadedOperator()) {
      const auto AddOpDeclToken = [&](SourceLocation Loc) {
        auto &Token = H.addToken(Loc, HighlightingKind::Operator)
                          .addModifier(HighlightingModifier::Declaration);
        if (D->isThisDeclarationADefinition())
          Token.addModifier(HighlightingModifier::Definition);
      };
      const auto Range = D->getNameInfo().getCXXOperatorNameRange();
      AddOpDeclToken(Range.getBegin());
      const auto Kind = D->getOverloadedOperator();
      if (Kind == OO_Call || Kind == OO_Subscript)
        AddOpDeclToken(Range.getEnd());
    }
    if (auto *Args = D->getTemplateSpecializationArgsAsWritten())
      H.addAngleBracketTokens(Args->getLAngleLoc(), Args->getRAngleLoc());
    return true;
  }

  bool VisitCXXOperatorCallExpr(CXXOperatorCallExpr *E) {
    const auto AddOpToken = [&](SourceLocation Loc) {
      H.addToken(Loc, HighlightingKind::Operator)
          .addModifier(HighlightingModifier::UserDefined);
    };
    AddOpToken(E->getOperatorLoc());
    const auto Kind = E->getOperator();
    if (Kind == OO_Call || Kind == OO_Subscript) {
      if (auto *Callee = E->getCallee())
        AddOpToken(Callee->getBeginLoc());
    }
    return true;
  }

  bool VisitUnaryOperator(UnaryOperator *Op) {
    auto &Token = H.addToken(Op->getOperatorLoc(), HighlightingKind::Operator);
    if (Op->getSubExpr()->isTypeDependent())
      Token.addModifier(HighlightingModifier::UserDefined);
    return true;
  }

  bool VisitBinaryOperator(BinaryOperator *Op) {
    auto &Token = H.addToken(Op->getOperatorLoc(), HighlightingKind::Operator);
    if (Op->getLHS()->isTypeDependent() || Op->getRHS()->isTypeDependent())
      Token.addModifier(HighlightingModifier::UserDefined);
    return true;
  }

  // An editor's grammar does not know these keywords: `match` is one only
  // here, and `case` begins a label everywhere else.
  bool VisitMatchSelectExpr(MatchSelectExpr *E) {
    H.addToken(E->getMatchLoc(), HighlightingKind::Keyword);
    return true;
  }

  // (The location of a case condition is that of its `case`.)
  bool VisitMatchTestExpr(MatchTestExpr *E) {
    H.addToken(E->getMatchLoc(), HighlightingKind::Keyword);
    if (!isa<CaseConditionExpr>(E))
      if (const syntax::Token *Case =
              H.getTokenBefore(E->getPattern()->getBeginLoc());
          Case && Case->kind() == tok::kw_case)
        H.addToken(Case->location(), HighlightingKind::Keyword);
    return true;
  }

  bool VisitConditionalOperator(ConditionalOperator *Op) {
    H.addToken(Op->getQuestionLoc(), HighlightingKind::Operator);
    H.addToken(Op->getColonLoc(), HighlightingKind::Operator);
    return true;
  }

  bool VisitCXXNewExpr(CXXNewExpr *E) {
    auto &Token = H.addToken(E->getBeginLoc(), HighlightingKind::Operator);
    if (isa_and_present<CXXMethodDecl>(E->getOperatorNew()))
      Token.addModifier(HighlightingModifier::UserDefined);
    return true;
  }

  bool VisitCXXDeleteExpr(CXXDeleteExpr *E) {
    auto &Token = H.addToken(E->getBeginLoc(), HighlightingKind::Operator);
    if (isa_and_present<CXXMethodDecl>(E->getOperatorDelete()))
      Token.addModifier(HighlightingModifier::UserDefined);
    return true;
  }

  bool VisitCXXNamedCastExpr(CXXNamedCastExpr *E) {
    const auto &B = E->getAngleBrackets();
    H.addAngleBracketTokens(B.getBegin(), B.getEnd());
    return true;
  }

  bool VisitCallExpr(CallExpr *E) {
    // Highlighting parameters passed by non-const reference does not really
    // make sense for literals...
    if (isa<UserDefinedLiteral>(E))
      return true;

    // FIXME: consider highlighting parameters of some other overloaded
    // operators as well
    llvm::ArrayRef<const Expr *> Args = {E->getArgs(), E->getNumArgs()};
    if (auto *CallOp = dyn_cast<CXXOperatorCallExpr>(E)) {
      switch (CallOp->getOperator()) {
      case OO_Call:
      case OO_Subscript:
        Args = Args.drop_front(); // Drop object parameter
        break;
      default:
        return true;
      }
    }

    highlightMutableReferenceArguments(
        dyn_cast_or_null<FunctionDecl>(E->getCalleeDecl()), Args);

    return true;
  }

  void highlightMutableReferenceArgument(QualType T, const Expr *Arg) {
    if (!Arg)
      return;

    // Is this parameter passed by non-const pointer or reference?
    // FIXME The condition T->idDependentType() could be relaxed a bit,
    // e.g. std::vector<T>& is dependent but we would want to highlight it
    bool IsRef = T->isLValueReferenceType();
    bool IsPtr = T->isPointerType();
    if ((!IsRef && !IsPtr) || T->getPointeeType().isConstQualified() ||
        T->isDependentType()) {
      return;
    }

    std::optional<SourceLocation> Location;

    // FIXME Add "unwrapping" for ArraySubscriptExpr,
    //  e.g. highlight `a` in `a[i]`
    // FIXME Handle dependent expression types
    if (auto *IC = dyn_cast<ImplicitCastExpr>(Arg))
      Arg = IC->getSubExprAsWritten();
    if (auto *UO = dyn_cast<UnaryOperator>(Arg)) {
      if (UO->getOpcode() == UO_AddrOf)
        Arg = UO->getSubExpr();
    }
    if (auto *DR = dyn_cast<DeclRefExpr>(Arg))
      Location = DR->getLocation();
    else if (auto *M = dyn_cast<MemberExpr>(Arg))
      Location = M->getMemberLoc();

    if (Location)
      H.addExtraModifier(*Location,
                         IsRef ? HighlightingModifier::UsedAsMutableReference
                               : HighlightingModifier::UsedAsMutablePointer);
  }

  void
  highlightMutableReferenceArguments(const FunctionDecl *FD,
                                     llvm::ArrayRef<const Expr *const> Args) {
    if (!FD)
      return;

    if (auto *ProtoType = FD->getType()->getAs<FunctionProtoType>()) {
      // Iterate over the types of the function parameters.
      // If any of them are non-const reference paramteres, add it as a
      // highlighting modifier to the corresponding expression
      for (size_t I = 0;
           I < std::min(size_t(ProtoType->getNumParams()), Args.size()); ++I) {
        highlightMutableReferenceArgument(ProtoType->getParamType(I), Args[I]);
      }
    }
  }

  bool VisitDecltypeTypeLoc(DecltypeTypeLoc L) {
    if (auto K = kindForType(L.getTypePtr(), H.getResolver())) {
      auto &Tok = H.addToken(L.getBeginLoc(), *K)
                      .addModifier(HighlightingModifier::Deduced);
      if (auto Mod = scopeModifier(L.getTypePtr()))
        Tok.addModifier(*Mod);
      if (isDefaultLibrary(L.getTypePtr()))
        Tok.addModifier(HighlightingModifier::DefaultLibrary);
    }
    return true;
  }

  bool VisitCXXDestructorDecl(CXXDestructorDecl *D) {
    if (isMemberAtClassName(D))
      return true;
    if (auto *TI = D->getNameInfo().getNamedTypeInfo()) {
      SourceLocation Loc = TI->getTypeLoc().getBeginLoc();
      H.addExtraModifier(Loc, HighlightingModifier::ConstructorOrDestructor);
      H.addExtraModifier(Loc, HighlightingModifier::Declaration);
      if (D->isThisDeclarationADefinition())
        H.addExtraModifier(Loc, HighlightingModifier::Definition);
    }
    return true;
  }

  bool VisitCXXMemberCallExpr(CXXMemberCallExpr *CE) {
    // getMethodDecl can return nullptr with member pointers, e.g.
    // `(foo.*pointer_to_member_fun)(arg);`
    if (auto *D = CE->getMethodDecl()) {
      if (isa<CXXDestructorDecl>(D)) {
        if (auto *ME = dyn_cast<MemberExpr>(CE->getCallee())) {
          if (auto *TI = ME->getMemberNameInfo().getNamedTypeInfo()) {
            H.addExtraModifier(TI->getTypeLoc().getBeginLoc(),
                               HighlightingModifier::ConstructorOrDestructor);
          }
        }
      } else if (D->isOverloadedOperator()) {
        if (auto *ME = dyn_cast<MemberExpr>(CE->getCallee()))
          H.addToken(
               ME->getMemberNameInfo().getCXXOperatorNameRange().getBegin(),
               HighlightingKind::Operator)
              .addModifier(HighlightingModifier::UserDefined);
      }
    }
    return true;
  }

  bool VisitDeclaratorDecl(DeclaratorDecl *D) {
    for (unsigned i = 0; i < D->getNumTemplateParameterLists(); ++i) {
      if (auto *TPL = D->getTemplateParameterList(i))
        H.addAngleBracketTokens(TPL->getLAngleLoc(), TPL->getRAngleLoc());
    }
    auto *AT = D->getType()->getContainedAutoType();
    if (!AT)
      return true;
    auto K =
        kindForType(AT->getDeducedType().getTypePtrOrNull(), H.getResolver());
    if (!K)
      return true;
    auto *TSI = D->getTypeSourceInfo();
    if (!TSI)
      return true;
    SourceLocation StartLoc =
        TSI->getTypeLoc().getContainedAutoTypeLoc().getNameLoc();
    // The AutoType may not have a corresponding token, e.g. in the case of
    // init-captures. In this case, StartLoc overlaps with the location
    // of the decl itself, and producing a token for the type here would result
    // in both it and the token for the decl being dropped due to conflict.
    if (StartLoc == D->getLocation())
      return true;

    auto &Tok =
        H.addToken(StartLoc, *K).addModifier(HighlightingModifier::Deduced);
    const Type *Deduced = AT->getDeducedType().getTypePtrOrNull();
    if (auto Mod = scopeModifier(Deduced))
      Tok.addModifier(*Mod);
    if (isDefaultLibrary(Deduced))
      Tok.addModifier(HighlightingModifier::DefaultLibrary);
    return true;
  }

  // We handle objective-C selectors specially, because one reference can
  // cover several non-contiguous tokens.
  void highlightObjCSelector(const ArrayRef<SourceLocation> &Locs, bool Decl,
                             bool Def, bool Class, bool DefaultLibrary) {
    HighlightingKind Kind =
        Class ? HighlightingKind::StaticMethod : HighlightingKind::Method;
    for (SourceLocation Part : Locs) {
      auto &Tok =
          H.addToken(Part, Kind).addModifier(HighlightingModifier::ClassScope);
      if (Decl)
        Tok.addModifier(HighlightingModifier::Declaration);
      if (Def)
        Tok.addModifier(HighlightingModifier::Definition);
      if (Class)
        Tok.addModifier(HighlightingModifier::Static);
      if (DefaultLibrary)
        Tok.addModifier(HighlightingModifier::DefaultLibrary);
    }
  }

  bool VisitObjCMethodDecl(ObjCMethodDecl *OMD) {
    llvm::SmallVector<SourceLocation> Locs;
    OMD->getSelectorLocs(Locs);
    highlightObjCSelector(Locs, /*Decl=*/true,
                          OMD->isThisDeclarationADefinition(),
                          OMD->isClassMethod(), isDefaultLibrary(OMD));
    return true;
  }

  bool VisitObjCMessageExpr(ObjCMessageExpr *OME) {
    llvm::SmallVector<SourceLocation> Locs;
    OME->getSelectorLocs(Locs);
    bool DefaultLibrary = false;
    if (ObjCMethodDecl *OMD = OME->getMethodDecl())
      DefaultLibrary = isDefaultLibrary(OMD);
    highlightObjCSelector(Locs, /*Decl=*/false, /*Def=*/false,
                          OME->isClassMessage(), DefaultLibrary);
    return true;
  }

  // Objective-C allows you to use property syntax `self.prop` as sugar for
  // `[self prop]` and `[self setProp:]` when there's no explicit `@property`
  // for `prop` as well as for class properties. We treat this like a property
  // even though semantically it's equivalent to a method expression.
  void highlightObjCImplicitPropertyRef(const ObjCMethodDecl *OMD,
                                        SourceLocation Loc) {
    auto &Tok = H.addToken(Loc, HighlightingKind::Field)
                    .addModifier(HighlightingModifier::ClassScope);
    if (OMD->isClassMethod())
      Tok.addModifier(HighlightingModifier::Static);
    if (isDefaultLibrary(OMD))
      Tok.addModifier(HighlightingModifier::DefaultLibrary);
  }

  bool VisitObjCPropertyRefExpr(ObjCPropertyRefExpr *OPRE) {
    // We need to handle implicit properties here since they will appear to
    // reference `ObjCMethodDecl` via an implicit `ObjCMessageExpr`, so normal
    // highlighting will not work.
    if (!OPRE->isImplicitProperty())
      return true;
    // A single property expr can reference both a getter and setter, but we can
    // only provide a single semantic token, so prefer the getter. In most cases
    // the end result should be the same, although it's technically possible
    // that the user defines a setter for a system SDK.
    if (OPRE->isMessagingGetter()) {
      highlightObjCImplicitPropertyRef(OPRE->getImplicitPropertyGetter(),
                                       OPRE->getLocation());
      return true;
    }
    if (OPRE->isMessagingSetter()) {
      highlightObjCImplicitPropertyRef(OPRE->getImplicitPropertySetter(),
                                       OPRE->getLocation());
    }
    return true;
  }

  bool VisitOverloadExpr(OverloadExpr *E) {
    H.addAngleBracketTokens(E->getLAngleLoc(), E->getRAngleLoc());
    if (!E->decls().empty())
      return true; // handled by findExplicitReferences.
    auto &Tok = H.addToken(E->getNameLoc(), HighlightingKind::Unknown)
                    .addModifier(HighlightingModifier::DependentName);
    if (llvm::isa<UnresolvedMemberExpr>(E))
      Tok.addModifier(HighlightingModifier::ClassScope);
    // other case is UnresolvedLookupExpr, scope is unknown.
    return true;
  }

  // The identifiers a token sequence literal ^^{ ... } holds are text, not yet
  // names: nothing binds them until the sequence is injected. They are shown
  // like other names that cannot be resolved here (dependent names). The
  // interpolated expressions \(...) are ordinary expressions of the AST.
  bool VisitCXXTokenSequenceExpr(CXXTokenSequenceExpr *E) {
    APValue Value = E->getValue();
    for (const Token &T : Value.getTokenSequence()) {
      if (!T.is(tok::identifier))
        continue;
      const auto *Resolution = H.getQuoteTokenTable().lookup(
          T.getLocation(), H.getSourceManager());
      if (Resolution && Resolution->Expansions && !Resolution->Ambiguous &&
          !Resolution->Targets.empty()) {
        for (const auto &Target : Resolution->Targets)
          addResolvedQuoteToken(H, T.getLocation(), Target);
        continue;
      }
      H.addToken(T.getLocation(), HighlightingKind::Unknown)
          .addModifier(HighlightingModifier::DependentName);
    }
    return true;
  }

  bool VisitCXXDependentScopeMemberExpr(CXXDependentScopeMemberExpr *E) {
    H.addToken(E->getMemberNameInfo().getLoc(), HighlightingKind::Unknown)
        .addModifier(HighlightingModifier::DependentName)
        .addModifier(HighlightingModifier::ClassScope);
    H.addAngleBracketTokens(E->getLAngleLoc(), E->getRAngleLoc());
    return true;
  }

  bool VisitDependentScopeDeclRefExpr(DependentScopeDeclRefExpr *E) {
    H.addToken(E->getNameInfo().getLoc(), HighlightingKind::Unknown)
        .addModifier(HighlightingModifier::DependentName)
        .addModifier(HighlightingModifier::ClassScope);
    H.addAngleBracketTokens(E->getLAngleLoc(), E->getRAngleLoc());
    return true;
  }

  bool VisitAttr(Attr *A) {
    switch (A->getKind()) {
    case attr::Override:
    case attr::Final:
      H.addToken(A->getLocation(), HighlightingKind::Modifier);
      break;
    default:
      break;
    }
    return true;
  }

  bool VisitDependentNameTypeLoc(DependentNameTypeLoc L) {
    H.addToken(L.getNameLoc(), HighlightingKind::Type)
        .addModifier(HighlightingModifier::DependentName)
        .addModifier(HighlightingModifier::ClassScope);
    return true;
  }

  bool VisitTemplateSpecializationTypeLoc(TemplateSpecializationTypeLoc L) {
    if (!L.getTypePtr()->getTemplateName().getAsTemplateDecl(
            /*IgnoreDeduced=*/true))
      H.addToken(L.getTemplateNameLoc(), HighlightingKind::Type)
          .addModifier(HighlightingModifier::DependentName)
          .addModifier(HighlightingModifier::ClassScope);
    H.addAngleBracketTokens(L.getLAngleLoc(), L.getRAngleLoc());
    return true;
  }

  bool TraverseTemplateArgumentLoc(TemplateArgumentLoc L) {
    // Handle template template arguments only (other arguments are handled by
    // their Expr, TypeLoc etc values).
    if (L.getArgument().getKind() != TemplateArgument::Template &&
        L.getArgument().getKind() != TemplateArgument::TemplateExpansion)
      return RecursiveASTVisitor::TraverseTemplateArgumentLoc(L);

    TemplateName N = L.getArgument().getAsTemplateOrTemplatePattern();
    switch (N.getKind()) {
    case TemplateName::OverloadedTemplate:
      // Template template params must always be class templates.
      // Don't bother to try to work out the scope here.
      H.addToken(L.getTemplateNameLoc(), HighlightingKind::Class);
      break;
    case TemplateName::DependentTemplate:
    case TemplateName::AssumedTemplate:
      H.addToken(L.getTemplateNameLoc(), HighlightingKind::Class)
          .addModifier(HighlightingModifier::DependentName);
      break;
    case TemplateName::Template:
    case TemplateName::QualifiedTemplate:
    case TemplateName::SubstTemplateTemplateParm:
    case TemplateName::SubstTemplateTemplateParmPack:
    case TemplateName::UsingTemplate:
    case TemplateName::DeducedTemplate:
    case TemplateName::PackIndexingTemplate:
      // Names that could be resolved to a TemplateDecl are handled elsewhere.
      break;
    }
    return RecursiveASTVisitor::TraverseTemplateArgumentLoc(L);
  }

private:
  HighlightingsBuilder &H;
};

/// Adds the token for a reference to, or a declaration of, \p R.Targets.
/// \p OnName is told the kind and the modifiers that the references to a
/// declaration have.
void highlightReference(
    HighlightingsBuilder &Builder, const ReferenceLoc &R,
    llvm::function_ref<void(const NamedDecl *, HighlightingKind, uint32_t)>
        OnName) {
  for (const NamedDecl *Decl : R.Targets) {
    if (!canHighlightName(Decl->getDeclName()))
      continue;
    // Nobody wrote the name of a variable that stands for something else: the
    // element of `for (case P : range)` is at the `case`.
    if (isa<VarDecl>(Decl) && Decl->isImplicit())
      continue;
    // The class owns the token, not the constructor declared at it.
    if (R.IsDecl && isMemberAtClassName(Decl))
      continue;
    auto Kind = kindForDecl(Decl, Builder.getResolver());
    if (!Kind)
      continue;
    auto &Tok = Builder.addToken(R.NameLoc, *Kind);

    HighlightingToken Modifiers;
    Decl = addDeclModifiers(Modifiers, Decl);
    Tok.Modifiers |= Modifiers.Modifiers;
    if (OnName)
      OnName(Decl, *Kind, Modifiers.Modifiers);
    if (R.IsDecl) {
      // Do not treat an UnresolvedUsingValueDecl as a declaration.
      // It's more common to think of it as a reference to the
      // underlying declaration.
      if (!isa<UnresolvedUsingValueDecl>(Decl))
        Tok.addModifier(HighlightingModifier::Declaration);
      if (isUniqueDefinition(Decl))
        Tok.addModifier(HighlightingModifier::Definition);
    }
  }
}

/// Adds the tokens for the macros that the main file refers to, if \p Accept.
void addMacroTokens(HighlightingsBuilder &Builder, const ParsedAST &AST,
                    llvm::function_ref<bool(const MacroOccurrence &)> Accept) {
  const SourceManager &SM = AST.getSourceManager();
  auto AddMacro = [&](const MacroOccurrence &M) {
    if (!Accept(M))
      return;
    auto &T = Builder.addToken(M.toRange(SM), HighlightingKind::Macro);
    T.addModifier(HighlightingModifier::GlobalScope);
    if (M.IsDefinition)
      T.addModifier(HighlightingModifier::Declaration);
  };
  for (const auto &SIDToRefs : AST.getMacros().MacroRefs)
    for (const auto &M : SIDToRefs.second)
      AddMacro(M);
  for (const auto &M : AST.getMacros().UnknownMacros)
    AddMacro(M);
}

//===----------------------------------------------------------------------===//
// Doc comments and the code snippets in them.
//
// rust-analyzer highlights doc comments (and the fenced code blocks in them),
// and so does clangd. Every line of a doc comment (`///` but not `////`, `//!`,
// `/** */` but not `/***`, `/*! */`) is one `Comment` token with the
// `Documentation` modifier, from the comment marker to the end of the text of
// the line. The code in a fenced code block is lexed and carries `Injected`.
//===----------------------------------------------------------------------===//

/// One line of a doc comment. All offsets are into the main file.
struct DocLine {
  enum class Role : uint8_t {
    /// Text.
    Prose,
    /// A fence delimiter, or a line in a block that is not highlighted.
    Verbatim,
    /// A line in a code block that is highlighted.
    Code,
  };
  /// The token of the line begins here: at the comment marker on the first
  /// line of a comment, at the start of the line on the others.
  unsigned Begin;
  /// The token of the line ends here: at the end of the line, or after the
  /// closing `*/` of a block comment.
  unsigned End;
  /// The text of the line begins here: after the marker and the space that
  /// follows it, or after the `*` of a continuation line of a block comment.
  unsigned PrefixEnd;
  /// The text of the line ends here: at End, or before the closing `*/`.
  unsigned ContentEnd;
  /// The line is a continuation line of a block comment that starts with `*`.
  bool Star = false;
  Role R = Role::Prose;
};

/// The doc comments that are adjacent: a run of `///` (or `//!`) lines, or one
/// `/** */` (or `/*! */`) comment.
struct DocBlock {
  std::vector<DocLine> Lines;
  /// `//!` and `/*!` document the enclosing scope, the others the next
  /// declaration.
  bool Inner = false;
  /// A run of `///` lines (rather than one block comment).
  bool LineRun = false;
  /// Where the last comment of the block ends.
  unsigned End = 0;
};

bool isHSpace(char C) { return C == ' ' || C == '\t'; }

/// Whether the text of a comment is a doc comment of one of the forms above.
bool isDocComment(llvm::StringRef Text, bool &Block, bool &Inner) {
  Block = false;
  Inner = false;
  if (Text.starts_with("///"))
    return Text.size() == 3 || Text[3] != '/';
  if (Text.starts_with("//!")) {
    Inner = true;
    return true;
  }
  Block = true;
  if (Text.starts_with("/**"))
    return Text.size() == 3 || (Text[3] != '*' && Text != "/**/");
  if (Text.starts_with("/*!")) {
    Inner = true;
    return true;
  }
  return false;
}

/// Splits one doc comment into lines and appends them to \p B.
void appendDocLines(DocBlock &B, llvm::StringRef Code, unsigned Begin,
                    unsigned End, bool Block) {
  const bool Terminated = Block && End - Begin >= 5 &&
                          Code.substr(Begin, End - Begin).ends_with("*/");
  unsigned LineBegin = Begin;
  for (bool First = true;; First = false) {
    size_t NL = Code.substr(LineBegin, End - LineBegin).find('\n');
    const bool Last = NL == llvm::StringRef::npos;
    unsigned LineEnd = Last ? End : LineBegin + NL;
    if (!Last && LineEnd > LineBegin && Code[LineEnd - 1] == '\r')
      --LineEnd;

    DocLine L;
    L.Begin = LineBegin;
    L.End = LineEnd;
    L.ContentEnd = Last && Terminated ? LineEnd - 2 : LineEnd;
    unsigned P;
    if (First) {
      P = Begin + 3; // The marker.
      if (P < L.ContentEnd && Code[P] == ' ')
        ++P;
    } else {
      P = LineBegin;
      while (P < L.ContentEnd && isHSpace(Code[P]))
        ++P;
      if (Block && P < L.ContentEnd && Code[P] == '*') {
        ++P;
        L.Star = true;
      }
    }
    L.PrefixEnd = std::min(P, L.ContentEnd);
    B.Lines.push_back(L);

    if (Last)
      break;
    LineBegin += NL + 1;
  }
}

/// Whether \p Gap is what separates two comments on adjacent lines.
bool isLineBreak(llvm::StringRef Gap) {
  Gap.consume_front("\r");
  return Gap.consume_front("\n") && Gap.find_first_not_of(" \t") == Gap.npos;
}

/// All the doc comments of the file, as blocks.
std::vector<DocBlock> collectDocBlocks(const SourceManager &SM, FileID FID,
                                       llvm::StringRef Code,
                                       const LangOptions &LangOpts) {
  std::vector<DocBlock> Blocks;
  Lexer Lex(FID, SM.getBufferOrFake(FID), SM, LangOpts);
  Lex.SetCommentRetentionState(true);
  Token Tok;
  for (bool Done = false; !Done;) {
    Done = Lex.LexFromRawLexer(Tok);
    if (Tok.is(tok::eof))
      break;
    if (Tok.isNot(tok::comment))
      continue;
    unsigned Begin = SM.getFileOffset(Tok.getLocation());
    unsigned End = Begin + Tok.getLength();
    bool Block, Inner;
    if (!isDocComment(Code.substr(Begin, End - Begin), Block, Inner))
      continue;
    if (!Block && !Blocks.empty() && Blocks.back().LineRun &&
        Blocks.back().Inner == Inner &&
        isLineBreak(
            Code.substr(Blocks.back().End, Begin - Blocks.back().End))) {
      // The next line of the run.
    } else {
      Blocks.emplace_back();
      Blocks.back().Inner = Inner;
      Blocks.back().LineRun = !Block;
    }
    appendDocLines(Blocks.back(), Code, Begin, End, Block);
    Blocks.back().End = End;
  }
  return Blocks;
}

/// Whether a fenced code block with this info string holds C or C++ (or
/// something close to it), as opposed to a language we cannot highlight or
/// output of a program. Like in rustdoc, the language may be followed by
/// attributes ("cpp,ignore"), and an empty info string is the host language.
bool isHostLanguageFence(const CodeFenceOpen &Open) {
  if (Open.Info.empty())
    return true;
  llvm::StringRef Lang = Open.Lang;
  Lang.consume_front(".");
  std::string Lower = Lang.lower();
  static const llvm::StringSet<> Accepted = {
      "c",   "cpp", "c++",  "cxx",    "cc",     "hpp",
      "hxx", "h",   "objc", "objcpp", "objc++", "cuda"};
  return Accepted.contains(Lower);
}

/// Decides for every line of the block whether it is text, a fence (or a line
/// in a fenced block that stays unhighlighted) or code to highlight.
void classifyDocLines(DocBlock &B, llvm::StringRef Code) {
  bool InFence = false;
  bool Highlight = false;
  std::string Fence;
  // After an empty line (or at the start) a line that is indented by 4 is an
  // indented code block, which goes on until a line that is not indented.
  bool AfterBlank = true;
  bool InIndentedCode = false;
  for (DocLine &L : B.Lines) {
    llvm::StringRef Content = Code.slice(L.PrefixEnd, L.ContentEnd);
    if (InFence) {
      if (isCodeFenceClose(Content, Fence)) {
        InFence = false;
        AfterBlank = true;
        L.R = DocLine::Role::Verbatim;
      } else {
        L.R = Highlight ? DocLine::Role::Code : DocLine::Role::Verbatim;
      }
      continue;
    }
    L.R = DocLine::Role::Prose;
    // Indented by 4 or more (not counting the space that conventionally
    // follows the marker): not a fence, but an indented code block.
    unsigned Indent = 0;
    for (char C : Content.take_while(isHSpace))
      Indent += C == '\t' ? 4 : 1;
    if (L.Star && Content.starts_with(" "))
      --Indent;
    const bool Blank = Content.trim().empty();
    if (Indent >= 4 && !Blank && (AfterBlank || InIndentedCode)) {
      L.R = DocLine::Role::Verbatim;
      InIndentedCode = true;
      AfterBlank = false;
      continue;
    }
    if (Blank) {
      AfterBlank = true;
    } else {
      AfterBlank = false;
      InIndentedCode = false;
    }
    if (Indent >= 4)
      continue;
    std::optional<CodeFenceOpen> Open = parseCodeFenceOpen(Content);
    // The info string of a fence made of backticks has none.
    if (!Open || (Open->Fence.starts_with("`") && Open->Info.contains('`')))
      continue;
    InFence = true;
    Fence = Open->Fence.str();
    Highlight = isHostLanguageFence(*Open);
    L.R = DocLine::Role::Verbatim;
  }
}

bool isPrimitiveKeyword(tok::TokenKind K) {
  switch (K) {
  case tok::kw_auto:
  case tok::kw_bool:
  case tok::kw__Bool:
  case tok::kw_char:
  case tok::kw_char8_t:
  case tok::kw_char16_t:
  case tok::kw_char32_t:
  case tok::kw_wchar_t:
  case tok::kw_short:
  case tok::kw_int:
  case tok::kw_long:
  case tok::kw_signed:
  case tok::kw_unsigned:
  case tok::kw_float:
  case tok::kw_double:
  case tok::kw_void:
  case tok::kw__Float16:
  case tok::kw___bf16:
  case tok::kw___float128:
  case tok::kw___int128:
  case tok::kw__BitInt:
  case tok::kw__Complex:
  case tok::kw_half:
    return true;
  default:
    return false;
  }
}

/// The identifier with this spelling, if the file knows it: it is in the table,
/// or in the preamble (those are loaded when they are looked for). Never
/// IdentifierTable::get(), that interns every name that it is asked about.
const IdentifierInfo *findIdentifier(const IdentifierTable &Identifiers,
                                     llvm::StringRef Name) {
  auto It = Identifiers.find(Name);
  if (It != Identifiers.end())
    return It->second;
  if (IdentifierInfoLookup *External =
          Identifiers.getExternalIdentifierLookup())
    return External->get(Name);
  return nullptr;
}

/// The kind of a word in a code snippet that is a keyword (or an alternative
/// token like `and`), or nullopt if it is a plain identifier.
std::optional<HighlightingKind>
kindForWord(llvm::StringRef Word, const IdentifierTable &Identifiers) {
  // Never IdentifierTable::get(), that interns every name of the snippets.
  auto It = Identifiers.find(Word);
  if (It == Identifiers.end())
    return std::nullopt;
  const IdentifierInfo *II = It->second;
  if (II->isCPlusPlusOperatorKeyword())
    return HighlightingKind::Operator;
  tok::TokenKind K = II->getTokenID();
  if (isPrimitiveKeyword(K))
    return HighlightingKind::Primitive;
  if (tok::getKeywordSpelling(K))
    return HighlightingKind::Keyword;
  return std::nullopt;
}

/// The kind of a token of a code snippet, except for identifiers. We do not
/// highlight brackets, `;` and `,`.
std::optional<HighlightingKind> kindForSnippetToken(tok::TokenKind K) {
  switch (K) {
  case tok::numeric_constant:
    return HighlightingKind::Number;
  case tok::char_constant:
  case tok::wide_char_constant:
  case tok::utf8_char_constant:
  case tok::utf16_char_constant:
  case tok::utf32_char_constant:
    return HighlightingKind::String;
  case tok::comment:
    return HighlightingKind::Comment;
  case tok::l_square:
  case tok::r_square:
  case tok::l_paren:
  case tok::r_paren:
  case tok::l_brace:
  case tok::r_brace:
  case tok::semi:
  case tok::comma:
  // Preprocessing directives are handled by the caller.
  case tok::hash:
  case tok::hashhash:
  case tok::hashat:
  case tok::at:
    return std::nullopt;
  default:
    if (tok::isStringLiteral(K))
      return HighlightingKind::String;
    if (tok::getPunctuatorSpelling(K))
      return HighlightingKind::Operator;
    return std::nullopt;
  }
}

/// A name in square brackets in the text of a doc comment that may refer to a
/// declaration, like rustdoc's intra-doc links: `[x]`, `` [`x`] ``,
/// `[text][x]`,
/// `[kind@x]`, `[f()]` and the qualified `[ns::Foo::bar]`.
struct DocLink {
  /// Where the link is in the file, from the opening to the closing bracket.
  unsigned Begin = 0, End = 0;
  /// The kind in `kind@x`: struct, class, enum, ...
  llvm::StringRef Kind;
  /// The names of the qualified name.
  llvm::SmallVector<llvm::StringRef, 4> Path;
  /// The name starts with `::`.
  bool Global = false;
};

bool isLinkKind(llvm::StringRef Kind) {
  static const llvm::StringSet<> Kinds = {
      "struct", "class", "enum", "union", "fn",    "function", "namespace",
      "macro",  "type",  "var",  "const", "field", "method",   "mod"};
  return Kinds.contains(Kind);
}

bool isIdentifier(llvm::StringRef Name) {
  return !Name.empty() && !llvm::isDigit(Name[0]) &&
         llvm::all_of(Name,
                      [](char C) { return llvm::isAlnum(C) || C == '_'; });
}

/// The longest name that a link can have (the name, with its scope, and the
/// backticks around it): a text between brackets that is longer is not looked
/// at, so that text with many brackets inside brackets stays fast.
constexpr size_t MaxDocLinkTargetLength = 512;

/// The code spans and the brackets of a line of a doc comment, found in one
/// pass, so that finding the links stays linear in the length of the line: what
/// a code span or a bracket does is looked up, and not scanned for to the end
/// of the line. That is quadratic (or worse) for many opening brackets and for
/// backticks that do not pair.
class DocLineMarkup {
public:
  explicit DocLineMarkup(llvm::StringRef Text) : Text(Text) {
    // The runs of backticks, by their length: where a code span can end.
    for (size_t I = 0; I < Text.size();) {
      if (Text[I] != '`') {
        ++I;
        continue;
      }
      size_t End = std::min(Text.find_first_not_of('`', I), Text.size());
      RunsByLength[End - I].push_back(I);
      I = End;
    }
    // The brackets that close one. As in Markdown, brackets in code spans and
    // escaped ones do not count.
    llvm::SmallVector<size_t, 16> Open;
    for (size_t I = 0; I < Text.size();) {
      const char C = Text[I];
      if (C == '\\') {
        I += 2;
        continue;
      }
      if (C == '`') {
        I = skipCodeSpan(I);
        continue;
      }
      if (C == '[')
        Open.push_back(I);
      else if (C == ']' && !Open.empty())
        Closing[Open.pop_back_val()] = I;
      ++I;
    }
  }

  /// The index after the code span (backticks, text and as many backticks) at
  /// Text[I], or after its opening backticks if it is not closed.
  size_t skipCodeSpan(size_t I) const {
    const size_t Open =
        std::min(Text.find_first_not_of('`', I), Text.size()) - I;
    auto Runs = RunsByLength.find(Open);
    if (Runs != RunsByLength.end()) {
      // The first run of that length after the opening one closes the span.
      auto Close = llvm::lower_bound(Runs->second, I + Open);
      if (Close != Runs->second.end())
        return *Close + Open;
    }
    return I + Open;
  }

  /// The index of the bracket that closes the one at Text[I], or npos.
  size_t closingBracket(size_t I) const {
    auto It = Closing.find(I);
    return It == Closing.end() ? llvm::StringRef::npos : It->second;
  }

private:
  const llvm::StringRef Text;
  llvm::DenseMap<size_t, llvm::SmallVector<size_t, 4>> RunsByLength;
  llvm::DenseMap<size_t, size_t> Closing;
};

/// Parses `x`, `` `x` ``, `kind@x`, `x()`, `a::b` and `::a` into L.
bool parseLinkTarget(llvm::StringRef Target, DocLink &L) {
  // Not a name, and no work for what encloses many brackets.
  if (Target.size() > MaxDocLinkTargetLength)
    return false;
  Target = Target.trim();
  size_t Ticks = Target.size() - Target.ltrim('`').size();
  if (Ticks) {
    if (Target.size() <= 2 * Ticks ||
        !Target.ends_with(Target.take_front(Ticks)))
      return false;
    Target = Target.drop_front(Ticks).drop_back(Ticks).trim();
  }
  size_t At = Target.find('@');
  if (At != llvm::StringRef::npos) {
    L.Kind = Target.take_front(At);
    Target = Target.drop_front(At + 1);
    if (!isLinkKind(L.Kind))
      return false;
  }
  Target.consume_back("()");
  L.Global = Target.consume_front("::");
  for (;;) {
    size_t Sep = Target.find("::");
    llvm::StringRef Name = Target.substr(0, Sep);
    if (!isIdentifier(Name))
      return false;
    L.Path.push_back(Name);
    if (Sep == llvm::StringRef::npos)
      return true;
    Target = Target.substr(Sep + 2);
  }
}

/// Finds the links in the text [Begin, End) of a line of a doc comment. This is
/// no Markdown parser, but it follows its rules where it matters: no links in
/// code spans and HTML tags, and not in the definition `[x]: url` of a link or
/// in `[text](url)` and images. The time it takes is linear in the length of
/// the line, and a line that is longer than MaxDocLinkLineLength has no links.
void findDocLinks(llvm::StringRef Code, unsigned Begin, unsigned End,
                  llvm::SmallVectorImpl<DocLink> &Links) {
  if (End - Begin > MaxDocLinkLineLength)
    return;
  llvm::StringRef Text = Code.slice(Begin, End);
  const DocLineMarkup Markup(Text);
  // Where the text of the line starts: `[x]: url` is a definition only there.
  const size_t Indent = Text.find_first_not_of(" \t\n\v\f\r");
  // No tag is closed after one that is not (searching again is quadratic).
  bool NoTagEnds = false;
  for (size_t I = 0; I < Text.size();) {
    const char C = Text[I];
    if (C == '\\') {
      I += 2;
      continue;
    }
    if (C == '`') {
      I = Markup.skipCodeSpan(I);
      continue;
    }
    if (C == '<' && !NoTagEnds && I + 1 < Text.size() &&
        (llvm::isAlpha(Text[I + 1]) || Text[I + 1] == '/' ||
         Text[I + 1] == '!')) {
      // An HTML tag or an autolink.
      size_t Close = Text.find('>', I);
      if (Close != llvm::StringRef::npos) {
        I = Close + 1;
        continue;
      }
      NoTagEnds = true;
    }
    if (C != '[' || (I > 0 && Text[I - 1] == '!')) {
      ++I;
      continue;
    }
    size_t Close = Markup.closingBracket(I);
    if (Close == llvm::StringRef::npos) {
      ++I;
      continue;
    }
    size_t After = Close + 1;
    if (After < Text.size() && Text[After] == '(') {
      ++I;
      continue;
    }
    if (After < Text.size() && Text[After] == ':' && Indent >= I) {
      // [x]: the definition of a reference.
      I = After;
      continue;
    }
    llvm::StringRef Target = Text.slice(I + 1, Close);
    if (After < Text.size() && Text[After] == '[') {
      // [text][x]
      size_t Close2 = Markup.closingBracket(After);
      if (Close2 != llvm::StringRef::npos) {
        llvm::StringRef Ref = Text.slice(After + 1, Close2);
        if (!Ref.trim().empty())
          Target = Ref;
        After = Close2 + 1;
      }
    }
    DocLink L;
    L.Begin = Begin + I;
    L.End = Begin + After;
    if (parseLinkTarget(Target, L)) {
      Links.push_back(std::move(L));
      I = After;
    } else {
      ++I;
    }
  }
}

bool isTagLinkKind(llvm::StringRef Kind) {
  return Kind == "struct" || Kind == "class" || Kind == "union" ||
         Kind == "enum";
}

/// Whether a declaration is what the `kind` of `kind@x` says.
bool isLinkKindOf(llvm::StringRef Kind, const NamedDecl *ND) {
  if (auto *USD = dyn_cast<UsingShadowDecl>(ND))
    ND = USD->getTargetDecl();
  if (auto *TD = dyn_cast<TemplateDecl>(ND))
    if (auto *Templated = TD->getTemplatedDecl())
      ND = Templated;
  if (Kind == "struct" || Kind == "class") {
    auto *RD = dyn_cast<RecordDecl>(ND);
    return RD && !RD->isUnion();
  }
  if (Kind == "union") {
    auto *RD = dyn_cast<RecordDecl>(ND);
    return RD && RD->isUnion();
  }
  if (Kind == "enum")
    return isa<EnumDecl>(ND);
  if (Kind == "fn" || Kind == "function")
    return isa<FunctionDecl>(ND);
  if (Kind == "method")
    return isa<CXXMethodDecl>(ND);
  if (Kind == "namespace" || Kind == "mod")
    return isa<NamespaceBaseDecl>(ND);
  if (Kind == "type")
    return isa<TypeDecl>(ND);
  if (Kind == "var")
    return isa<VarDecl>(ND);
  if (Kind == "const")
    return isa<VarDecl, EnumConstantDecl>(ND);
  if (Kind == "field")
    return isa<FieldDecl>(ND);
  return false;
}

/// The context that the name of a declaration stands for in a qualified name.
const DeclContext *scopeOfDecl(const NamedDecl *ND) {
  if (auto *USD = dyn_cast<UsingShadowDecl>(ND))
    ND = USD->getTargetDecl();
  if (auto *TD = dyn_cast<TemplateDecl>(ND))
    if (auto *Templated = TD->getTemplatedDecl())
      ND = Templated;
  if (auto *NS = dyn_cast<NamespaceBaseDecl>(ND))
    return NS->getNamespace();
  // The name of a class inside the class.
  if (auto *RD = dyn_cast<CXXRecordDecl>(ND))
    if (RD->isInjectedClassName())
      ND = cast<NamedDecl>(RD->getDeclContext());
  if (auto *TND = dyn_cast<TypedefNameDecl>(ND))
    if (auto *TD = TND->getUnderlyingType()->getAsTagDecl())
      ND = TD;
  if (auto *TD = dyn_cast<TagDecl>(ND))
    return TD->getDefinition();
  return nullptr;
}

/// What the references to a name in the main file have in common.
struct NameInfo {
  HighlightingKind Kind;
  uint32_t Modifiers;
  /// The references disagree about the kind of the name.
  bool Ambiguous = false;
};

/// A token that the analysis of a snippet found. Offsets are relative to the
/// start of the buffer of the snippet.
struct SnippetToken {
  unsigned Begin, End;
  HighlightingKind Kind;
  uint32_t Modifiers;

  bool operator==(const SnippetToken &Other) const {
    return Begin == Other.Begin && End == Other.End && Kind == Other.Kind &&
           Modifiers == Other.Modifiers;
  }
};

/// What the parse of the snippets of a file found: for each snippet (by its
/// number) the tokens of its code, or nothing if it was not analysed.
using SnippetAnalysis = std::vector<std::optional<std::vector<SnippetToken>>>;

/// Remembers the analysis of the snippets of the files, so that it does not run
/// again for text that it ran for already (the same version of the AST asked
/// for tokens twice, or the file was edited elsewhere and reverted), and so
/// that what it found for a code is known while the analysis of the text after
/// an edit has not run yet.
class SnippetAnalysisCache {
public:
  struct Entry {
    /// What the analysis was run for.
    std::string PreambleVersion;
    uint64_t Hash = 0;
    SnippetAnalysis Result;
    /// What it found, by the hash of the code of the snippet.
    std::map<uint64_t, std::vector<SnippetToken>> ByCode;
  };

  /// The analysis for exactly this preamble and text, if it has run.
  std::optional<SnippetAnalysis>
  lookup(llvm::StringRef File, llvm::StringRef PreambleVersion, uint64_t Hash) {
    std::lock_guard<std::mutex> Lock(Mu);
    auto It = Entries.find(File);
    if (It == Entries.end() || It->second.Hash != Hash ||
        It->second.PreambleVersion != PreambleVersion)
      return std::nullopt;
    return It->second.Result;
  }

  /// What the last analysis of the file found, for the text that it ran for.
  std::map<uint64_t, std::vector<SnippetToken>> known(llvm::StringRef File) {
    std::lock_guard<std::mutex> Lock(Mu);
    auto It = Entries.find(File);
    if (It == Entries.end())
      return {};
    return It->second.ByCode;
  }

  /// Returns whether what the analysis found is not what was known.
  bool store(llvm::StringRef File, Entry E) {
    std::lock_guard<std::mutex> Lock(Mu);
    // These are the files of a session, not of a project.
    if (Entries.size() >= 64 && !Entries.contains(File))
      Entries.clear();
    auto [It, Inserted] = Entries.try_emplace(File);
    const bool Changed =
        Inserted ? !E.ByCode.empty() : It->second.ByCode != E.ByCode;
    It->second = std::move(E);
    return Changed;
  }

private:
  std::mutex Mu;
  llvm::StringMap<Entry> Entries;
};

SnippetAnalysisCache &snippetAnalysisCache() {
  static SnippetAnalysisCache *Cache = new SnippetAnalysisCache;
  return *Cache;
}

/// The functions that hold the code of the snippets when it is analysed.
constexpr llvm::StringLiteral SnippetFunctionPrefix = "__clangd_doc_snippet_";

/// Where the code of a snippet is in the copy of the main file.
struct SnippetPlace {
  unsigned Begin, End;
  size_t Snippet;
  /// The hash of the code.
  uint64_t Code;
};

/// The place that holds [Begin, End) of the copy of the main file.
const SnippetPlace *placeOf(llvm::ArrayRef<SnippetPlace> Places, size_t Begin,
                            size_t End) {
  auto It = llvm::partition_point(
      Places, [&](const SnippetPlace &P) { return P.End <= Begin; });
  if (It == Places.end() || It->Begin > Begin || End > It->End)
    return nullptr;
  return &*It;
}

/// Adds the function with the code of a snippet that \p D is, or has inside of
/// it as a namespace.
void findSnippetFunctions(
    const Decl *D,
    llvm::SmallVectorImpl<std::pair<size_t, const FunctionDecl *>> &Out) {
  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    size_t Number;
    if (FD->getIdentifier()) {
      llvm::StringRef Name = FD->getName();
      if (Name.consume_front(SnippetFunctionPrefix) &&
          !Name.getAsInteger(10, Number))
        Out.push_back({Number, FD});
    }
  } else if (isa<NamespaceDecl, LinkageSpecDecl>(D)) {
    for (const Decl *Child : cast<DeclContext>(D)->decls())
      findSnippetFunctions(Child, Out);
  }
}

/// The analysis of the code of the snippets of a file: a copy of the main file
/// with the functions that hold the code, and what the parse of it needs. It
/// does not refer to the AST that it was made for, so that it can run later,
/// and on another thread.
struct SnippetJob {
  /// The inputs of the copy: what the main file was parsed with, and the text
  /// of the copy.
  ParseInputs Inputs;
  std::string File;
  std::shared_ptr<const PreambleData> Preamble;
  std::string PreambleVersion;
  bool CopyModuleFiles = false;
  /// Sorted by where they are.
  std::vector<SnippetPlace> Places;
  size_t NumSnippets = 0;
  /// The hash of the text of the copy.
  uint64_t Hash = 0;

  /// Parses the copy, and collects the tokens of the functions with the code.
  /// Nothing if it cannot be parsed.
  std::optional<SnippetAnalysis> analyse() const;

  /// Analyses, and remembers what was found. \p Changed is set to whether that
  /// is not what was known.
  SnippetAnalysis run(bool *Changed = nullptr) const {
    SnippetAnalysisCache::Entry E;
    E.PreambleVersion = PreambleVersion;
    E.Hash = Hash;
    if (auto Found = analyse())
      E.Result = std::move(*Found);
    else
      E.Result.resize(NumSnippets);
    for (const SnippetPlace &P : Places)
      if (P.Snippet < E.Result.size() && E.Result[P.Snippet])
        E.ByCode[P.Code] = *E.Result[P.Snippet];
    SnippetAnalysis Result = E.Result;
    const bool WasChanged = snippetAnalysisCache().store(File, std::move(E));
    if (Changed)
      *Changed = WasChanged;
    return Result;
  }
};

std::optional<SnippetAnalysis> SnippetJob::analyse() const {
  trace::Span Tracer("SnippetAST");
  ParseInputs I = Inputs;
  // Nothing that is for diagnostics.
  Config Cfg;
  Cfg.CompileFlags.CopyModuleFiles = CopyModuleFiles;
  Cfg.Diagnostics.SuppressAll = true;
  Cfg.Diagnostics.UnusedIncludes = Config::IncludesPolicy::None;
  Cfg.Diagnostics.MissingIncludes = Config::IncludesPolicy::None;
  WithContextValue WithCfg(Config::Key, std::move(Cfg));
  IgnoringDiagConsumer IgnoreDiags;
  auto CI = buildCompilerInvocation(I, IgnoreDiags);
  if (!CI)
    return std::nullopt;
  // The bodies of the functions of the file are not of interest, the ones of
  // the functions with the code are not skipped: they return `auto`.
  CI->getFrontendOpts().SkipFunctionBodies = true;
  auto Parsed = ParsedAST::build(File, I, std::move(CI), {}, Preamble);
  if (!Parsed)
    return std::nullopt;

  llvm::SmallVector<std::pair<size_t, const FunctionDecl *>> Functions;
  for (const Decl *D : Parsed->getLocalTopLevelDecls())
    findSnippetFunctions(D, Functions);

  // Every kind and modifier: the result is for any configuration.
  HighlightingFilter All;
  All.disableKind(HighlightingKind::InactiveCode);
  HighlightingsBuilder Builder(*Parsed, All);
  SnippetAnalysis Analysis(NumSnippets);
  for (auto [Number, FD] : Functions) {
    if (Number >= Analysis.size())
      continue;
    Analysis[Number].emplace();
    CollectExtraHighlightings(Builder).TraverseDecl(
        const_cast<FunctionDecl *>(FD));
    findExplicitReferences(
        FD, [&](ReferenceLoc R) { highlightReference(Builder, R, nullptr); },
        Parsed->getHeuristicResolver());
  }
  addMacroTokens(Builder, *Parsed, [&](const MacroOccurrence &M) {
    return placeOf(Places, M.StartOffset, M.EndOffset) != nullptr;
  });
  std::vector<HighlightingToken> Tokens = std::move(Builder).collect(*Parsed);

  // Their positions are the ones of the copy of the main file.
  const llvm::StringRef Text = Inputs.Contents;
  llvm::SmallVector<unsigned, 64> LineStarts = {0};
  for (unsigned Offset = 0; Offset < Text.size(); ++Offset)
    if (Text[Offset] == '\n')
      LineStarts.push_back(Offset + 1);
  auto OffsetOf = [&](Position P) -> std::optional<unsigned> {
    if (P.line < 0 || size_t(P.line) >= LineStarts.size())
      return std::nullopt;
    const unsigned Start = LineStarts[P.line];
    const unsigned Next = size_t(P.line) + 1 < LineStarts.size()
                              ? LineStarts[P.line + 1]
                              : unsigned(Text.size());
    auto Column =
        positionToOffset(Text.slice(Start, Next), Position{0, P.character});
    if (!Column) {
      llvm::consumeError(Column.takeError());
      return std::nullopt;
    }
    return Start + unsigned(*Column);
  };
  for (const HighlightingToken &T : Tokens) {
    if (T.R.start.line != T.R.end.line)
      continue;
    auto Begin = OffsetOf(T.R.start), End = OffsetOf(T.R.end);
    if (!Begin || !End)
      continue;
    const SnippetPlace *P = placeOf(Places, *Begin, *End);
    if (!P || !Analysis[P->Snippet])
      continue;
    auto &Out = *Analysis[P->Snippet];
    SnippetToken Tok{*Begin - P->Begin, *End - P->Begin, T.Kind, T.Modifiers};
    // The tokens are sorted, and do not overlap.
    if (!Out.empty() && Out.back().End > Tok.Begin)
      continue;
    Out.push_back(Tok);
  }
  return Analysis;
}

/// Produces the tokens of the doc comments of the main file.
class DocCommentTokens {
public:
  struct Options {
    /// Names in square brackets in the text are links.
    bool Links = true;
    /// The names in the code of snippets are looked up.
    bool Names = true;
    /// The code of snippets is parsed to find out what the names are.
    bool Parse = true;
  };

  /// \p Inputs are the ones that \p AST was built from, if the code of the
  /// snippets may be parsed. \p Deferred, if given, runs the parse later.
  DocCommentTokens(HighlightingsBuilder &H, ParsedAST &AST,
                   const ParseInputs *Inputs, DeferredSnippetAnalyses *Deferred,
                   Options Opts)
      : H(H), AST(AST), Inputs(Inputs), Deferred(Deferred),
        SM(AST.getSourceManager()), FID(SM.getMainFileID()),
        Code(SM.getBufferData(FID)), LangOpts(AST.getLangOpts()),
        PP(AST.getPreprocessor()), Identifiers(PP.getIdentifierTable()),
        Opts(Opts) {}

  /// A cheap test whether there could be any doc comment.
  bool hasDocComment() const {
    return Code.contains("///") || Code.contains("//!") ||
           Code.contains("/**") || Code.contains("/*!");
  }

  /// Finds the doc comments and analyses the code in them.
  void prepare() {
    if (!hasDocComment())
      return;
    Blocks = collectDocBlocks(SM, FID, Code, LangOpts);
    for (DocBlock &B : Blocks)
      classifyDocLines(B, Code);
    // The blocks do not change from here on: the snippets refer to their lines.
    for (const DocBlock &B : Blocks)
      for (size_t I = 0; I < B.Lines.size();) {
        if (B.Lines[I].R != DocLine::Role::Code) {
          ++I;
          continue;
        }
        size_t J = I;
        while (J < B.Lines.size() && B.Lines[J].R == DocLine::Role::Code)
          ++J;
        Snippets.push_back(
            makeSnippet(B, llvm::ArrayRef(B.Lines).slice(I, J - I)));
        I = J;
      }
    if (Opts.Names && Opts.Parse && Inputs && !Snippets.empty())
      parseSnippets();
  }

  /// Whether noteName() is of use: there is code in the doc comments whose
  /// names are looked up.
  bool wantsNames() const { return Opts.Names && !Snippets.empty(); }

  /// Tells what a name in the main file stands for, for those in the code of
  /// snippets that are not found by a lookup. The modifiers are the ones that
  /// every use of it has.
  void noteName(const NamedDecl *D, HighlightingKind Kind, uint32_t Modifiers) {
    const IdentifierInfo *II = D->getIdentifier();
    if (!II)
      return;
    auto [It, Inserted] =
        Names.try_emplace(II->getName(), NameInfo{Kind, Modifiers});
    if (Inserted)
      return;
    if (It->second.Kind != Kind)
      It->second.Ambiguous = true;
    else
      It->second.Modifiers &= Modifiers;
  }

  /// A link in a doc comment and what it refers to.
  struct ResolvedLink {
    /// Offsets in the main file.
    unsigned Begin, End;
    llvm::SmallVector<const NamedDecl *, 4> Decls;
  };

  /// Adds the links in doc comments that refer to declarations, and that touch
  /// [From, To] in the main file.
  void collectLinks(unsigned From, unsigned To,
                    std::vector<ResolvedLink> &Out) {
    if (!hasDocComment())
      return;
    Blocks = collectDocBlocks(SM, FID, Code, LangOpts);
    for (DocBlock &B : Blocks) {
      if (B.Lines.back().End < From || To < B.Lines.front().Begin)
        continue;
      classifyDocLines(B, Code);
      const DeclContext *Scope = nullptr;
      for (const DocLine &L : B.Lines) {
        if (L.R != DocLine::Role::Prose || L.End < From || To < L.Begin ||
            !Code.slice(L.PrefixEnd, L.ContentEnd).contains('['))
          continue;
        llvm::SmallVector<DocLink, 4> Links;
        findDocLinks(Code, L.PrefixEnd, L.ContentEnd, Links);
        for (const DocLink &Link : Links) {
          if (Link.End < From || To < Link.Begin)
            continue;
          if (!Scope)
            Scope = scopeOfBlock(B);
          ResolvedLink Resolved{Link.Begin, Link.End, {}};
          if (computeLink(Link, Scope, &Resolved.Decls) &&
              !Resolved.Decls.empty())
            Out.push_back(std::move(Resolved));
        }
      }
    }
  }

  /// Adds the tokens of all doc comments.
  void emit() {
    size_t NextSnippet = 0;
    for (const DocBlock &B : Blocks) {
      // The scope of the links, known when there is a link.
      const DeclContext *Scope = nullptr;
      for (size_t I = 0; I < B.Lines.size();) {
        const DocLine &L = B.Lines[I];
        if (L.R == DocLine::Role::Prose) {
          emitProse(B, L, Scope);
          ++I;
          continue;
        }
        if (L.R == DocLine::Role::Verbatim) {
          addComment(L.Begin, L.End);
          ++I;
          continue;
        }
        size_t J = I;
        while (J < B.Lines.size() && B.Lines[J].R == DocLine::Role::Code)
          ++J;
        emitSnippet(Snippets[NextSnippet++]);
        I = J;
      }
    }
  }

private:
  Position position(unsigned Offset) const {
    return sourceLocToPosition(
        SM, SM.getLocForStartOfFile(FID).getLocWithOffset(Offset));
  }

  HighlightingToken &add(unsigned Begin, unsigned End, HighlightingKind Kind) {
    return H.addToken(Range{position(Begin), position(End)}, Kind);
  }

  void addComment(unsigned Begin, unsigned End) {
    if (Begin < End)
      add(Begin, End, HighlightingKind::Comment)
          .addModifier(HighlightingModifier::Documentation);
  }

  /// A line of text: a comment, except for the links.
  void emitProse(const DocBlock &B, const DocLine &L,
                 const DeclContext *&Scope) {
    llvm::SmallVector<DocLink, 4> Links;
    if (Opts.Links && Code.slice(L.PrefixEnd, L.ContentEnd).contains('['))
      findDocLinks(Code, L.PrefixEnd, L.ContentEnd, Links);
    unsigned Pos = L.Begin;
    for (const DocLink &Link : Links) {
      if (!Scope)
        Scope = scopeOfBlock(B);
      std::optional<HighlightingKind> Kind = resolveLink(Link, Scope);
      if (!Kind)
        continue;
      addComment(Pos, Link.Begin);
      add(Link.Begin, Link.End, *Kind)
          .addModifier(HighlightingModifier::Documentation)
          .addModifier(HighlightingModifier::Injected)
          .addModifier(HighlightingModifier::IntraDocLink);
      Pos = Link.End;
    }
    addComment(Pos, L.End);
  }

  /// A declaration of the main file, or a context of declarations (at least
  /// for the part of the file from Begin to End).
  struct DeclEntry {
    unsigned Begin, End;
    const Decl *D;
    /// The context of D if it is one that contains declarations.
    const DeclContext *Ctx;
  };

  void collectDecls(const Decl *D) {
    if (D->isImplicit() ||
        isa<ParmVarDecl, TemplateTypeParmDecl, NonTypeTemplateParmDecl,
            TemplateTemplateParmDecl>(D))
      return;
    SourceRange R = D->getSourceRange();
    SourceLocation Begin = SM.getExpansionLoc(R.getBegin());
    SourceLocation End = SM.getExpansionLoc(R.getEnd());
    if (Begin.isInvalid() || End.isInvalid() || !SM.isWrittenInMainFile(Begin))
      return;
    const Decl *Inner = D;
    if (auto *TD = dyn_cast<TemplateDecl>(D))
      if (auto *Templated = TD->getTemplatedDecl())
        Inner = Templated;
    // Bodies of functions are not searched.
    const DeclContext *Ctx =
        isa<FunctionDecl>(Inner) ? nullptr : dyn_cast<DeclContext>(Inner);
    Decls.push_back({SM.getFileOffset(Begin), SM.getFileOffset(End), D, Ctx});
    if (Ctx)
      for (const Decl *Child : Ctx->decls())
        collectDecls(Child);
  }

  void collectDeclsOnce() {
    if (DeclsCollected)
      return;
    DeclsCollected = true;
    for (const Decl *D : AST.getLocalTopLevelDecls())
      collectDecls(D);
    llvm::stable_sort(Decls, [](const DeclEntry &L, const DeclEntry &R) {
      return L.Begin < R.Begin;
    });
  }

  /// The scope that the names in the doc comments of the block are looked up
  /// in. Names in the comment of a declaration (`///`, `/** */`) are the ones
  /// that the declaration can see. For the comment that documents the
  /// enclosing declaration (`//!`, `/*! */`) this is that one.
  const DeclContext *scopeOfBlock(const DocBlock &B) {
    collectDeclsOnce();
    const unsigned Begin = B.Lines.front().Begin;
    const unsigned End = B.Lines.back().End;
    // The innermost context that contains the comment.
    const DeclContext *Inner = AST.getASTContext().getTranslationUnitDecl();
    for (const DeclEntry &E : Decls)
      if (E.Ctx && E.Begin < Begin && End <= E.End)
        Inner = E.Ctx;
    if (B.Inner)
      return Inner;
    // The first declaration after the comment, if it is in the same context.
    auto Next = llvm::partition_point(
        Decls, [&](const DeclEntry &E) { return E.Begin < End; });
    for (; Next != Decls.end(); ++Next) {
      if (Next->D->getLexicalDeclContext() != Inner)
        return Inner;
      const Decl *D = Next->D;
      if (auto *TD = dyn_cast<TemplateDecl>(D))
        if (auto *Templated = TD->getTemplatedDecl())
          D = Templated;
      // A class or a namespace documents what is in it, as well.
      if (auto *TD = dyn_cast<TagDecl>(D))
        if (TD->getDefinition())
          return TD->getDefinition();
      if (isa<NamespaceDecl>(D))
        return cast<DeclContext>(D);
      return D->getDeclContext();
    }
    return Inner;
  }

  /// The declarations that the name stands for in the context Ctx.
  llvm::SmallVector<const NamedDecl *, 4> lookupIn(const IdentifierInfo *II,
                                                   const DeclContext *Ctx,
                                                   Sema::LookupNameKind Kind) {
    llvm::SmallVector<const NamedDecl *, 4> Result;
    if (auto *TD = dyn_cast<TagDecl>(Ctx))
      Ctx = TD->getDefinition();
    if (!Ctx)
      return Result;
    LookupResult R(AST.getSema(), DeclarationName(II), SourceLocation(), Kind);
    R.suppressDiagnostics();
    AST.getSema().LookupQualifiedName(R, const_cast<DeclContext *>(Ctx));
    if (R.isAmbiguous())
      return Result;
    for (const NamedDecl *ND : R)
      Result.push_back(ND);
    return Result;
  }

  /// The declarations of the first context out of Scope's (and the ones of
  /// Scope itself) that has the name.
  llvm::SmallVector<const NamedDecl *, 4>
  lookupOutward(const IdentifierInfo *II, const DeclContext *Scope,
                Sema::LookupNameKind Kind) {
    for (const DeclContext *DC = Scope; DC; DC = DC->getParent()) {
      if (DC->isTransparentContext() || DC->isFunctionOrMethod())
        continue;
      auto Result = lookupIn(II, DC, Kind);
      if (!Result.empty())
        return Result;
    }
    return {};
  }

  /// The kind of what the link refers to, if it does.
  std::optional<HighlightingKind> resolveLink(const DocLink &L,
                                              const DeclContext *Scope) {
    std::string Key = L.Kind.str() + (L.Global ? "@::" : "@");
    for (llvm::StringRef Name : L.Path)
      Key.append(Name).append("::");
    auto [It, Inserted] = LinkCache.try_emplace({Scope, Key});
    if (Inserted)
      It->second = computeLink(L, Scope);
    return It->second;
  }

  /// The kind of what the link refers to. If \p Decls is given, the
  /// declarations that it refers to are added to it.
  std::optional<HighlightingKind>
  computeLink(const DocLink &L, const DeclContext *Scope,
              llvm::SmallVectorImpl<const NamedDecl *> *Decls = nullptr) {
    const bool Plain = L.Path.size() == 1 && !L.Global;
    const IdentifierInfo *Single = nullptr;
    if (Plain) {
      Single = findIdentifier(Identifiers, L.Path[0]);
    }
    // A built-in type is no declaration.
    if (Single && (L.Kind.empty() || L.Kind == "type") &&
        isPrimitiveKeyword(Single->getTokenID()) &&
        Single->getTokenID() != tok::kw_auto)
      return HighlightingKind::Primitive;
    if (L.Kind == "macro")
      return Single && PP.getMacroDefinition(Single)
                 ? std::optional(HighlightingKind::Macro)
                 : std::nullopt;

    llvm::SmallVector<const NamedDecl *, 4> Found;
    const DeclContext *Ctx =
        L.Global ? AST.getASTContext().getTranslationUnitDecl() : Scope;
    for (size_t I = 0; I < L.Path.size(); ++I) {
      const IdentifierInfo *II = findIdentifier(Identifiers, L.Path[I]);
      if (!II)
        return std::nullopt;
      // A name that is followed by `::` is a namespace or a type, one that is
      // after `struct@` etc. is a type, and else it can be anything.
      const bool Last = I + 1 == L.Path.size();
      Sema::LookupNameKind Kind = !Last ? Sema::LookupNestedNameSpecifierName
                                  : isTagLinkKind(L.Kind) ? Sema::LookupTagName
                                                          : Sema::LookupAnyName;
      Found = I == 0 && !L.Global ? lookupOutward(II, Scope, Kind)
                                  : lookupIn(II, Ctx, Kind);
      if (Found.empty() || Last)
        break;
      // The names after this one are looked up in what this one is.
      Ctx = nullptr;
      for (const NamedDecl *ND : Found)
        if ((Ctx = scopeOfDecl(ND)))
          break;
      if (!Ctx)
        return std::nullopt;
    }
    std::optional<HighlightingKind> Result;
    for (const NamedDecl *ND : Found) {
      if (!L.Kind.empty() && !isLinkKindOf(L.Kind, ND))
        continue;
      if (auto Kind = kindForDecl(ND, H.getResolver())) {
        if (!Decls)
          return Kind;
        if (!Result)
          Result = Kind;
        Decls->push_back(ND);
      }
    }
    if (Result)
      return Result;
    // A macro that is not hidden by a declaration.
    if (Found.empty() && L.Kind.empty() && Single &&
        PP.getMacroDefinition(Single))
      return HighlightingKind::Macro;
    return std::nullopt;
  }

  /// The text of a line of code is not a comment, but the marker before it
  /// and the `*/` after it are.
  void emitSnippetPrefixes(llvm::ArrayRef<DocLine> Lines) {
    for (const DocLine &L : Lines) {
      if (L.PrefixEnd >= L.ContentEnd) {
        addComment(L.Begin, L.End);
        continue;
      }
      if (!Code.slice(L.Begin, L.PrefixEnd).trim().empty())
        addComment(L.Begin, L.PrefixEnd);
      addComment(L.ContentEnd, L.End);
    }
  }

  /// A token of the code of a snippet, from the raw lexer.
  struct SnippetTok {
    /// Offsets in the buffer of the snippet.
    unsigned Begin, End;
    tok::TokenKind K;
    /// An identifier or a keyword.
    bool IsWord = false;
    /// What a keyword, a literal or an operator is highlighted as.
    std::optional<HighlightingKind> Kind;
  };

  /// The lines of a snippet copied into a buffer.
  struct Snippet {
    const DocBlock *Block = nullptr;
    llvm::ArrayRef<DocLine> Lines;
    /// The buffer is the part of the file that starts here.
    unsigned Base = 0;
    /// The code, as long as the file between the first and the last line, with
    /// everything that is not code replaced by spaces so that an offset in the
    /// buffer is an offset in the file.
    std::string Buf;
    /// The offsets of the line breaks in the buffer.
    llvm::SmallVector<unsigned, 32> NewLines;
    std::vector<SnippetTok> Toks;
    /// The preprocessing directives: their text in the buffer.
    llvm::SmallVector<std::pair<unsigned, unsigned>, 4> Directives;
    /// The brackets match and there is no text that is not code, so that the
    /// snippet can be the body of a function.
    bool Balanced = true;
    /// What the parse of the code found, if the code was parsed.
    std::optional<std::vector<SnippetToken>> Parsed;
    /// The lookup scope of the names in the code.
    const DeclContext *Scope = nullptr;

    llvm::StringRef text(const SnippetTok &T) const {
      return llvm::StringRef(Buf).slice(T.Begin, T.End);
    }
    bool inDirective(unsigned Offset) const {
      return llvm::any_of(Directives, [&](const auto &D) {
        return D.first <= Offset && Offset < D.second;
      });
    }
  };

  Snippet makeSnippet(const DocBlock &B, llvm::ArrayRef<DocLine> Lines) {
    Snippet S;
    S.Block = &B;
    S.Lines = Lines;
    S.Base = Lines.front().PrefixEnd;
    // std::string is NUL-terminated, which the lexer needs.
    S.Buf.assign(Lines.back().ContentEnd - S.Base, ' ');
    for (unsigned I = 0; I < S.Buf.size(); ++I)
      if (Code[S.Base + I] == '\n') {
        S.Buf[I] = '\n';
        S.NewLines.push_back(I);
      }
    for (const DocLine &L : Lines)
      std::copy(Code.begin() + L.PrefixEnd, Code.begin() + L.ContentEnd,
                S.Buf.begin() + (L.PrefixEnd - S.Base));
    lexSnippet(S);
    return S;
  }

  /// Lexes the code of a snippet: the tokens that the lexical highlighting is
  /// for and the names to look up.
  void lexSnippet(Snippet &S) {
    // The locations the lexer returns are offsets from this one.
    const SourceLocation Start = SourceLocation::getFromRawEncoding(1);
    Lexer Lex(Start, LangOpts, S.Buf.data(), S.Buf.data(),
              S.Buf.data() + S.Buf.size());
    Lex.SetCommentRetentionState(true);
    Token Tok;
    // The tokens of a preprocessing directive that is already handled.
    unsigned SkipUntil = 0;
    int Open[3] = {0, 0, 0};
    auto Count = [&](int Which, int Delta) {
      Open[Which] += Delta;
      if (Open[Which] < 0)
        S.Balanced = false;
    };
    for (bool Done = false; !Done;) {
      Done = Lex.LexFromRawLexer(Tok);
      if (Tok.is(tok::eof))
        break;
      const unsigned Begin =
          Tok.getLocation().getRawEncoding() - Start.getRawEncoding();
      unsigned End = Begin + Tok.getLength();
      if (Begin < SkipUntil)
        continue;
      SnippetTok T;
      T.Begin = Begin;
      T.K = Tok.getKind();
      // A directive is blanked for the parse, it need not be well formed.
      switch (S.inDirective(Begin) ? tok::eof : Tok.getKind()) {
      case tok::l_brace:
        Count(0, 1);
        break;
      case tok::r_brace:
        Count(0, -1);
        break;
      case tok::l_paren:
        Count(1, 1);
        break;
      case tok::r_paren:
        Count(1, -1);
        break;
      case tok::l_square:
        Count(2, 1);
        break;
      case tok::r_square:
        Count(2, -1);
        break;
      case tok::unknown:
        S.Balanced = false;
        break;
      case tok::comment: {
        llvm::StringRef Text = llvm::StringRef(S.Buf).slice(Begin, End);
        // The closing `*/` of a comment that is not closed would be the one of
        // the function.
        if (Text.starts_with("/*") &&
            (Text.size() < 4 || !Text.ends_with("*/")))
          S.Balanced = false;
        break;
      }
      default:
        break;
      }
      if (Tok.is(tok::raw_identifier)) {
        if (!Tok.needsCleaning()) {
          T.IsWord = true;
          T.Kind = kindForWord(Tok.getRawIdentifier(), Identifiers);
        }
      } else if (Tok.is(tok::hash) && Tok.isAtStartOfLine()) {
        // The rest of the line is the directive, there is no code in it.
        size_t LineEnd = End;
        for (; LineEnd < S.Buf.size(); ++LineEnd)
          if (S.Buf[LineEnd] == '\n' && S.Buf[LineEnd - 1] != '\\')
            break;
        S.Directives.push_back({Begin, unsigned(LineEnd)});
        // `#include <x>`: the directive is a keyword and the header a string.
        // Both belong together, the `<` of the header is no operator.
        unsigned NameBegin = End;
        while (NameBegin < S.Buf.size() && isHSpace(S.Buf[NameBegin]))
          ++NameBegin;
        unsigned NameEnd = NameBegin;
        while (NameEnd < S.Buf.size() &&
               (llvm::isAlnum(S.Buf[NameEnd]) || S.Buf[NameEnd] == '_'))
          ++NameEnd;
        if (NameEnd > NameBegin) {
          T.Kind = HighlightingKind::Keyword;
          End = SkipUntil = NameEnd;
          llvm::StringRef Name =
              llvm::StringRef(S.Buf).slice(NameBegin, NameEnd);
          unsigned HeaderBegin = NameEnd;
          while (HeaderBegin < S.Buf.size() && isHSpace(S.Buf[HeaderBegin]))
            ++HeaderBegin;
          size_t HeaderEnd =
              llvm::StringRef(S.Buf).find_first_of(">\n", HeaderBegin);
          T.End = End;
          S.Toks.push_back(T);
          if ((Name == "include" || Name == "include_next" ||
               Name == "import" || Name == "embed") &&
              HeaderBegin < S.Buf.size() && S.Buf[HeaderBegin] == '<' &&
              HeaderEnd != llvm::StringRef::npos && S.Buf[HeaderEnd] == '>') {
            SnippetTok Header;
            Header.Begin = HeaderBegin;
            Header.End = unsigned(HeaderEnd + 1);
            Header.K = tok::header_name;
            Header.Kind = HighlightingKind::String;
            S.Toks.push_back(Header);
            SkipUntil = HeaderEnd + 1;
          }
          continue;
        }
      } else {
        T.Kind = kindForSnippetToken(Tok.getKind());
      }
      T.End = End;
      S.Toks.push_back(T);
    }
    if (Open[0] || Open[1] || Open[2])
      S.Balanced = false;
    // The lexer skips a comment that is not closed to the end, without a token.
    unsigned LastEnd = 0;
    for (const SnippetTok &T : S.Toks)
      LastEnd = std::max(LastEnd, T.End);
    llvm::StringRef Rest = llvm::StringRef(S.Buf).substr(LastEnd);
    if (size_t Skipped = Rest.find_first_not_of(" \t\r\n\f\v");
        Skipped != llvm::StringRef::npos) {
      S.Balanced = false;
      if (Rest.substr(Skipped).starts_with("/*")) {
        SnippetTok T;
        T.Begin = LastEnd + unsigned(Skipped);
        T.End = unsigned(S.Buf.size());
        T.K = tok::comment;
        T.Kind = HighlightingKind::Comment;
        S.Toks.push_back(T);
      }
    }
  }

  /// The context that the names in the code of a snippet are looked up from:
  /// the namespace of the documented declaration. Code that uses it sees what
  /// is in that namespace, but not what is in a class.
  const DeclContext *snippetScope(Snippet &S) {
    if (!S.Scope)
      S.Scope = scopeOfBlock(*S.Block)->getEnclosingNamespaceContext();
    return S.Scope;
  }

  /// What a name in the code of a snippet, from the lookup of the declarations
  /// it may stand for, is highlighted as. Nothing if they do not agree.
  std::optional<NameInfo>
  infoForDecls(llvm::ArrayRef<const NamedDecl *> Decls) {
    std::optional<NameInfo> Result;
    for (const NamedDecl *ND : Decls) {
      auto Kind = kindForDecl(ND, H.getResolver());
      if (!Kind)
        continue;
      HighlightingToken Mods;
      addDeclModifiers(Mods, ND);
      if (!Result)
        Result = NameInfo{*Kind, Mods.Modifiers};
      else if (Result->Kind != *Kind)
        return std::nullopt;
      else
        Result->Modifiers &= Mods.Modifiers;
    }
    return Result;
  }

  /// The names in the code of a snippet that are declared in the snippet, as
  /// far as we can tell: `int x`, `Foo f`, `auto [a, b]`, `struct S {`,
  /// `using T =`, `template <class U>`. They are not the declarations of the
  /// same name that we know of.
  llvm::StringSet<> declaredNames(const Snippet &S) {
    llvm::StringSet<> Declared;
    auto Is = [&](size_t I, llvm::StringRef Word) {
      return I < S.Toks.size() && S.Toks[I].IsWord && S.text(S.Toks[I]) == Word;
    };
    auto IsK = [&](size_t I, tok::TokenKind K) {
      return I < S.Toks.size() && S.Toks[I].K == K;
    };
    // A token that may end a type, so that a name after it is declared.
    auto EndsType = [&](size_t I) {
      const SnippetTok &T = S.Toks[I];
      return (T.IsWord &&
              (!T.Kind || *T.Kind == HighlightingKind::Primitive)) ||
             T.K == tok::greater || T.K == tok::greatergreater;
    };
    for (size_t I = 1; I < S.Toks.size(); ++I) {
      const SnippetTok &T = S.Toks[I];
      if (!T.IsWord || T.Kind)
        continue;
      bool IsDeclared = false;
      if (EndsType(I - 1)) {
        IsDeclared = true;
      } else if ((IsK(I - 1, tok::star) || IsK(I - 1, tok::amp) ||
                  IsK(I - 1, tok::ampamp)) &&
                 I >= 2 && EndsType(I - 2)) {
        IsDeclared = IsK(I + 1, tok::equal) || IsK(I + 1, tok::semi) ||
                     IsK(I + 1, tok::comma) || IsK(I + 1, tok::r_paren) ||
                     IsK(I + 1, tok::l_square) || IsK(I + 1, tok::l_brace) ||
                     IsK(I + 1, tok::l_paren);
      }
      // `struct S {`, `class C :`, and `enum class E {`.
      if (Is(I - 1, "struct") || Is(I - 1, "class") || Is(I - 1, "union") ||
          Is(I - 1, "enum"))
        IsDeclared |= IsK(I + 1, tok::l_brace) || IsK(I + 1, tok::colon) ||
                      IsK(I + 1, tok::semi) || Is(I + 1, "final");
      if (Is(I - 1, "using"))
        IsDeclared |= IsK(I + 1, tok::equal);
      // `template <class T>`.
      if (Is(I - 1, "typename") || Is(I - 1, "class"))
        IsDeclared |= IsK(I + 1, tok::comma) || IsK(I + 1, tok::greater) ||
                      IsK(I + 1, tok::equal);
      if (I >= 2 && Is(I - 2, "enum") &&
          (Is(I - 1, "class") || Is(I - 1, "struct")))
        IsDeclared = true;
      if (IsDeclared)
        Declared.insert(S.text(T));
    }
    return Declared;
  }

  /// Resolves the names in the code of a snippet by looking them up from the
  /// scope of the documented declaration, then by the spelling of the names in
  /// the main file. This is a guess that does not look at what a name is used
  /// for, so that a name that the snippet declares is skipped.
  std::vector<SnippetToken> resolveNames(Snippet &S) {
    std::vector<SnippetToken> Result;
    const llvm::StringSet<> Declared = declaredNames(S);
    const DeclContext *Scope = nullptr;
    const DeclContext *Chain = nullptr;
    bool InChain = false, AfterMember = false;
    for (size_t I = 0; I < S.Toks.size(); ++I) {
      const SnippetTok &T = S.Toks[I];
      if (T.K == tok::coloncolon) {
        if (!InChain) {
          // Either a name that is looked up from the global namespace, or a
          // name after something that is not a name (`vector<int>::iterator`)
          // that we do not know the scope of.
          const bool Leading =
              I == 0 ||
              !(S.Toks[I - 1].IsWord || S.Toks[I - 1].K == tok::greater ||
                S.Toks[I - 1].K == tok::greatergreater);
          Chain =
              Leading ? AST.getASTContext().getTranslationUnitDecl() : nullptr;
          InChain = true;
        }
        continue;
      }
      if (!T.IsWord || T.Kind || S.inDirective(T.Begin)) {
        InChain = false;
        AfterMember = T.K == tok::period || T.K == tok::arrow ||
                      T.K == tok::periodstar || T.K == tok::arrowstar;
        continue;
      }
      const llvm::StringRef Name = S.text(T);
      const bool Qualifies =
          I + 1 < S.Toks.size() && S.Toks[I + 1].K == tok::coloncolon;
      const bool WasInChain = InChain, WasAfterMember = AfterMember;
      InChain = Qualifies;
      AfterMember = false;
      const DeclContext *NextChain = nullptr;
      std::optional<NameInfo> Info;
      if (!Declared.contains(Name)) {
        // What the name is, by what the declarations in scope say. After `.`
        // or `->` the name of a member is not looked up.
        const IdentifierInfo *II = findIdentifier(Identifiers, Name);
        if (!WasAfterMember && II) {
          Sema::LookupNameKind Kind =
              Qualifies ? Sema::LookupNestedNameSpecifierName
              : I > 0 && S.Toks[I - 1].IsWord &&
                      llvm::is_contained({"struct", "class", "union", "enum"},
                                         S.text(S.Toks[I - 1]))
                  ? Sema::LookupTagName
                  : Sema::LookupAnyName;
          llvm::SmallVector<const NamedDecl *, 4> Found;
          if (WasInChain) {
            if (Chain)
              Found = lookupIn(II, Chain, Kind);
          } else {
            if (!Scope)
              Scope = snippetScope(S);
            Found = lookupOutward(II, Scope, Kind);
          }
          Info = infoForDecls(Found);
          if (Info && Qualifies)
            for (const NamedDecl *ND : Found)
              if ((NextChain = scopeOfDecl(ND)))
                break;
          // A macro that is not hidden by a declaration.
          if (!WasInChain && Found.empty() && PP.getMacroDefinition(II))
            Info = NameInfo{HighlightingKind::Macro,
                            1u << unsigned(HighlightingModifier::GlobalScope)};
        }
        // What the same spelling is elsewhere in the main file.
        if (!Info) {
          auto It = Names.find(Name);
          if (It != Names.end() && !It->second.Ambiguous)
            Info = It->second;
        }
      }
      Chain = NextChain;
      if (Info)
        Result.push_back({T.Begin, T.End, Info->Kind, Info->Modifiers});
    }
    return Result;
  }

  /// Highlights the code of a snippet: the lexical tokens, and the names in it
  /// as far as they are known.
  void emitSnippet(Snippet &S) {
    emitSnippetPrefixes(S.Lines);

    std::vector<SnippetToken> NameTokens;
    if (Opts.Names)
      NameTokens = S.Parsed ? *S.Parsed : resolveNames(S);
    // What the code is, where it is known, replaces the lexical highlighting:
    // the brackets of a template, `auto` and the operators of the code are not
    // what the lexer thinks they are.
    auto Known = [&](const SnippetTok &T) {
      auto It = llvm::partition_point(
          NameTokens, [&](const SnippetToken &N) { return N.End <= T.Begin; });
      return It != NameTokens.end() && It->Begin < T.End;
    };
    for (const SnippetTok &T : S.Toks)
      if (T.Kind && !Known(T))
        emitSnippetToken(S, *T.Kind, 0, T.Begin, T.End);
    for (const SnippetToken &N : NameTokens)
      emitSnippetToken(S, N.Kind, N.Modifiers, N.Begin, N.End);
  }

  /// Adds the part of [Begin, End) (offsets in the buffer) on each line as its
  /// own token, tokens are never multi-line. The comment markers in between
  /// are not part of the tokens.
  void emitSnippetToken(const Snippet &S, HighlightingKind Kind,
                        uint32_t Modifiers, unsigned Begin, unsigned End) {
    // A nested comment is a comment of the snippet, not of the documentation.
    size_t Line = llvm::lower_bound(S.NewLines, Begin) - S.NewLines.begin();
    while (Begin < End && Line < S.Lines.size()) {
      const unsigned LineEnd =
          Line < S.NewLines.size() ? std::min(End, S.NewLines[Line]) : End;
      const unsigned From = std::max(Begin, S.Lines[Line].PrefixEnd - S.Base);
      const unsigned To = std::min(LineEnd, S.Lines[Line].ContentEnd - S.Base);
      if (From < To) {
        auto &Tok = add(S.Base + From, S.Base + To, Kind);
        Tok.Modifiers |= Modifiers;
        Tok.addModifier(HighlightingModifier::Injected);
      }
      Begin = LineEnd + 1;
      ++Line;
    }
  }

  //===--------------------------------------------------------------------===//
  // Parsing the code of snippets.
  //
  // The code of a snippet is parsed as the body of a function, in a copy of the
  // main file: the function is put at the end of the innermost namespace that
  // the snippet is in, or at the end of the file, so that the code sees what
  // the documented declaration sees. The copy is parsed the way the main file
  // is, with the preamble the AST has, without the bodies of the functions of
  // the file, and the AST that this gives is where the tokens come from. Code
  // that is not code, or that does not parse as the body of a function, only
  // loses tokens: its errors are not reported anywhere.
  //===--------------------------------------------------------------------===//

  /// Where the function with the code of a snippet is put: the offset of the
  /// closing brace of the innermost namespace that the snippet is in, or the
  /// end of the file.
  unsigned insertionPoint(const Snippet &S) {
    collectDeclsOnce();
    const unsigned Begin = S.Block->Lines.front().Begin;
    const unsigned End = S.Block->Lines.back().End;
    unsigned At = Code.size();
    // The entries that start later are inside the ones before them.
    for (const DeclEntry &E : Decls)
      if (E.Begin < Begin && End <= E.End && isa<NamespaceDecl>(E.D) &&
          E.End < Code.size() && Code[E.End] == '}')
        At = E.End;
    return At;
  }

  bool inInactiveRegion(const Snippet &S) const {
    const Position P = position(S.Block->Lines.front().Begin);
    return llvm::any_of(AST.getMacros().SkippedRanges,
                        [&](const Range &R) { return R.contains(P); });
  }

  void parseSnippets() {
    // The function that holds the code returns `auto`, otherwise the parse
    // skips its body, which needs C++14.
    if (!LangOpts.CPlusPlus14)
      return;
    unsigned PreambleSize =
        Lexer::ComputePreamble(Code, LangOpts, /*MaxLines=*/0).Size;
    if (auto Preamble = AST.getPreamble())
      PreambleSize =
          std::max(PreambleSize, Preamble->Preamble.getBounds().Size);
    struct Insertion {
      unsigned At;
      size_t Snippet;
    };
    std::vector<Insertion> Order;
    for (size_t I = 0; I < Snippets.size(); ++I) {
      Snippet &S = Snippets[I];
      if (!S.Balanced || inInactiveRegion(S))
        continue;
      unsigned At = insertionPoint(S);
      // The preamble is not to change, what is in it is not parsed again.
      if (At < PreambleSize)
        At = Code.size();
      Order.push_back({At, I});
    }
    if (Order.empty())
      return;
    llvm::stable_sort(Order, [](const Insertion &L, const Insertion &R) {
      return L.At < R.At;
    });

    // The copy of the main file, with the functions in it.
    auto Job = std::make_shared<SnippetJob>();
    std::string Text;
    unsigned Done = 0;
    for (const Insertion &Ins : Order) {
      Snippet &S = Snippets[Ins.Snippet];
      Text.append(Code.data() + Done, Ins.At - Done);
      Done = Ins.At;
      Text.append("\n[[maybe_unused]] auto ");
      Text.append(SnippetFunctionPrefix);
      Text.append(std::to_string(Ins.Snippet));
      Text.append("() {\n");
      std::string Body = S.Buf;
      // The preprocessor must not see directives that are text of a doc
      // comment: an include would pull a header into the function.
      for (auto [DirBegin, DirEnd] : S.Directives)
        for (unsigned I = DirBegin; I < DirEnd; ++I)
          if (Body[I] != '\n')
            Body[I] = ' ';
      Job->Places.push_back({unsigned(Text.size()),
                             unsigned(Text.size() + Body.size()), Ins.Snippet,
                             llvm::xxh3_64bits(Body)});
      Text.append(Body);
      Text.append("\n}\n");
    }
    Text.append(Code.data() + Done, Code.size() - Done);

    Job->Inputs.CompileCommand = Inputs->CompileCommand;
    Job->Inputs.TFS = Inputs->TFS;
    Job->Inputs.Version = "doc-snippets";
    Job->Inputs.Opts = Inputs->Opts;
    Job->Inputs.ModulesManager = Inputs->ModulesManager;
    Job->Inputs.ModulesTFS = Inputs->ModulesTFS;
    Job->Hash = llvm::xxh3_64bits(Text);
    Job->Inputs.Contents = std::move(Text);
    Job->File = AST.tuPath().str();
    Job->Preamble = AST.getPreamble();
    Job->PreambleVersion = AST.preambleVersion().value_or("");
    Job->CopyModuleFiles = Config::current().CompileFlags.CopyModuleFiles;
    Job->NumSnippets = Snippets.size();

    if (auto Cached = snippetAnalysisCache().lookup(
            Job->File, Job->PreambleVersion, Job->Hash)) {
      use(std::move(*Cached));
    } else if (Deferred) {
      // What was found for the same code before is right unless the edit
      // changed what the code sees. The analysis corrects it when it is done.
      auto Known = snippetAnalysisCache().known(Job->File);
      for (const SnippetPlace &P : Job->Places)
        if (auto It = Known.find(P.Code); It != Known.end())
          Snippets[P.Snippet].Parsed = It->second;
      Deferred->defer(Job->File, [Job] {
        bool Changed = false;
        Job->run(&Changed);
        return Changed;
      });
    } else {
      use(Job->run());
    }
  }

  void use(SnippetAnalysis Analysis) {
    for (size_t I = 0; I < Snippets.size() && I < Analysis.size(); ++I)
      Snippets[I].Parsed = std::move(Analysis[I]);
  }

  HighlightingsBuilder &H;
  ParsedAST &AST;
  const ParseInputs *Inputs;
  DeferredSnippetAnalyses *Deferred;
  const SourceManager &SM;
  const FileID FID;
  const llvm::StringRef Code;
  const LangOptions &LangOpts;
  Preprocessor &PP;
  const IdentifierTable &Identifiers;
  const Options Opts;
  std::vector<DocBlock> Blocks;
  std::vector<Snippet> Snippets;
  /// The declarations of the main file, sorted by where they begin.
  std::vector<DeclEntry> Decls;
  bool DeclsCollected = false;
  /// What the links in a scope are, by their kind and name.
  std::map<std::pair<const DeclContext *, std::string>,
           std::optional<HighlightingKind>>
      LinkCache;
  /// What the names in the main file are, by their spelling.
  llvm::StringMap<NameInfo> Names;
};

} // namespace

DeferredSnippetAnalyses::DeferredSnippetAnalyses(
    ChangedFn Changed, std::chrono::milliseconds Pause)
    : Changed(std::move(Changed)), Pause(Pause) {}

DeferredSnippetAnalyses::~DeferredSnippetAnalyses() {
  {
    std::lock_guard<std::mutex> Lock(Mu);
    Stop = true;
  }
  CV.notify_all();
  if (Worker.joinable())
    Worker.join();
}

void DeferredSnippetAnalyses::defer(PathRef File,
                                    std::function<bool()> Analysis) {
  std::lock_guard<std::mutex> Lock(Mu);
  if (Stop)
    return;
  auto [It, Inserted] = Pending.try_emplace(File);
  if (Inserted)
    Order.push_back(File.str());
  It->second = std::move(Analysis);
  NotBefore = std::chrono::steady_clock::now() + Pause;
  if (!Worker.joinable())
    Worker = std::thread([this] { run(); });
  CV.notify_all();
}

void DeferredSnippetAnalyses::forget(PathRef File) {
  std::lock_guard<std::mutex> Lock(Mu);
  if (Pending.erase(File))
    llvm::erase(Order, File);
  if (Busy && Running == File)
    RunningForgotten = true;
  // Something may be waiting for the queue to be empty.
  CV.notify_all();
}

bool DeferredSnippetAnalyses::blockUntilIdle(Deadline Timeout) {
  std::unique_lock<std::mutex> Lock(Mu);
  return wait(Lock, CV, Timeout, [&] { return Pending.empty() && !Busy; });
}

void DeferredSnippetAnalyses::run() {
  llvm::set_thread_priority(llvm::ThreadPriority::Low);
  std::unique_lock<std::mutex> Lock(Mu);
  while (true) {
    CV.wait(Lock, [&] { return Stop || !Pending.empty(); });
    if (Stop)
      return;
    // The requests have paused when no analysis came for a while.
    if (std::chrono::steady_clock::now() < NotBefore) {
      CV.wait_until(Lock, NotBefore);
      continue;
    }
    std::string File = std::move(Order.front());
    Order.erase(Order.begin());
    auto It = Pending.find(File);
    std::function<bool()> Analysis = std::move(It->second);
    Pending.erase(It);
    Busy = true;
    Running = File;
    RunningForgotten = false;
    Lock.unlock();
    const bool Found = Analysis();
    Lock.lock();
    // A file that was closed meanwhile is not told about.
    const bool Tell = Found && Changed && !RunningForgotten;
    Lock.unlock();
    if (Tell)
      Changed(File);
    Lock.lock();
    Busy = false;
    Running.clear();
    CV.notify_all();
  }
}

std::vector<HighlightingToken>
getSemanticHighlightings(ParsedAST &AST, bool IncludeInactiveRegionTokens,
                         const ParseInputs *Inputs,
                         DeferredSnippetAnalyses *Deferred) {
  auto &C = AST.getASTContext();
  HighlightingFilter Filter = HighlightingFilter::fromCurrentConfig();
  if (!IncludeInactiveRegionTokens)
    Filter.disableKind(HighlightingKind::InactiveCode);
  // Add highlightings for AST nodes.
  HighlightingsBuilder Builder(AST, Filter);
  // Highlight 'decltype' and 'auto' as their underlying types.
  CollectExtraHighlightings(Builder).TraverseAST(C);
  // Find the doc comments, and the code in them.
  const Config &Cfg = Config::current();
  std::optional<DocCommentTokens> DocComments;
  if (Cfg.SemanticTokens.CodeInComments) {
    DocComments.emplace(
        Builder, AST, Inputs, Deferred,
        DocCommentTokens::Options{Cfg.SemanticTokens.IntraDocLinks,
                                  Cfg.SemanticTokens.SnippetNames,
                                  Cfg.SemanticTokens.SnippetParse});
    DocComments->prepare();
  }
  const bool WantNames = DocComments && DocComments->wantsNames();
  // Add highlightings for all decls and references coming from the AST.
  findExplicitReferences(
      C,
      [&](ReferenceLoc R) {
        highlightReference(
            Builder, R,
            [&](const NamedDecl *D, HighlightingKind Kind, uint32_t Modifiers) {
              if (WantNames)
                DocComments->noteName(D, Kind, Modifiers);
            });
      },
      AST.getHeuristicResolver());
  // Add highlightings for macro references.
  addMacroTokens(Builder, AST, [](const MacroOccurrence &) { return true; });
  // The names in the code in doc comments are known from the above.
  if (DocComments)
    DocComments->emit();

  std::vector<HighlightingToken> Result = std::move(Builder).collect(AST);

  // Normalize records to spelled tokens, then apply last-wins only within an
  // expansion. Different expansions that reach the same token must agree.
  std::map<Range, std::map<uint64_t, MacroRoleRecord>> RolesByToken;
  for (const MacroRoleRecord &Record : AST.getMacroRoleTable().Records) {
    auto TokenRange = macroRoleRange(AST, Record.Location);
    if (!TokenRange)
      continue;
    auto &ByExpansion = RolesByToken[*TokenRange];
    auto It = ByExpansion.find(Record.Expansion);
    if (It == ByExpansion.end() || It->second.Sequence < Record.Sequence)
      ByExpansion[Record.Expansion] = Record;
  }

  for (const auto &Entry : RolesByToken) {
    const std::optional<HighlightingKind> Kind =
        macroRoleKind(Entry.second.begin()->second.Kind);
    if (!Kind || !Filter.isHighlightKindActive(*Kind))
      continue;
    const uint32_t RoleModifiers =
        macroRoleModifiers(Entry.second.begin()->second.Modifiers);
    bool Disagrees = false;
    for (const auto &ByExpansion : Entry.second) {
      if (ByExpansion.second.Kind != Entry.second.begin()->second.Kind ||
          ByExpansion.second.Modifiers !=
              Entry.second.begin()->second.Modifiers) {
        Disagrees = true;
        break;
      }
    }
    if (Disagrees)
      continue;

    auto Existing = llvm::find_if(Result, [&](const HighlightingToken &Token) {
      return Token.R == Entry.first;
    });
    if (Existing == Result.end()) {
      Result.push_back(
          HighlightingToken{*Kind, Filter.maskModifiers(RoleModifiers),
                            Entry.first});
      continue;
    }
    // A token the AST left Unknown (a dependent name of a broken expansion)
    // has no modifiers worth keeping: the role's modifiers replace them.
    const uint32_t Merged = Existing->Kind == HighlightingKind::Unknown
                                ? RoleModifiers
                                : Existing->Modifiers | RoleModifiers;
    Existing->Kind = *Kind;
    Existing->Modifiers = Filter.maskModifiers(Merged);
  }

  // An agreeing macro reference record of one token gives the token its
  // entity's kind, unless a role record names the token: the role wins.
  const SourceManager &SM = AST.getSourceManager();
  for (const MacroRecordTable::Reference &Ref :
       AST.getMacroRecordTable().references()) {
    auto TokenRange = macroRoleRange(
        AST, SM.getComposedLoc(SM.getMainFileID(), Ref.Range.Begin));
    if (!TokenRange || *TokenRange != extentRange(Ref.Range, SM) ||
        RolesByToken.count(*TokenRange))
      continue;
    const std::optional<HighlightingKind> Kind =
        kindForDecl(Ref.Entity, AST.getHeuristicResolver());
    if (!Kind || !Filter.isHighlightKindActive(*Kind))
      continue;
    auto Existing = llvm::find_if(Result, [&](const HighlightingToken &Token) {
      return Token.R == *TokenRange;
    });
    if (Existing == Result.end()) {
      Result.push_back(HighlightingToken{*Kind, 0, *TokenRange});
      continue;
    }
    // As for a role: an Unknown token's modifiers are not worth keeping.
    if (Existing->Kind == HighlightingKind::Unknown)
      Existing->Modifiers = 0;
    Existing->Kind = *Kind;
  }
  llvm::sort(Result);
  return Result;
}

namespace {
/// The links of the doc comments of the main file that touch [From, To], and
/// what they refer to: declarations, as the lookups of the main file see them.
std::vector<DocCommentLink> docCommentLinks(ParsedAST &AST, unsigned From,
                                            unsigned To) {
  std::vector<DocCommentLink> Result;
  const Config &Cfg = Config::current();
  if (!Cfg.SemanticTokens.CodeInComments || !Cfg.SemanticTokens.IntraDocLinks)
    return Result;
  HighlightingFilter Filter;
  HighlightingsBuilder Builder(AST, Filter);
  DocCommentTokens Docs(Builder, AST, /*Inputs=*/nullptr, /*Deferred=*/nullptr,
                        DocCommentTokens::Options{/*Links=*/true,
                                                  /*Names=*/false,
                                                  /*Parse=*/false});
  std::vector<DocCommentTokens::ResolvedLink> Links;
  Docs.collectLinks(From, To, Links);
  const SourceManager &SM = AST.getSourceManager();
  llvm::StringRef Code = SM.getBufferData(SM.getMainFileID());
  for (const DocCommentTokens::ResolvedLink &Link : Links) {
    DocCommentLink Out;
    Out.R = Range{offsetToPosition(Code, Link.Begin),
                  offsetToPosition(Code, Link.End)};
    for (const NamedDecl *D : Link.Decls) {
      // What the references to a template are of: the pattern.
      if (auto *TD = dyn_cast<TemplateDecl>(D))
        if (const NamedDecl *Templated = TD->getTemplatedDecl())
          D = Templated;
      Out.Decls.push_back(D);
    }
    Result.push_back(std::move(Out));
  }
  return Result;
}
} // namespace

std::optional<DocCommentLink> findDocCommentLinkAt(ParsedAST &AST,
                                                   Position Pos) {
  const SourceManager &SM = AST.getSourceManager();
  auto Offset = positionToOffset(SM.getBufferData(SM.getMainFileID()), Pos);
  if (!Offset) {
    llvm::consumeError(Offset.takeError());
    return std::nullopt;
  }
  std::vector<DocCommentLink> Links = docCommentLinks(AST, *Offset, *Offset);
  if (Links.empty())
    return std::nullopt;
  return std::move(Links.front());
}

std::vector<DocCommentLink> findDocCommentLinks(ParsedAST &AST) {
  const SourceManager &SM = AST.getSourceManager();
  return docCommentLinks(AST, 0, SM.getBufferData(SM.getMainFileID()).size());
}

llvm::raw_ostream &operator<<(llvm::raw_ostream &OS, HighlightingKind K) {
  switch (K) {
  case HighlightingKind::Variable:
    return OS << "Variable";
  case HighlightingKind::LocalVariable:
    return OS << "LocalVariable";
  case HighlightingKind::Parameter:
    return OS << "Parameter";
  case HighlightingKind::Function:
    return OS << "Function";
  case HighlightingKind::Method:
    return OS << "Method";
  case HighlightingKind::StaticMethod:
    return OS << "StaticMethod";
  case HighlightingKind::Field:
    return OS << "Field";
  case HighlightingKind::StaticField:
    return OS << "StaticField";
  case HighlightingKind::Class:
    return OS << "Class";
  case HighlightingKind::Interface:
    return OS << "Interface";
  case HighlightingKind::Enum:
    return OS << "Enum";
  case HighlightingKind::EnumConstant:
    return OS << "EnumConstant";
  case HighlightingKind::Typedef:
    return OS << "Typedef";
  case HighlightingKind::Type:
    return OS << "Type";
  case HighlightingKind::Unknown:
    return OS << "Unknown";
  case HighlightingKind::Namespace:
    return OS << "Namespace";
  case HighlightingKind::TemplateParameter:
    return OS << "TemplateParameter";
  case HighlightingKind::Concept:
    return OS << "Concept";
  case HighlightingKind::Primitive:
    return OS << "Primitive";
  case HighlightingKind::Macro:
    return OS << "Macro";
  case HighlightingKind::Modifier:
    return OS << "Modifier";
  case HighlightingKind::Operator:
    return OS << "Operator";
  case HighlightingKind::Bracket:
    return OS << "Bracket";
  case HighlightingKind::Label:
    return OS << "Label";
  case HighlightingKind::InactiveCode:
    return OS << "InactiveCode";
  case HighlightingKind::String:
    return OS << "String";
  case HighlightingKind::Keyword:
    return OS << "Keyword";
  case HighlightingKind::Number:
    return OS << "Number";
  case HighlightingKind::Regexp:
    return OS << "Regexp";
  case HighlightingKind::Decorator:
    return OS << "Decorator";
  case HighlightingKind::Event:
    return OS << "Event";
  case HighlightingKind::Comment:
    return OS << "Comment";
  }
  llvm_unreachable("invalid HighlightingKind");
}
std::optional<HighlightingKind>
highlightingKindFromString(llvm::StringRef Name) {
  static llvm::StringMap<HighlightingKind> Lookup = {
      {"Variable", HighlightingKind::Variable},
      {"LocalVariable", HighlightingKind::LocalVariable},
      {"Parameter", HighlightingKind::Parameter},
      {"Function", HighlightingKind::Function},
      {"Method", HighlightingKind::Method},
      {"StaticMethod", HighlightingKind::StaticMethod},
      {"Field", HighlightingKind::Field},
      {"StaticField", HighlightingKind::StaticField},
      {"Class", HighlightingKind::Class},
      {"Interface", HighlightingKind::Interface},
      {"Enum", HighlightingKind::Enum},
      {"EnumConstant", HighlightingKind::EnumConstant},
      {"Typedef", HighlightingKind::Typedef},
      {"Type", HighlightingKind::Type},
      {"Unknown", HighlightingKind::Unknown},
      {"Namespace", HighlightingKind::Namespace},
      {"TemplateParameter", HighlightingKind::TemplateParameter},
      {"Concept", HighlightingKind::Concept},
      {"Primitive", HighlightingKind::Primitive},
      {"Macro", HighlightingKind::Macro},
      {"Modifier", HighlightingKind::Modifier},
      {"Operator", HighlightingKind::Operator},
      {"Bracket", HighlightingKind::Bracket},
      {"InactiveCode", HighlightingKind::InactiveCode},
      {"String", HighlightingKind::String},
      {"Keyword", HighlightingKind::Keyword},
      {"Number", HighlightingKind::Number},
      {"Regexp", HighlightingKind::Regexp},
      {"Decorator", HighlightingKind::Decorator},
      {"Event", HighlightingKind::Event},
      {"Comment", HighlightingKind::Comment},
  };

  auto It = Lookup.find(Name);
  return It != Lookup.end() ? std::make_optional(It->getValue()) : std::nullopt;
}
llvm::raw_ostream &operator<<(llvm::raw_ostream &OS, HighlightingModifier K) {
  switch (K) {
  case HighlightingModifier::Declaration:
    return OS << "decl"; // abbreviation for common case
  case HighlightingModifier::Definition:
    return OS << "def"; // abbrevation for common case
  case HighlightingModifier::ConstructorOrDestructor:
    return OS << "constrDestr";
  default:
    return OS << toSemanticTokenModifier(K);
  }
}
std::optional<HighlightingModifier>
highlightingModifierFromString(llvm::StringRef Name) {
  static llvm::StringMap<HighlightingModifier> Lookup = {
      {"Declaration", HighlightingModifier::Declaration},
      {"Definition", HighlightingModifier::Definition},
      {"Deprecated", HighlightingModifier::Deprecated},
      {"Deduced", HighlightingModifier::Deduced},
      {"Readonly", HighlightingModifier::Readonly},
      {"Static", HighlightingModifier::Static},
      {"Abstract", HighlightingModifier::Abstract},
      {"Virtual", HighlightingModifier::Virtual},
      {"DependentName", HighlightingModifier::DependentName},
      {"DefaultLibrary", HighlightingModifier::DefaultLibrary},
      {"UsedAsMutableReference", HighlightingModifier::UsedAsMutableReference},
      {"UsedAsMutablePointer", HighlightingModifier::UsedAsMutablePointer},
      {"ConstructorOrDestructor",
       HighlightingModifier::ConstructorOrDestructor},
      {"UserDefined", HighlightingModifier::UserDefined},
      {"FunctionScope", HighlightingModifier::FunctionScope},
      {"ClassScope", HighlightingModifier::ClassScope},
      {"FileScope", HighlightingModifier::FileScope},
      {"GlobalScope", HighlightingModifier::GlobalScope},
      {"Documentation", HighlightingModifier::Documentation},
      {"Injected", HighlightingModifier::Injected},
      {"IntraDocLink", HighlightingModifier::IntraDocLink},
  };

  auto It = Lookup.find(Name);
  return It != Lookup.end() ? std::make_optional(It->getValue()) : std::nullopt;
}

bool operator==(const HighlightingToken &L, const HighlightingToken &R) {
  return std::tie(L.R, L.Kind, L.Modifiers) ==
         std::tie(R.R, R.Kind, R.Modifiers);
}
bool operator<(const HighlightingToken &L, const HighlightingToken &R) {
  return std::tie(L.R, L.Kind, L.Modifiers) <
         std::tie(R.R, R.Kind, R.Modifiers);
}

std::vector<SemanticToken>
toSemanticTokens(llvm::ArrayRef<HighlightingToken> Tokens,
                 llvm::StringRef Code) {
  assert(llvm::is_sorted(Tokens));
  std::vector<SemanticToken> Result;
  // In case we split a HighlightingToken into multiple tokens (e.g. because it
  // was spanning multiple lines), this tracks the last one. This prevents
  // having a copy all the time.
  HighlightingToken Scratch;
  const HighlightingToken *Last = nullptr;
  for (const HighlightingToken &Tok : Tokens) {
    Result.emplace_back();
    SemanticToken *Out = &Result.back();
    // deltaStart/deltaLine are relative if possible.
    if (Last) {
      assert(Tok.R.start.line >= Last->R.end.line);
      Out->deltaLine = Tok.R.start.line - Last->R.end.line;
      if (Out->deltaLine == 0) {
        assert(Tok.R.start.character >= Last->R.start.character);
        Out->deltaStart = Tok.R.start.character - Last->R.start.character;
      } else {
        Out->deltaStart = Tok.R.start.character;
      }
    } else {
      Out->deltaLine = Tok.R.start.line;
      Out->deltaStart = Tok.R.start.character;
    }
    Out->tokenType = static_cast<unsigned>(Tok.Kind);
    Out->tokenModifiers = Tok.Modifiers;
    Last = &Tok;

    if (Tok.R.end.line == Tok.R.start.line) {
      Out->length = Tok.R.end.character - Tok.R.start.character;
    } else {
      // If the token spans a line break, split it into multiple pieces for each
      // line.
      // This is slow, but multiline tokens are rare.
      // FIXME: There's a client capability for supporting multiline tokens,
      // respect that.
      auto TokStartOffset = llvm::cantFail(positionToOffset(Code, Tok.R.start));
      // Note that the loop doesn't cover the last line, which has a special
      // length.
      for (int I = Tok.R.start.line; I < Tok.R.end.line; ++I) {
        auto LineEnd = Code.find('\n', TokStartOffset);
        assert(LineEnd != Code.npos);
        Out->length = LineEnd - TokStartOffset;
        // Token continues on next line, right after the line break.
        TokStartOffset = LineEnd + 1;
        Result.emplace_back();
        Out = &Result.back();
        *Out = Result[Result.size() - 2];
        // New token starts at the first column of the next line.
        Out->deltaLine = 1;
        Out->deltaStart = 0;
      }
      // This is the token on last line.
      Out->length = Tok.R.end.character;
      // Update the start location for last token, as that's used in the
      // relative delta calculation for following tokens.
      Scratch = *Last;
      Scratch.R.start.line = Tok.R.end.line;
      Scratch.R.start.character = 0;
      Last = &Scratch;
    }
  }
  return Result;
}
llvm::StringRef toSemanticTokenType(HighlightingKind Kind) {
  switch (Kind) {
  case HighlightingKind::Variable:
  case HighlightingKind::LocalVariable:
  case HighlightingKind::StaticField:
    return "variable";
  case HighlightingKind::Parameter:
    return "parameter";
  case HighlightingKind::Function:
    return "function";
  case HighlightingKind::Method:
    return "method";
  case HighlightingKind::StaticMethod:
    // FIXME: better method with static modifier?
    return "function";
  case HighlightingKind::Field:
    return "property";
  case HighlightingKind::Class:
    return "class";
  case HighlightingKind::Interface:
    return "interface";
  case HighlightingKind::Enum:
    return "enum";
  case HighlightingKind::EnumConstant:
    return "enumMember";
  case HighlightingKind::Typedef:
  case HighlightingKind::Type:
    return "type";
  case HighlightingKind::Unknown:
    return "unknown"; // nonstandard
  case HighlightingKind::Namespace:
    return "namespace";
  case HighlightingKind::TemplateParameter:
    return "typeParameter";
  case HighlightingKind::Concept:
    return "concept"; // nonstandard
  case HighlightingKind::Primitive:
    return "type";
  case HighlightingKind::Macro:
    return "macro";
  case HighlightingKind::Modifier:
    return "modifier";
  case HighlightingKind::Operator:
    return "operator";
  case HighlightingKind::Bracket:
    return "bracket";
  case HighlightingKind::Label:
    return "label";
  case HighlightingKind::InactiveCode:
    return "comment";
  case HighlightingKind::String:
    return "string";
  case HighlightingKind::Keyword:
    return "keyword";
  case HighlightingKind::Number:
    return "number";
  case HighlightingKind::Regexp:
    return "regexp";
  case HighlightingKind::Decorator:
    return "decorator";
  case HighlightingKind::Event:
    return "event";
  case HighlightingKind::Comment:
    return "comment";
  }
  llvm_unreachable("unhandled HighlightingKind");
}

llvm::StringRef toSemanticTokenModifier(HighlightingModifier Modifier) {
  switch (Modifier) {
  case HighlightingModifier::Declaration:
    return "declaration";
  case HighlightingModifier::Definition:
    return "definition";
  case HighlightingModifier::Deprecated:
    return "deprecated";
  case HighlightingModifier::Readonly:
    return "readonly";
  case HighlightingModifier::Static:
    return "static";
  case HighlightingModifier::Deduced:
    return "deduced"; // nonstandard
  case HighlightingModifier::Abstract:
    return "abstract";
  case HighlightingModifier::Virtual:
    return "virtual";
  case HighlightingModifier::DependentName:
    return "dependentName"; // nonstandard
  case HighlightingModifier::DefaultLibrary:
    return "defaultLibrary";
  case HighlightingModifier::UsedAsMutableReference:
    return "usedAsMutableReference"; // nonstandard
  case HighlightingModifier::UsedAsMutablePointer:
    return "usedAsMutablePointer"; // nonstandard
  case HighlightingModifier::ConstructorOrDestructor:
    return "constructorOrDestructor"; // nonstandard
  case HighlightingModifier::UserDefined:
    return "userDefined"; // nonstandard
  case HighlightingModifier::FunctionScope:
    return "functionScope"; // nonstandard
  case HighlightingModifier::ClassScope:
    return "classScope"; // nonstandard
  case HighlightingModifier::FileScope:
    return "fileScope"; // nonstandard
  case HighlightingModifier::GlobalScope:
    return "globalScope"; // nonstandard
  case HighlightingModifier::Documentation:
    return "documentation";
  case HighlightingModifier::Injected:
    return "injected"; // nonstandard
  case HighlightingModifier::IntraDocLink:
    return "intraDocLink"; // nonstandard
  }
  llvm_unreachable("unhandled HighlightingModifier");
}

std::vector<SemanticTokensEdit>
diffTokens(llvm::ArrayRef<SemanticToken> Old,
           llvm::ArrayRef<SemanticToken> New) {
  // For now, just replace everything from the first-last modification.
  // FIXME: use a real diff instead, this is bad with include-insertion.

  unsigned Offset = 0;
  while (!Old.empty() && !New.empty() && Old.front() == New.front()) {
    ++Offset;
    Old = Old.drop_front();
    New = New.drop_front();
  }
  while (!Old.empty() && !New.empty() && Old.back() == New.back()) {
    Old = Old.drop_back();
    New = New.drop_back();
  }

  if (Old.empty() && New.empty())
    return {};
  SemanticTokensEdit Edit;
  Edit.startToken = Offset;
  Edit.deleteTokens = Old.size();
  Edit.tokens = New;
  return {std::move(Edit)};
}

std::vector<Range> getInactiveRegions(ParsedAST &AST) {
  std::vector<Range> SkippedRanges(std::move(AST.getMacros().SkippedRanges));
  const auto &SM = AST.getSourceManager();
  StringRef MainCode = SM.getBufferOrFake(SM.getMainFileID()).getBuffer();
  std::vector<Range> InactiveRegions;
  for (const Range &Skipped : SkippedRanges) {
    Range Inactive = Skipped;
    // Sometimes, SkippedRanges contains a range ending at position 0
    // of a line. Clients that apply whole-line styles will treat that
    // line as inactive which is not desirable, so adjust the ending
    // position to be the end of the previous line.
    if (Inactive.end.character == 0 && Inactive.end.line > 0) {
      --Inactive.end.line;
    }
    // Exclude the directive lines themselves from the range.
    if (Inactive.end.line >= Inactive.start.line + 2) {
      ++Inactive.start.line;
      --Inactive.end.line;
    } else {
      // range would be empty, e.g. #endif on next line after #ifdef
      continue;
    }
    // Since we've adjusted the ending line, we need to recompute the
    // column to reflect the end of that line.
    if (auto EndOfLine = endOfLine(MainCode, Inactive.end.line)) {
      Inactive.end = *EndOfLine;
    } else {
      elog("Failed to determine end of line: {0}", EndOfLine.takeError());
      continue;
    }
    InactiveRegions.push_back(Inactive);
  }
  return InactiveRegions;
}

} // namespace clangd
} // namespace clang
