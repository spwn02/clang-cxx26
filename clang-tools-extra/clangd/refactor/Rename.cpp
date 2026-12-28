//===--- Rename.cpp - Symbol-rename refactorings -----------------*- C++-*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "refactor/Rename.h"
#include "AST.h"
#include "FindTarget.h"
#include "MacroRecords.h"
#include "ParsedAST.h"
#include "QuoteToken.h"
#include "Selection.h"
#include "SourceCode.h"
#include "index/SymbolCollector.h"
#include "support/Logger.h"
#include "support/Trace.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/ASTTypeTraits.h"
#include "clang/AST/Decl.h"
#include "clang/AST/DeclBase.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclObjC.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DeclarationName.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ParentMapContext.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/Stmt.h"
#include "clang/Basic/CharInfo.h"
#include "clang/Basic/LLVM.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Tooling/Syntax/Tokens.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallSet.h"
#include "llvm/ADT/StringExtras.h"
#include "llvm/ADT/StringMap.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/JSON.h"
#include <algorithm>
#include <cctype>
#include <optional>

namespace clang {
namespace clangd {
namespace {

std::optional<std::string> filePath(const SymbolLocation &Loc,
                                    llvm::StringRef HintFilePath) {
  if (!Loc)
    return std::nullopt;
  auto Path = URI::resolve(Loc.FileURI, HintFilePath);
  if (!Path) {
    elog("Could not resolve URI {0}: {1}", Loc.FileURI, Path.takeError());
    return std::nullopt;
  }

  return *Path;
}

// Returns true if the given location is expanded from any macro body.
bool isInMacroBody(const SourceManager &SM, SourceLocation Loc) {
  while (Loc.isMacroID()) {
    if (SM.isMacroBodyExpansion(Loc))
      return true;
    Loc = SM.getImmediateMacroCallerLoc(Loc);
  }

  return false;
}

// Canonical declarations help simplify the process of renaming. Examples:
// - Template's canonical decl is the templated declaration (i.e.
//   ClassTemplateDecl is canonicalized to its child CXXRecordDecl,
//   FunctionTemplateDecl - to child FunctionDecl)
// - Given a constructor/destructor, canonical declaration is the parent
//   CXXRecordDecl because we want to rename both type name and its ctor/dtor.
// - All specializations are canonicalized to the primary template. For example:
//
//    template <typename T, int U>
//    bool Foo = true; (1)
//
//    template <typename T>
//    bool Foo<T, 0> = true; (2)
//
//    template <>
//    bool Foo<int, 0> = true; (3)
//
// Here, both partial (2) and full (3) specializations are canonicalized to (1)
// which ensures all three of them are renamed.
const NamedDecl *canonicalRenameDecl(const NamedDecl *D) {
  if (const auto *VarTemplate = dyn_cast<VarTemplateSpecializationDecl>(D))
    return canonicalRenameDecl(
        VarTemplate->getSpecializedTemplate()->getTemplatedDecl());
  if (const auto *Template = dyn_cast<TemplateDecl>(D))
    if (const NamedDecl *TemplatedDecl = Template->getTemplatedDecl())
      return canonicalRenameDecl(TemplatedDecl);
  if (const auto *ClassTemplateSpecialization =
          dyn_cast<ClassTemplateSpecializationDecl>(D))
    return canonicalRenameDecl(
        ClassTemplateSpecialization->getSpecializedTemplate()
            ->getTemplatedDecl());
  if (const auto *Method = dyn_cast<CXXMethodDecl>(D)) {
    if (Method->getDeclKind() == Decl::Kind::CXXConstructor ||
        Method->getDeclKind() == Decl::Kind::CXXDestructor)
      return canonicalRenameDecl(Method->getParent());
    if (const FunctionDecl *InstantiatedMethod =
            Method->getInstantiatedFromMemberFunction())
      return canonicalRenameDecl(InstantiatedMethod);
    // FIXME(kirillbobyrev): For virtual methods with
    // size_overridden_methods() > 1, this will not rename all functions it
    // overrides, because this code assumes there is a single canonical
    // declaration.
    if (Method->isVirtual() && Method->size_overridden_methods())
      return canonicalRenameDecl(*Method->overridden_methods().begin());
  }
  if (const auto *Function = dyn_cast<FunctionDecl>(D))
    if (const FunctionTemplateDecl *Template = Function->getPrimaryTemplate())
      return canonicalRenameDecl(Template);
  if (const auto *Field = dyn_cast<FieldDecl>(D)) {
    // This is a hacky way to do something like
    // CXXMethodDecl::getInstantiatedFromMemberFunction for the field because
    // Clang AST does not store relevant information about the field that is
    // instantiated.
    const auto *FieldParent =
        dyn_cast_or_null<CXXRecordDecl>(Field->getParent());
    if (!FieldParent)
      return Field->getCanonicalDecl();
    FieldParent = FieldParent->getTemplateInstantiationPattern();
    // Field is not instantiation.
    if (!FieldParent || Field->getParent() == FieldParent)
      return Field->getCanonicalDecl();
    for (const FieldDecl *Candidate : FieldParent->fields())
      if (Field->getDeclName() == Candidate->getDeclName())
        return Candidate->getCanonicalDecl();
    elog("FieldParent should have field with the same name as Field.");
  }
  if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (const VarDecl *OriginalVD = VD->getInstantiatedFromStaticDataMember())
      return canonicalRenameDecl(OriginalVD);
  }
  if (const auto *UD = dyn_cast<UsingShadowDecl>(D)) {
    if (const auto *TargetDecl = UD->getTargetDecl())
      return canonicalRenameDecl(TargetDecl);
  }
  return dyn_cast<NamedDecl>(D->getCanonicalDecl());
}

// Some AST nodes can reference multiple declarations. We try to pick the
// relevant one to rename here.
const NamedDecl *pickInterestingTarget(const NamedDecl *D) {
  // We only support renaming the class name, not the category name. This has
  // to be done outside of canonicalization since we don't want a category name
  // reference to be canonicalized to the class.
  if (const auto *CD = dyn_cast<ObjCCategoryDecl>(D))
    if (const auto CI = CD->getClassInterface())
      return CI;
  return D;
}

llvm::DenseSet<const NamedDecl *> locateDeclAt(ParsedAST &AST,
                                               SourceLocation TokenStartLoc) {
  unsigned Offset =
      AST.getSourceManager().getDecomposedSpellingLoc(TokenStartLoc).second;

  SelectionTree Selection = SelectionTree::createRight(
      AST.getASTContext(), AST.getTokens(), Offset, Offset);
  const SelectionTree::Node *SelectedNode = Selection.commonAncestor();
  if (!SelectedNode)
    return {};

  llvm::DenseSet<const NamedDecl *> Result;
  for (const NamedDecl *D :
       targetDecl(SelectedNode->ASTNode,
                  DeclRelation::Alias | DeclRelation::TemplatePattern,
                  AST.getHeuristicResolver())) {
    D = pickInterestingTarget(D);
    Result.insert(canonicalRenameDecl(D));
  }
  return Result;
}

void filterRenameTargets(llvm::DenseSet<const NamedDecl *> &Decls) {
  // For something like
  //     namespace ns { void foo(); }
  //     void bar() { using ns::f^oo; foo(); }
  // locateDeclAt() will return a UsingDecl and foo's actual declaration.
  // For renaming, we're only interested in foo's declaration, so drop the other
  // one. There should never be more than one UsingDecl here, otherwise the
  // rename would be ambiguos anyway.
  auto UD = llvm::find_if(
      Decls, [](const NamedDecl *D) { return llvm::isa<UsingDecl>(D); });
  if (UD != Decls.end()) {
    Decls.erase(UD);
  }
}

// By default, we exclude symbols from system headers and protobuf symbols as
// renaming these symbols would change system/generated files which are unlikely
// to be good candidates for modification.
bool isExcluded(const NamedDecl &RenameDecl) {
  const auto &SM = RenameDecl.getASTContext().getSourceManager();
  return SM.isInSystemHeader(RenameDecl.getLocation()) ||
         isProtoFile(RenameDecl.getLocation(), SM);
}

// A symbol that can only be named inside one declaration of the main file:
// function-local symbols, and the parameters of a requires-expression, which
// belong to its body rather than to a function.
bool isLocalSymbol(const NamedDecl &RenameDecl) {
  if (RenameDecl.getParentFunctionOrMethod())
    return true;
  for (const DeclContext *DC = RenameDecl.getDeclContext(); DC;
       DC = DC->getParent())
    if (isa<RequiresExprBodyDecl>(DC))
      return true;
  return false;
}

enum class ReasonToReject {
  NoSymbolFound,
  NoIndexProvided,
  NonIndexable,
  UnsupportedSymbol,
  AmbiguousSymbol,

  // name validation. FIXME: reconcile with InvalidName
  SameName,
};

std::optional<ReasonToReject> renameable(const NamedDecl &RenameDecl,
                                         StringRef MainFilePath,
                                         const SymbolIndex *Index,
                                         const RenameOptions &Opts) {
  trace::Span Tracer("Renameable");
  if (!Opts.RenameVirtual) {
    if (const auto *S = llvm::dyn_cast<CXXMethodDecl>(&RenameDecl)) {
      if (S->isVirtual())
        return ReasonToReject::UnsupportedSymbol;
    }
  }
  // We allow renaming ObjC methods although they don't have a simple
  // identifier.
  const auto *ID = RenameDecl.getIdentifier();
  if (!ID && !isa<ObjCMethodDecl>(&RenameDecl))
    return ReasonToReject::UnsupportedSymbol;
  // Filter out symbols that are unsupported in both rename modes.
  if (const auto *FD = llvm::dyn_cast<FunctionDecl>(&RenameDecl)) {
    if (FD->isOverloadedOperator())
      return ReasonToReject::UnsupportedSymbol;
  }
  // function-local symbols is safe to rename.
  if (isLocalSymbol(RenameDecl))
    return std::nullopt;

  if (isExcluded(RenameDecl))
    return ReasonToReject::UnsupportedSymbol;

  // Check whether the symbol being rename is indexable.
  auto &ASTCtx = RenameDecl.getASTContext();
  bool MainFileIsHeader = isHeaderFile(MainFilePath, ASTCtx.getLangOpts());
  bool DeclaredInMainFile =
      isInsideMainFile(RenameDecl.getBeginLoc(), ASTCtx.getSourceManager());
  bool IsMainFileOnly = true;
  if (MainFileIsHeader)
    // main file is a header, the symbol can't be main file only.
    IsMainFileOnly = false;
  else if (!DeclaredInMainFile)
    IsMainFileOnly = false;
  // If the symbol is not indexable, we disallow rename.
  if (!SymbolCollector::shouldCollectSymbol(
          RenameDecl, RenameDecl.getASTContext(), SymbolCollector::Options(),
          IsMainFileOnly))
    return ReasonToReject::NonIndexable;

  return std::nullopt;
}

llvm::Error makeError(ReasonToReject Reason) {
  auto Message = [](ReasonToReject Reason) {
    switch (Reason) {
    case ReasonToReject::NoSymbolFound:
      return "there is no symbol at the given location";
    case ReasonToReject::NoIndexProvided:
      return "no index provided";
    case ReasonToReject::NonIndexable:
      return "symbol may be used in other files (not eligible for indexing)";
    case ReasonToReject::UnsupportedSymbol:
      return "symbol is not a supported kind (e.g. macro)";
    case ReasonToReject::AmbiguousSymbol:
      return "there are multiple symbols at the given location";
    case ReasonToReject::SameName:
      return "new name is the same as the old name";
    }
    llvm_unreachable("unhandled reason kind");
  };
  return error("Cannot rename symbol: {0}", Message(Reason));
}

struct QuoteTokenOccurrence {
  SourceLocation Loc;
  size_t Offset;
  unsigned Line;
  unsigned Column;
};

class QuoteTokenVisitor : public RecursiveASTVisitor<QuoteTokenVisitor> {
public:
  QuoteTokenVisitor(const SourceManager &SM, llvm::StringRef Name,
                    const FunctionDecl *LocalFunction,
                    SourceLocation MatchLoc = {})
      : SM(SM), Name(Name), LocalFunction(LocalFunction), MatchLoc(MatchLoc) {}

  bool VisitCXXTokenSequenceExpr(CXXTokenSequenceExpr *E) {
    if (!MatchLoc.isValid() && LocalFunction &&
        !isInLocalFunction(E->getOperatorLoc()))
      return true;
    auto Tokens = E->getTokenSequence();
    llvm::SmallDenseSet<unsigned, 4> ParamIndices;
    for (const TokenSequenceParamBinding &Binding : E->getParamBindings())
      ParamIndices.insert(Binding.TokenIndex);
    for (unsigned I = 0; I < Tokens.size(); ++I) {
      const Token &Tok = Tokens[I];
      // Interpolation nodes are ordinary AST expressions. Their tokens must
      // not be mistaken for text captured by the quote.
      if (Tok.is(tok::annot_token_seq_expr) || ParamIndices.contains(I) ||
          !Tok.is(tok::identifier) || !Tok.getIdentifierInfo() ||
          Tok.getIdentifierInfo()->getName() != Name)
        continue;
      SourceLocation Loc = Tok.getLocation();
      if (Loc.isInvalid() || !Loc.isFileID())
        continue;
      if (MatchLoc.isValid() ? Loc != MatchLoc : !isInsideMainFile(Loc, SM))
        continue;
      PresumedLoc PLoc = SM.getPresumedLoc(Loc);
      if (PLoc.isInvalid())
        continue;
      size_t Offset = SM.getFileOffset(Loc);
      if (!First || Offset < First->Offset)
        First = QuoteTokenOccurrence{Loc, Offset, PLoc.getLine(),
                                     PLoc.getColumn()};
      break;
    }
    return true;
  }

  std::optional<QuoteTokenOccurrence> first() const { return First; }

private:
  bool isInLocalFunction(SourceLocation Loc) const {
    if (!LocalFunction || !LocalFunction->hasBody())
      return false;
    SourceLocation Begin =
        SM.getSpellingLoc(LocalFunction->getBody()->getBeginLoc());
    SourceLocation End =
        SM.getSpellingLoc(LocalFunction->getBody()->getEndLoc());
    Loc = SM.getSpellingLoc(Loc);
    if (Begin.isInvalid() || End.isInvalid() || Loc.isInvalid() ||
        SM.getFileID(Begin) != SM.getFileID(End) ||
        SM.getFileID(Begin) != SM.getFileID(Loc))
      return false;
    unsigned Offset = SM.getFileOffset(Loc);
    return SM.getFileOffset(Begin) <= Offset && Offset <= SM.getFileOffset(End);
  }

  const SourceManager &SM;
  llvm::StringRef Name;
  const FunctionDecl *LocalFunction;
  SourceLocation MatchLoc;
  std::optional<QuoteTokenOccurrence> First;
};

// Cross-file rename does not build ASTs for every affected file. Scan edited
// buffers for quote bodies, skipping interpolation holes because those
// identifiers are normal C++ references. Injection references in available
// ASTs are checked separately against their expression-macro definitions.
std::optional<QuoteTokenOccurrence> findQuoteTokenInText(llvm::StringRef Code,
                                                         llvm::StringRef Name) {
  auto IsIdentStart = [](char C) {
    return std::isalpha(static_cast<unsigned char>(C)) || C == '_';
  };
  auto IsIdentContinue = [&](char C) {
    return IsIdentStart(C) || std::isdigit(static_cast<unsigned char>(C));
  };
  auto SkipQuoted = [&](size_t &Pos, char Quote) {
    ++Pos;
    while (Pos < Code.size()) {
      if (Code[Pos] == '\\') {
        Pos = std::min(Pos + 2, Code.size());
        continue;
      }
      if (Code[Pos++] == Quote)
        break;
    }
  };
  auto IsPPNumberSeparator = [&](size_t Pos) {
    if (Pos == 0 || !std::isxdigit(static_cast<unsigned char>(Code[Pos - 1])))
      return false;
    // A pp-number starts with a digit, or with '.' followed by a digit. Walk
    // back over the pp-number characters so digits embedded in an identifier
    // do not make an apostrophe look like a digit separator.
    size_t Begin = Pos - 1;
    while (Begin > 0 && (IsIdentContinue(Code[Begin - 1]) ||
                         Code[Begin - 1] == '.' || Code[Begin - 1] == '\''))
      --Begin;
    return std::isdigit(static_cast<unsigned char>(Code[Begin])) ||
           (Code[Begin] == '.' && Begin + 1 < Pos &&
            std::isdigit(static_cast<unsigned char>(Code[Begin + 1])));
  };
  auto SkipCommentOrLiteral = [&](size_t &Pos) {
    if (Code.substr(Pos).starts_with("//")) {
      Pos = Code.find('\n', Pos);
      if (Pos == llvm::StringRef::npos)
        Pos = Code.size();
      return true;
    }
    if (Code.substr(Pos).starts_with("/*")) {
      size_t End = Code.find("*/", Pos + 2);
      Pos = End == llvm::StringRef::npos ? Code.size() : End + 2;
      return true;
    }
    if (Code[Pos] == '\'' && IsPPNumberSeparator(Pos))
      return false;
    if (Code[Pos] == '"' || Code[Pos] == '\'') {
      SkipQuoted(Pos, Code[Pos]);
      return true;
    }
    return false;
  };
  auto SkipInterpolation = [&](size_t &Pos) {
    Pos += 2; // \\(
    unsigned Depth = 1;
    while (Pos < Code.size() && Depth) {
      if (SkipCommentOrLiteral(Pos))
        continue;
      if (Code[Pos] == '(')
        ++Depth;
      else if (Code[Pos] == ')')
        --Depth;
      ++Pos;
    }
  };

  size_t Pos = 0;
  while (Pos < Code.size()) {
    if (SkipCommentOrLiteral(Pos))
      continue;
    if (!Code.substr(Pos).starts_with("^^{")) {
      ++Pos;
      continue;
    }
    size_t I = Pos + 3;
    unsigned BraceDepth = 1;
    while (I < Code.size() && BraceDepth) {
      if (SkipCommentOrLiteral(I))
        continue;
      if (Code[I] == '\\' && I + 1 < Code.size() && Code[I + 1] == '(') {
        SkipInterpolation(I);
        continue;
      }
      if (Code[I] == '{')
        ++BraceDepth;
      else if (Code[I] == '}')
        --BraceDepth;
      else if (IsIdentStart(Code[I])) {
        size_t Begin = I++;
        while (I < Code.size() && IsIdentContinue(Code[I]))
          ++I;
        if (Code.substr(Begin, I - Begin) == Name) {
          size_t Line = 1, LineStart = 0;
          for (size_t J = 0; J < Begin; ++J)
            if (Code[J] == '\n') {
              ++Line;
              LineStart = J + 1;
            }
          return QuoteTokenOccurrence{
              SourceLocation(), Begin, static_cast<unsigned>(Line),
              static_cast<unsigned>(Begin - LineStart + 1)};
        }
        continue;
      }
      ++I;
    }
    Pos = I;
  }
  return std::nullopt;
}

llvm::Error quoteRenameError(llvm::StringRef FilePath,
                             const QuoteTokenOccurrence &Occurrence,
                             llvm::StringRef Reason) {
  return error("Cannot rename symbol: quote would not be updated in file {0} "
               "at {1}:{2} ({3})",
               FilePath, Occurrence.Line, Occurrence.Column, Reason);
}

llvm::Error macroRenameError(llvm::StringRef FilePath,
                             const QuoteTokenOccurrence &Occurrence,
                             llvm::StringRef Reason) {
  return error("Cannot rename symbol: macro invocation would not be updated "
               "in file {0} at {1}:{2} ({3})",
               FilePath, Occurrence.Line, Occurrence.Column, Reason);
}

// Cross-file rename does not build ASTs for the other affected files, so
// nothing proves what an old-name identifier inside one of their macro
// invocations means: the first such token that is not one of the file's
// edits (Proven, its adjusted index ranges). The text is scanned without a
// preprocessor, a conservative limit: an invocation in an inactive region of
// the file refuses too, unlike in the main file.
std::optional<QuoteTokenOccurrence>
findMacroInvocationTokenInText(llvm::StringRef Code, llvm::StringRef Name,
                               llvm::ArrayRef<Range> Proven,
                               const LangOptions &LangOpts) {
  if (!Code.contains('!'))
    return std::nullopt;
  // FIXME: InMemoryFileAdapter crashes unless the buffer is null terminated!
  std::string NullTerminatedCode = Code.str();
  SourceManagerForFile FileSM("mock_file_name.cpp", NullTerminatedCode);
  const SourceManager &SM = FileSM.get();
  std::vector<syntax::Token> Tokens =
      syntax::tokenize(SM.getMainFileID(), SM, LangOpts);
  std::vector<std::pair<unsigned, unsigned>> Extents =
      macroInvocationExtents(Tokens, SM);
  for (const syntax::Token &Tok : Tokens) {
    if ((Tok.kind() != tok::identifier && Tok.kind() != tok::raw_identifier) ||
        Tok.text(SM) != Name)
      continue;
    unsigned Offset = SM.getFileOffset(Tok.location());
    if (llvm::none_of(Extents, [&](const std::pair<unsigned, unsigned> &E) {
          return E.first <= Offset && Offset < E.second;
        }))
      continue;
    // The ranges as collectIdentifierRanges makes them.
    if (llvm::is_contained(Proven,
                           halfOpenToRange(SM, Tok.range(SM).toCharRange(SM))))
      continue;
    return QuoteTokenOccurrence{SourceLocation(), Offset,
                                SM.getSpellingLineNumber(Tok.location()),
                                SM.getSpellingColumnNumber(Tok.location())};
  }
  return std::nullopt;
}

QuoteTokenOccurrence quoteOccurrence(const SourceManager &SM,
                                     SourceLocation Loc) {
  PresumedLoc PLoc = SM.getPresumedLoc(Loc);
  return {Loc, SM.getFileOffset(Loc), PLoc.isValid() ? PLoc.getLine() : 0,
          PLoc.isValid() ? PLoc.getColumn() : 0};
}

bool isInFunctionBody(const FunctionDecl *FD, SourceLocation Loc,
                      const SourceManager &SM) {
  if (!FD || !FD->hasBody())
    return true;
  SourceLocation Begin = SM.getSpellingLoc(FD->getBody()->getBeginLoc());
  SourceLocation End = SM.getSpellingLoc(FD->getBody()->getEndLoc());
  Loc = SM.getSpellingLoc(Loc);
  if (Begin.isInvalid() || End.isInvalid() || Loc.isInvalid() ||
      SM.getFileID(Begin) != SM.getFileID(End) ||
      SM.getFileID(Begin) != SM.getFileID(Loc))
    return false;
  unsigned Offset = SM.getFileOffset(Loc);
  return SM.getFileOffset(Begin) <= Offset && Offset <= SM.getFileOffset(End);
}

llvm::Expected<llvm::SmallVector<SourceLocation, 8>>
quoteTokenRenameEdits(ParsedAST &AST, const NamedDecl &ND,
                      llvm::StringRef MainFilePath) {
  llvm::SmallVector<SourceLocation, 8> Edits;
  const auto *Identifier = ND.getIdentifier();
  if (!Identifier)
    return Edits;
  const SourceManager &SM = AST.getSourceManager();
  const auto &LangOpts = AST.getASTContext().getLangOpts();
  const FunctionDecl *LocalFunction =
      dyn_cast_or_null<FunctionDecl>(ND.getParentFunctionOrMethod());
  llvm::StringRef Buffer = SM.getBufferData(SM.getMainFileID());
  // A token of an invocation that left a record (an argument) is decided by
  // the rename rule for identifiers in macro invocations when its quote does
  // not prove what it means (checkMacroInvocationTokens has run).
  auto InRecordedInvocation = [&](unsigned Offset) {
    return llvm::any_of(AST.getMacroRecordTable().invocations(),
                        [&](const MacroRecordTable::Invocation &I) {
                          return I.Range.Begin <= Offset &&
                                 Offset < I.Range.End;
                        });
  };
  for (const auto &Token : AST.getQuoteTokenTable().tokens()) {
    unsigned Offset = SM.getFileOffset(Token.Loc);
    if (Buffer.substr(Offset, Token.Length) != Identifier->getName() ||
        !isInFunctionBody(LocalFunction, Token.Loc, SM))
      continue;
    QuoteTokenOccurrence Occurrence = quoteOccurrence(SM, Token.Loc);
    if (isHeaderFile(MainFilePath, LangOpts))
      return quoteRenameError(MainFilePath, Occurrence,
                              "the quote is in a header");
    if (LangOpts.isCompilingModule())
      return quoteRenameError(MainFilePath, Occurrence,
                              "the quote is in a module interface");
    const auto &Resolution = Token.Result;
    if ((!Resolution.Expansions || Resolution.Ambiguous) &&
        InRecordedInvocation(Offset))
      continue;
    // A token with the symbol's name that we cannot prove refers to it must
    // refuse the rename: skipping it would silently leave it stale.
    if (!Resolution.Expansions)
      return quoteRenameError(MainFilePath, Occurrence,
                              "the token has no expansions");
    if (Resolution.Ambiguous)
      return quoteRenameError(MainFilePath, Occurrence,
                              "expansions resolve to different symbols");
    bool TargetsRenameDecl = llvm::any_of(
        Resolution.Targets, [&](const QuoteTokenTable::Target &Target) {
          return canonicalRenameDecl(Target.Decl) == &ND;
        });
    if (!TargetsRenameDecl)
      continue;
    if (Resolution.Targets.size() != 1 ||
        canonicalRenameDecl(Resolution.Targets.front().Decl) != &ND)
      return quoteRenameError(
          MainFilePath, Occurrence,
          "the token does not resolve to the renamed symbol");
    if (Resolution.Targets.front().Role != QuoteTokenRole::Reference)
      return quoteRenameError(MainFilePath, Occurrence,
                              "the token declares a symbol");
    Edits.push_back(Token.Loc);
  }
  return Edits;
}

// Every alternative of an or-pattern declares the same names, and the code
// after the pattern uses the name of the alternative that matched: the
// declarations in the alternatives are one entity, which a rename edits as a
// whole. The AST has a separate variable per alternative (and per
// instantiation of the pattern), and the uses belong to the first of them. This
// finds the variables that the or-pattern containing \p Var declares under the
// name of \p Var (the same position in every instantiation of the pattern
// identifies it).
class OrPatternSiblings : public RecursiveASTVisitor<OrPatternSiblings> {
public:
  OrPatternSiblings(const VarDecl &Var,
                    llvm::SmallPtrSetImpl<const NamedDecl *> &Siblings)
      : Var(Var), Siblings(Siblings) {}

  bool VisitMatchTestExpr(MatchTestExpr *Test) {
    scan(Test->getPattern());
    for (const MatchTestInstantiation &Instantiation :
         Test->getInstantiations())
      scan(Instantiation.Pattern);
    return true;
  }

  bool VisitMatchSelectExpr(MatchSelectExpr *Select) {
    for (const MatchCase &Case : Select->getCases())
      scan(Case.Pattern);
    for (const MatchCaseInstantiation &Case : Select->getCaseInstantiations())
      scan(Case.Pattern);
    return true;
  }

private:
  using Declarations = llvm::SmallVector<const VarDecl *, 4>;

  static void collectDeclarations(const MatchPattern *P,
                                  llvm::StringMap<Declarations> &ByName) {
    if (!P)
      return;
    if (const auto *Declaration = dyn_cast<DeclarationPattern>(P))
      if (const VarDecl *Declared = Declaration->getDeclaration();
          Declared && Declared->getIdentifier())
        ByName[Declared->getName()].push_back(Declared);
    for (const MatchPattern *Child : P->children())
      collectDeclarations(Child, ByName);
  }

  void scan(const MatchPattern *P) {
    if (!P)
      return;
    if (const auto *Or = dyn_cast<OrPattern>(P)) {
      llvm::StringMap<Declarations> ByName;
      for (const MatchPattern *Alternative : Or->alternatives())
        collectDeclarations(Alternative, ByName);
      // What the code after the pattern uses.
      for (const VarDecl *Binding : Or->bindings())
        if (Binding->getIdentifier())
          ByName[Binding->getName()].push_back(Binding);
      auto Group = ByName.find(Var.getName());
      if (Group != ByName.end() &&
          llvm::any_of(Group->second, [&](const VarDecl *Declared) {
            return Declared == &Var ||
                   Declared->getLocation() == Var.getLocation();
          }))
        Siblings.insert(Group->second.begin(), Group->second.end());
    }
    for (const MatchPattern *Child : P->children())
      scan(Child);
  }

  const VarDecl &Var;
  llvm::SmallPtrSetImpl<const NamedDecl *> &Siblings;
};

// The main-file location that renaming the name at Loc (an occurrence from
// findExplicitReferences) edits: a name spelled in a top-level macro argument
// counts, one in a macro body does not.
std::optional<SourceLocation> mainFileRenameLocation(const SourceManager &SM,
                                                     SourceLocation Loc) {
  if (Loc.isMacroID()) {
    if (isInMacroBody(SM, Loc))
      return std::nullopt;
    Loc = SM.getSpellingLoc(Loc);
  }
  // Filter out locations not from main file.
  // We traverse only main file decls, but locations could come from an
  // non-preamble #include file e.g.
  //   void test() {
  //     int f^oo;
  //     #include "use_foo.inc"
  //   }
  if (!isInsideMainFile(Loc, SM))
    return std::nullopt;
  return Loc;
}

// The main file's tokens that name a declaration, or a reference, of any
// decl, by offset, each with the decls it names (a spliced token can name
// several).
llvm::DenseMap<unsigned, llvm::SmallVector<const NamedDecl *, 1>>
referencedTokenDecls(ParsedAST &AST) {
  const SourceManager &SM = AST.getSourceManager();
  llvm::DenseMap<unsigned, llvm::SmallVector<const NamedDecl *, 1>> Result;
  for (Decl *TopLevelDecl : AST.getLocalTopLevelDecls())
    findExplicitReferences(
        TopLevelDecl,
        [&](ReferenceLoc Ref) {
          if (Ref.Targets.empty())
            return;
          if (std::optional<SourceLocation> Loc =
                  mainFileRenameLocation(SM, Ref.NameLoc)) {
            llvm::SmallVector<const NamedDecl *, 1> &Decls =
                Result[SM.getFileOffset(*Loc)];
            for (const NamedDecl *D : Ref.Targets)
              if (!llvm::is_contained(Decls, D))
                Decls.push_back(D);
          }
        },
        AST.getHeuristicResolver());
  return Result;
}

// The spelled token a reference record's extent is, or null when it spans
// several tokens.
const syntax::Token *recordedToken(ParsedAST &AST,
                                   const MacroRecordTable::Extent &E) {
  const SourceManager &SM = AST.getSourceManager();
  const syntax::Token *Tok = AST.getTokens().spelledTokenContaining(
      SM.getComposedLoc(SM.getMainFileID(), E.Begin));
  if (!Tok || SM.getFileOffset(Tok->location()) != E.Begin ||
      E.Begin + Tok->length() != E.End)
    return nullptr;
  return Tok;
}

QuoteTokenOccurrence extentOccurrence(const SourceManager &SM,
                                      const MacroRecordTable::Extent &E) {
  return quoteOccurrence(SM, SM.getComposedLoc(SM.getMainFileID(), E.Begin));
}

// Why renaming the entity of a record with rename_through cannot rename the
// record's token, if it cannot: the token must be a single one, spelled as
// the entity's name.
std::optional<std::string>
renameThroughRefusal(ParsedAST &AST, const MacroRecordTable::Extent &E,
                     llvm::StringRef Name) {
  const syntax::Token *Tok = recordedToken(AST, E);
  if (!Tok)
    return std::string("the reference spans several tokens");
  if (Tok->text(AST.getSourceManager()) != Name)
    return llvm::formatv("the token's spelling differs from '{0}'", Name).str();
  return std::nullopt;
}

// The stretch of the main file in which a function-local symbol can be
// named: the definition of the outermost function around it, declarator
// included (a parameter can be named in the parameter list or a trailing
// return type). None when the symbol is not declared in a function (a member
// of a local class can be named through a deduced return type), when it is a
// template parameter (named in a template head, before the function's range:
// default template arguments, a leading requires-clause), or when that
// function is not written as one stretch of the main file (a lambda outside
// any function, or a definition from a macro expansion).
std::optional<std::pair<unsigned, unsigned>>
localSymbolScope(const NamedDecl &ND, const SourceManager &SM) {
  if (!ND.getDeclContext()->isFunctionOrMethod() || ND.isTemplateParameter())
    return std::nullopt;
  const DeclContext *Outermost = nullptr;
  for (const DeclContext *DC = ND.getParentFunctionOrMethod(); DC;
       DC = Decl::castFromDeclContext(DC)->getParentFunctionOrMethod())
    Outermost = DC;
  const auto *Function = dyn_cast_or_null<FunctionDecl>(Outermost);
  if (!Function || isLambdaCallOperator(Function))
    return std::nullopt;
  SourceRange R = Function->getSourceRange();
  if (R.isInvalid() || R.getBegin().isMacroID() || R.getEnd().isMacroID() ||
      SM.getFileID(R.getBegin()) != SM.getMainFileID() ||
      SM.getFileID(R.getEnd()) != SM.getMainFileID())
    return std::nullopt;
  unsigned Begin = SM.getFileOffset(R.getBegin());
  unsigned End = SM.getFileOffset(R.getEnd());
  if (End < Begin)
    return std::nullopt;
  return std::make_pair(Begin, End);
}

// Whether Offset is on the (logical) line of a preprocessor directive.
bool onDirectiveLine(llvm::StringRef Code, unsigned Offset) {
  auto LineStart = [&](size_t At) {
    size_t Newline = Code.rfind('\n', At);
    return Newline == llvm::StringRef::npos ? 0 : Newline + 1;
  };
  size_t Start = LineStart(Offset);
  // A line continues the one before it when that one ends in a backslash.
  while (Start != 0 && Code.substr(0, Start - 1).rtrim('\r').ends_with("\\"))
    Start = LineStart(Start - 1);
  return Code.substr(Start).ltrim(" \t\f\v").starts_with("#");
}

// The proofs of the rename rule for identifiers in macro invocations that
// hold whatever is renamed, by main-file offset: a token in an inactive
// preprocessor region (the rest of the rename ignores inactive code too), a
// quote token whose expansions resolve it to one symbol, and the location of
// any decl's declaration or reference in the AST. Those locations are
// collected once, when first asked.
class MacroTokenProof {
public:
  explicit MacroTokenProof(ParsedAST &AST) : AST(AST) {}

  bool inactive(unsigned Offset) const {
    const std::vector<Range> &Skipped = AST.getMacros().SkippedRanges;
    if (Skipped.empty())
      return false;
    const SourceManager &SM = AST.getSourceManager();
    Position P =
        offsetToPosition(SM.getBufferData(SM.getMainFileID()), Offset);
    return llvm::any_of(Skipped, [&](const Range &R) { return R.contains(P); });
  }

  bool operator()(unsigned Offset) {
    if (inactive(Offset))
      return true;
    const SourceManager &SM = AST.getSourceManager();
    SourceLocation Loc = SM.getComposedLoc(SM.getMainFileID(), Offset);
    if (const QuoteTokenTable::Resolution *R =
            AST.getQuoteTokenTable().lookup(Loc, SM);
        R && R->Expansions && !R->Ambiguous && R->Targets.size() == 1)
      return true;
    return !referenced(Offset).empty();
  }

  // The decls the AST declares or references at the token.
  llvm::ArrayRef<const NamedDecl *> referenced(unsigned Offset) {
    if (!Referenced)
      Referenced = referencedTokenDecls(AST);
    auto It = Referenced->find(Offset);
    if (It == Referenced->end())
      return {};
    return It->second;
  }

private:
  ParsedAST &AST;
  std::optional<
      llvm::DenseMap<unsigned, llvm::SmallVector<const NamedDecl *, 1>>>
      Referenced;
};

// The rename rule for identifiers in macro invocations of the main file: a
// token spelled like the renamed symbol that nothing proves to be another
// symbol's, or to be left alone by the macro, refuses the rename. Proven:
// the location of any decl's declaration or reference in the AST (edited
// when the decl is the renamed one), a quote token whose expansions resolve
// it to one symbol, an agreeing reference record, a member of an agreeing
// link group that is not truncated (the join decides it), or an invocation
// that expanded and kept its records. Not considered: a token in an inactive
// preprocessor region (the rest of the rename ignores inactive code too),
// and, for a function-local symbol, a token outside its function, unless it
// is in a directive (a #define can be expanded inside the function).
llvm::Error checkMacroInvocationTokens(ParsedAST &AST,
                                       const NamedDecl &RenameDecl,
                                       llvm::StringRef MainFilePath) {
  const IdentifierInfo *Identifier = RenameDecl.getIdentifier();
  if (!Identifier)
    return llvm::Error::success();
  const SourceManager &SM = AST.getSourceManager();
  llvm::StringRef Code = SM.getBufferData(SM.getMainFileID());
  std::optional<std::pair<unsigned, unsigned>> Scope =
      localSymbolScope(RenameDecl, SM);
  auto OutsideScope = [&](unsigned Offset) {
    return Scope && (Offset < Scope->first || Offset > Scope->second) &&
           !onDirectiveLine(Code, Offset);
  };
  MacroTokenProof AnySymbol(AST);
  auto Proven = [&](unsigned Offset) {
    return OutsideScope(Offset) || AnySymbol(Offset);
  };
  std::vector<MacroRecordTable::Unproven> Unproven =
      AST.getMacroRecordTable().unprovenOccurrences(
          Identifier->getName(),
          AST.getTokens().spelledTokens(SM.getMainFileID()), SM, Proven);
  // Disagreeing records refuse before Proven is asked.
  llvm::erase_if(Unproven, [&](const MacroRecordTable::Unproven &U) {
    return OutsideScope(U.Offset) || AnySymbol.inactive(U.Offset);
  });
  if (Unproven.empty())
    return llvm::Error::success();
  return macroRenameError(
      MainFilePath,
      quoteOccurrence(
          SM, SM.getComposedLoc(SM.getMainFileID(), Unproven.front().Offset)),
      Unproven.front().Reason);
}

// Reference records decide the tokens they cover (K3). Every agreeing
// reference to the renamed symbol with rename_through is edited, when it is
// one token spelled like the symbol, and refuses the rename otherwise. An
// occurrence (AST or quote) under an agreeing record is edited only when
// that record is such a reference: the macro owns what the token means, so a
// record without rename_through, or one naming another entity whatever its
// rename flag, leaves the token alone ("K3 beats an anchor"). An occurrence
// under disagreeing records refuses the rename.
llvm::Error applyMacroReferences(ParsedAST &AST, const NamedDecl &RenameDecl,
                                 llvm::StringRef MainFilePath,
                                 std::vector<SourceLocation> &Locs) {
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Records = AST.getMacroRecordTable();
  auto RenamesThrough = [&](const MacroRecordTable::Reference &Ref) {
    return Ref.RenameThrough && canonicalRenameDecl(Ref.Entity) == &RenameDecl;
  };
  std::vector<SourceLocation> Kept;
  for (SourceLocation Loc : Locs) {
    MacroRecordTable::ReferenceLookup Lookup = Records.referenceAt(Loc, SM);
    if (Lookup.Disagree)
      return macroRenameError(MainFilePath, extentOccurrence(SM, Lookup.Range),
                              "the records at the token disagree");
    if (!Lookup.Ref || RenamesThrough(*Lookup.Ref))
      Kept.push_back(Loc);
  }
  std::string Name = RenameDecl.getDeclName().getAsString();
  for (const MacroRecordTable::Reference &Ref : Records.references()) {
    if (!RenamesThrough(Ref))
      continue;
    if (std::optional<std::string> Refusal =
            renameThroughRefusal(AST, Ref.Range, Name))
      return macroRenameError(MainFilePath, extentOccurrence(SM, Ref.Range),
                              *Refusal);
    Kept.push_back(SM.getComposedLoc(SM.getMainFileID(), Ref.Range.Begin));
  }
  // An anchor, a quote token and a record can name one token.
  llvm::sort(Kept, [](SourceLocation L, SourceLocation R) {
    return L.getRawEncoding() < R.getRawEncoding();
  });
  Kept.erase(llvm::unique(Kept), Kept.end());
  Locs = std::move(Kept);
  return llvm::Error::success();
}

// The root of an agreeing link group (K4): its member that is a definition
// and no use, the first in file order, as XRefs.cpp's linkRoot finds it. A
// cycle has none.
std::optional<MacroRecordTable::Extent>
linkGroupRoot(const MacroRecordTable &Records,
              llvm::ArrayRef<MacroRecordTable::Extent> Group,
              const SourceManager &SM) {
  for (const MacroRecordTable::Extent &M : Group)
    if (!Records.link(SM.getComposedLoc(SM.getMainFileID(), M.Begin), SM))
      return M;
  return std::nullopt;
}

// Refuses at the first member of a link group (K4) that refers to a C++
// declaration other than Renamed: editing it would detach it from that
// declaration. Renamed is the canonical declaration an entity rename renames
// (the join), or null for the group's own rename, which renames none. A
// member refers to its agreeing reference record's (K3) entity when the
// record renames the entity through the token; a record without
// rename_through decides the token instead (K3 beats the AST). With no
// record, a member refers to what the AST declares or references at it.
// Disagreeing records decide nothing here: the unproven scan refuses them.
llvm::Error
checkLinkMembersRenamed(ParsedAST &AST, MacroTokenProof &AnySymbol,
                        llvm::ArrayRef<MacroRecordTable::Extent> Group,
                        const NamedDecl *Renamed,
                        llvm::StringRef MainFilePath) {
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Records = AST.getMacroRecordTable();
  auto IsOther = [&](const NamedDecl *D) {
    return !Renamed || canonicalRenameDecl(D) != Renamed;
  };
  for (const MacroRecordTable::Extent &M : Group) {
    MacroRecordTable::ReferenceLookup Recorded =
        Records.referenceAt(SM.getComposedLoc(SM.getMainFileID(), M.Begin), SM);
    const NamedDecl *Other = nullptr;
    if (Recorded.Ref) {
      if (Recorded.Ref->RenameThrough && IsOther(Recorded.Ref->Entity))
        Other = Recorded.Ref->Entity;
    } else if (!Recorded.Disagree) {
      llvm::ArrayRef<const NamedDecl *> Decls = AnySymbol.referenced(M.Begin);
      if (const NamedDecl *const *D = llvm::find_if(Decls, IsOther);
          D != Decls.end())
        Other = *D;
    }
    if (Other)
      return macroRenameError(
          MainFilePath, extentOccurrence(SM, M),
          llvm::formatv("the token refers to '{0}', which is not renamed",
                        printQualifiedName(*Other))
              .str());
  }
  return llvm::Error::success();
}

// Link records (K4) join the uses of a DSL-local name to the rename of the
// declaration its definition names. After an entity rename's main-file
// locations are computed (applyMacroReferences): an edit of a member that is
// a definition of an agreeing group adds every member of the group, which
// must be spelled as RenameDecl and refer to no other declaration
// (checkLinkMembersRenamed). An edit of a member of a disagreeing group, or
// of one that is only a use while no definition of its group is edited,
// refuses the rename: the rename would split the group. So does an edit of
// a member of a truncated group, at the group's first member: a link that
// its invocation dropped may have joined other tokens to it.
static llvm::Error joinMacroLinks(ParsedAST &AST, const NamedDecl &RenameDecl,
                                  llvm::StringRef MainFilePath,
                                  std::vector<SourceLocation> &Locs) {
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Records = AST.getMacroRecordTable();
  FileID Main = SM.getMainFileID();
  llvm::StringRef Code = SM.getBufferData(Main);
  std::string OldName = RenameDecl.getDeclName().getAsString();
  const NamedDecl *Renamed = canonicalRenameDecl(&RenameDecl);
  MacroTokenProof AnySymbol(AST);
  // The groups that an edited definition joins, by their first member.
  llvm::SmallSet<unsigned, 4> Joined;
  std::vector<SourceLocation> Added, EditedUses;
  for (SourceLocation Loc : Locs) {
    // An edit is a member when it is the member's token.
    std::optional<MacroRecordTable::Extent> Member =
        Records.linkMember(Loc, SM);
    if (!Member || SM.getFileOffset(Loc) != Member->Begin ||
        !recordedToken(AST, *Member))
      continue;
    if (Records.linksDisagree(Loc, SM))
      return macroRenameError(MainFilePath, extentOccurrence(SM, *Member),
                              "the links at the token disagree");
    if (Records.linksTruncated(Loc, SM))
      return macroRenameError(
          MainFilePath,
          extentOccurrence(SM, Records.linkGroup(Loc, SM).front()),
          "the invocation's records were truncated");
    if (!Records.isLinkDefinition(Loc, SM)) {
      EditedUses.push_back(Loc);
      continue;
    }
    llvm::SmallVector<MacroRecordTable::Extent, 4> Group =
        Records.linkGroup(Loc, SM);
    if (!Joined.insert(Group.front().Begin).second)
      continue;
    for (const MacroRecordTable::Extent &M : Group)
      if (Code.slice(M.Begin, M.End) != OldName)
        return macroRenameError(MainFilePath, extentOccurrence(SM, M),
                                "the linked tokens are spelled differently");
    if (llvm::Error Err = checkLinkMembersRenamed(AST, AnySymbol, Group,
                                                  Renamed, MainFilePath))
      return Err;
    for (const MacroRecordTable::Extent &M : Group)
      Added.push_back(SM.getComposedLoc(Main, M.Begin));
  }
  for (SourceLocation Use : EditedUses) {
    if (Joined.count(Records.linkGroup(Use, SM).front().Begin))
      continue;
    if (std::optional<MacroRecordTable::Extent> Def = Records.link(Use, SM)) {
      QuoteTokenOccurrence Linked = extentOccurrence(SM, *Def);
      return macroRenameError(
          MainFilePath, quoteOccurrence(SM, Use),
          llvm::formatv("the token is linked to {0}:{1}, which is not renamed",
                        Linked.Line, Linked.Column)
              .str());
    }
  }
  llvm::append_range(Locs, Added);
  llvm::sort(Locs, [](SourceLocation L, SourceLocation R) {
    return L.getRawEncoding() < R.getRawEncoding();
  });
  Locs.erase(llvm::unique(Locs), Locs.end());
  return llvm::Error::success();
}

// Return all rename occurrences in the main file.
std::vector<SourceLocation> findOccurrencesWithinFile(ParsedAST &AST,
                                                      const NamedDecl &ND) {
  trace::Span Tracer("FindOccurrencesWithinFile");
  assert(canonicalRenameDecl(&ND) == &ND &&
         "ND should be already canonicalized.");

  // The declarations that stand for ND: ND, and the variables the other
  // alternatives of an or-pattern declare under its name.
  llvm::SmallPtrSet<const NamedDecl *, 4> Targets;
  Targets.insert(&ND);
  if (const auto *Var = dyn_cast<VarDecl>(&ND);
      Var && Var->isPatternVariable() && Var->getIdentifier())
    for (Decl *TopLevelDecl : AST.getLocalTopLevelDecls())
      OrPatternSiblings(*Var, Targets).TraverseDecl(TopLevelDecl);

  std::vector<SourceLocation> Results;
  for (Decl *TopLevelDecl : AST.getLocalTopLevelDecls()) {
    findExplicitReferences(
        TopLevelDecl,
        [&](ReferenceLoc Ref) {
          if (Ref.Targets.empty())
            return;
          for (const auto *Target : Ref.Targets) {
            if (Targets.contains(canonicalRenameDecl(Target))) {
              Results.push_back(Ref.NameLoc);
              return;
            }
          }
        },
        AST.getHeuristicResolver());
  }
  // A declaration that the pattern and an instantiation of it share reports
  // the same position more than once.
  llvm::sort(Results, [](SourceLocation L, SourceLocation R) {
    return L.getRawEncoding() < R.getRawEncoding();
  });
  Results.erase(llvm::unique(Results), Results.end());

  return Results;
}

std::optional<std::pair<SourceLocation, QuoteTokenOccurrence>>
findInjectedQuoteReference(ParsedAST &AST, const NamedDecl &ND) {
  // C++ expression-macro invocations have a CXXMacroInvocationExpr node,
  // unlike preprocessor macros. Match each resolved expansion reference back
  // to the exact token location in its macro definition's quote AST.
  std::optional<std::pair<SourceLocation, QuoteTokenOccurrence>> Result;
  const auto *Identifier = ND.getIdentifier();
  if (!Identifier)
    return std::nullopt;
  class InvocationVisitor : public RecursiveASTVisitor<InvocationVisitor> {
  public:
    InvocationVisitor(
        ParsedAST &AST, const NamedDecl &ND, llvm::StringRef Name,
        std::optional<std::pair<SourceLocation, QuoteTokenOccurrence>> &Result)
        : AST(AST), ND(ND), Name(Name), Result(Result),
          SM(AST.getSourceManager()) {}

    bool shouldVisitTemplateInstantiations() const { return true; }

    bool VisitDeclRefExpr(DeclRefExpr *Reference) {
      const auto *FD = dyn_cast<FunctionDecl>(Reference->getDecl());
      if (!FD)
        return true;
      const FunctionDecl *Definition = FD->getDefinition();
      if (!Definition || SM.isInMainFile(Definition->getLocation()) ||
          !Visited.insert(Definition).second)
        return true;
      TraverseStmt(Definition->getBody());
      return true;
    }

    bool VisitCXXMacroInvocationExpr(CXXMacroInvocationExpr *Invocation) {
      if (Result || !Invocation->isResolved() || !Invocation->getCallee())
        return true;
      findExplicitReferences(
          Invocation->getExpansion(),
          [&](ReferenceLoc Ref) {
            if (Result || Ref.Targets.empty() ||
                !isInMacroBody(SM, Ref.NameLoc))
              return;
            if (!llvm::any_of(Ref.Targets, [&](const NamedDecl *Target) {
                  return canonicalRenameDecl(Target) == &ND;
                }))
              return;
            SourceLocation SpellingLoc = SM.getSpellingLoc(Ref.NameLoc);
            for (const NamedDecl *D : Invocation->getCallee()->decls()) {
              const auto *MacroDecl = dyn_cast<FunctionDecl>(D);
              if (!MacroDecl || !MacroDecl->doesThisDeclarationHaveABody())
                continue;
              QuoteTokenVisitor QuoteVisitor(SM, Name, nullptr, SpellingLoc);
              QuoteVisitor.TraverseStmt(MacroDecl->getBody());
              if (auto Quote = QuoteVisitor.first()) {
                Result.emplace(Ref.NameLoc, *Quote);
                return;
              }
            }
          },
          AST.getHeuristicResolver());
      return true;
    }

  private:
    ParsedAST &AST;
    const NamedDecl &ND;
    llvm::StringRef Name;
    std::optional<std::pair<SourceLocation, QuoteTokenOccurrence>> &Result;
    const SourceManager &SM;
    llvm::SmallPtrSet<const FunctionDecl *, 16> Visited;
  } Visitor(AST, ND, Identifier->getName(), Result);
  // Only the file's own declarations: an invocation that matters is written in
  // a file this rename edits, and walking the whole translation unit would
  // traverse every included header on each rename.
  for (Decl *D : AST.getLocalTopLevelDecls())
    Visitor.TraverseDecl(D);
  return Result;
}

// Detect name conflict with othter DeclStmts in the same enclosing scope.
const NamedDecl *lookupSiblingWithinEnclosingScope(ASTContext &Ctx,
                                                   const NamedDecl &RenamedDecl,
                                                   StringRef NewName) {
  // Store Parents list outside of GetSingleParent, so that returned pointer is
  // not invalidated.
  DynTypedNodeList Storage(DynTypedNode::create(RenamedDecl));
  auto GetSingleParent = [&](const DynTypedNode &Node) -> const DynTypedNode * {
    Storage = Ctx.getParents(Node);
    return (Storage.size() == 1) ? Storage.begin() : nullptr;
  };

  // We need to get to the enclosing scope: NamedDecl's parent is typically
  // DeclStmt (or FunctionProtoTypeLoc in case of function arguments), so
  // enclosing scope would be the second order parent.
  const auto *Parent = GetSingleParent(DynTypedNode::create(RenamedDecl));
  if (!Parent || !(Parent->get<DeclStmt>() || Parent->get<TypeLoc>()))
    return nullptr;
  Parent = GetSingleParent(*Parent);

  // The following helpers check corresponding AST nodes for variable
  // declarations with the name collision.
  auto CheckDeclStmt = [&](const DeclStmt *DS,
                           StringRef Name) -> const NamedDecl * {
    if (!DS)
      return nullptr;
    for (const auto &Child : DS->getDeclGroup())
      if (const auto *ND = dyn_cast<NamedDecl>(Child))
        if (ND != &RenamedDecl && ND->getDeclName().isIdentifier() &&
            ND->getName() == Name &&
            ND->getIdentifierNamespace() & RenamedDecl.getIdentifierNamespace())
          return ND;
    return nullptr;
  };
  auto CheckCompoundStmt = [&](const Stmt *S,
                               StringRef Name) -> const NamedDecl * {
    if (const auto *CS = dyn_cast_or_null<CompoundStmt>(S))
      for (const auto *Node : CS->children())
        if (const auto *Result = CheckDeclStmt(dyn_cast<DeclStmt>(Node), Name))
          return Result;
    return nullptr;
  };
  auto CheckConditionVariable = [&](const auto *Scope,
                                    StringRef Name) -> const NamedDecl * {
    if (!Scope)
      return nullptr;
    return CheckDeclStmt(Scope->getConditionVariableDeclStmt(), Name);
  };

  // CompoundStmt is the most common enclosing scope for function-local symbols
  // In the simplest case we just iterate through sibling DeclStmts and check
  // for collisions.
  if (const auto *EnclosingCS = Parent->get<CompoundStmt>()) {
    if (const auto *Result = CheckCompoundStmt(EnclosingCS, NewName))
      return Result;
    const auto *ScopeParent = GetSingleParent(*Parent);
    // CompoundStmt may be found within if/while/for. In these cases, rename can
    // collide with the init-statement variable decalaration, they should be
    // checked.
    if (const auto *Result =
            CheckConditionVariable(ScopeParent->get<IfStmt>(), NewName))
      return Result;
    if (const auto *Result =
            CheckConditionVariable(ScopeParent->get<WhileStmt>(), NewName))
      return Result;
    if (const auto *For = ScopeParent->get<ForStmt>())
      if (const auto *Result = CheckDeclStmt(
              dyn_cast_or_null<DeclStmt>(For->getInit()), NewName))
        return Result;
    // Also check if there is a name collision with function arguments.
    if (const auto *Function = ScopeParent->get<FunctionDecl>())
      for (const auto *Parameter : Function->parameters())
        if (Parameter->getName() == NewName &&
            Parameter->getIdentifierNamespace() &
                RenamedDecl.getIdentifierNamespace())
          return Parameter;
    return nullptr;
  }

  // When renaming a variable within init-statement within if/while/for
  // condition, also check the CompoundStmt in the body.
  if (const auto *EnclosingIf = Parent->get<IfStmt>()) {
    if (const auto *Result = CheckCompoundStmt(EnclosingIf->getElse(), NewName))
      return Result;
    return CheckCompoundStmt(EnclosingIf->getThen(), NewName);
  }
  if (const auto *EnclosingWhile = Parent->get<WhileStmt>())
    return CheckCompoundStmt(EnclosingWhile->getBody(), NewName);
  if (const auto *EnclosingFor = Parent->get<ForStmt>()) {
    // Check for conflicts with other declarations within initialization
    // statement.
    if (const auto *Result = CheckDeclStmt(
            dyn_cast_or_null<DeclStmt>(EnclosingFor->getInit()), NewName))
      return Result;
    return CheckCompoundStmt(EnclosingFor->getBody(), NewName);
  }
  if (const auto *EnclosingFunction = Parent->get<FunctionDecl>()) {
    // Check for conflicts with other arguments.
    for (const auto *Parameter : EnclosingFunction->parameters())
      if (Parameter != &RenamedDecl && Parameter->getName() == NewName &&
          Parameter->getIdentifierNamespace() &
              RenamedDecl.getIdentifierNamespace())
        return Parameter;
    // FIXME: We don't modify all references to function parameters when
    // renaming from forward declaration now, so using a name colliding with
    // something in the definition's body is a valid transformation.
    if (!EnclosingFunction->doesThisDeclarationHaveABody())
      return nullptr;
    return CheckCompoundStmt(EnclosingFunction->getBody(), NewName);
  }

  return nullptr;
}

// Lookup the declarations (if any) with the given Name in the context of
// RenameDecl.
const NamedDecl *lookupSiblingsWithinContext(ASTContext &Ctx,
                                             const NamedDecl &RenamedDecl,
                                             llvm::StringRef NewName) {
  const auto &II = Ctx.Idents.get(NewName);
  DeclarationName LookupName(&II);
  DeclContextLookupResult LookupResult;
  const auto *DC = RenamedDecl.getDeclContext();
  while (DC->isTransparentContext())
    DC = DC->getParent();
  switch (DC->getDeclKind()) {
  // The enclosing DeclContext may not be the enclosing scope, it might have
  // false positives and negatives, so we only choose "confident" DeclContexts
  // that don't have any subscopes that are neither DeclContexts nor
  // transparent.
  //
  // Notably, FunctionDecl is excluded -- because local variables are not scoped
  // to the function, but rather to the CompoundStmt that is its body. Lookup
  // will not find function-local variables.
  case Decl::TranslationUnit:
  case Decl::Namespace:
  case Decl::Record:
  case Decl::Enum:
  case Decl::CXXRecord:
    LookupResult = DC->lookup(LookupName);
    break;
  default:
    break;
  }
  // Lookup may contain the RenameDecl itself, exclude it.
  for (const auto *D : LookupResult)
    if (D->getCanonicalDecl() != RenamedDecl.getCanonicalDecl() &&
        D->getIdentifierNamespace() & RenamedDecl.getIdentifierNamespace())
      return D;
  return nullptr;
}

const NamedDecl *lookupSiblingWithName(ASTContext &Ctx,
                                       const NamedDecl &RenamedDecl,
                                       llvm::StringRef NewName) {
  trace::Span Tracer("LookupSiblingWithName");
  if (const auto *Result =
          lookupSiblingsWithinContext(Ctx, RenamedDecl, NewName))
    return Result;
  return lookupSiblingWithinEnclosingScope(Ctx, RenamedDecl, NewName);
}

struct InvalidName {
  enum Kind {
    Keywords,
    Conflict,
    BadIdentifier,
  };
  Kind K;
  std::string Details;
};
std::string toString(InvalidName::Kind K) {
  switch (K) {
  case InvalidName::Keywords:
    return "Keywords";
  case InvalidName::Conflict:
    return "Conflict";
  case InvalidName::BadIdentifier:
    return "BadIdentifier";
  }
  llvm_unreachable("unhandled InvalidName kind");
}

llvm::Error makeError(InvalidName Reason) {
  auto Message = [](const InvalidName &Reason) {
    switch (Reason.K) {
    case InvalidName::Keywords:
      return llvm::formatv("the chosen name \"{0}\" is a keyword",
                           Reason.Details);
    case InvalidName::Conflict:
      return llvm::formatv("conflict with the symbol in {0}", Reason.Details);
    case InvalidName::BadIdentifier:
      return llvm::formatv("the chosen name \"{0}\" is not a valid identifier",
                           Reason.Details);
    }
    llvm_unreachable("unhandled InvalidName kind");
  };
  return error("invalid name: {0}", Message(Reason));
}

static bool mayBeValidIdentifier(llvm::StringRef Ident, bool AllowColon) {
  assert(llvm::json::isUTF8(Ident));
  if (Ident.empty())
    return false;
  // We don't check all the rules for non-ascii characters (most are allowed).
  bool AllowDollar = true; // lenient
  if (llvm::isASCII(Ident.front()) &&
      !isAsciiIdentifierStart(Ident.front(), AllowDollar))
    return false;
  for (char C : Ident) {
    if (AllowColon && C == ':')
      continue;
    if (llvm::isASCII(C) && !isAsciiIdentifierContinue(C, AllowDollar))
      return false;
  }
  return true;
}

/// A rename started on a member of an agreeing link group whose definition
/// names no C++ declaration: edits every member, main file only.
///
/// The group is a DSL-local name (K4), which no index knows. A truncated
/// group proves nothing and refuses. Every member must be spelled as the one
/// at Loc, and none may refer to a C++ declaration, which the group's rename
/// leaves alone. The new name only has to look like an identifier: the DSL
/// decides what a name may be, so a C++ keyword is accepted. In the
/// invocation that recorded the group's links, a token spelled like the
/// group that nothing proves refuses the rename, as for an entity rename
/// (the group's members prove themselves); a token outside it is no concern
/// of the group.
static llvm::Expected<RenameResult>
renameMacroLinkGroup(ParsedAST &AST, SourceLocation Loc,
                     llvm::ArrayRef<MacroRecordTable::Extent> Group,
                     llvm::StringRef NewName, llvm::StringRef MainFilePath) {
  const SourceManager &SM = AST.getSourceManager();
  const MacroRecordTable &Records = AST.getMacroRecordTable();
  FileID Main = SM.getMainFileID();
  llvm::StringRef Code = SM.getBufferData(Main);
  unsigned CursorOffset = SM.getFileOffset(Loc);
  const MacroRecordTable::Extent *Cursor =
      llvm::find_if(Group, [&](const MacroRecordTable::Extent &M) {
        return M.Begin <= CursorOffset && CursorOffset < M.End;
      });
  if (Cursor == Group.end())
    return makeError(ReasonToReject::NoSymbolFound);
  if (Records.linksTruncated(Loc, SM))
    return macroRenameError(MainFilePath, extentOccurrence(SM, Group.front()),
                            "the invocation's records were truncated");
  llvm::StringRef OldName = Code.slice(Cursor->Begin, Cursor->End);
  for (const MacroRecordTable::Extent &M : Group)
    if (Code.slice(M.Begin, M.End) != OldName)
      return macroRenameError(MainFilePath, extentOccurrence(SM, M),
                              "the linked tokens are spelled differently");
  // The group's rename renames no C++ declaration, so no member may refer
  // to one.
  MacroTokenProof AnySymbol(AST);
  if (llvm::Error Err =
          checkLinkMembersRenamed(AST, AnySymbol, Group,
                                  /*Renamed=*/nullptr, MainFilePath))
    return std::move(Err);
  if (NewName == OldName)
    return makeError(ReasonToReject::SameName);
  if (!mayBeValidIdentifier(NewName, /*AllowColon=*/false))
    return makeError(InvalidName{InvalidName::BadIdentifier, NewName.str()});

  // The invocation that recorded the group's links (an outer one, when its
  // links join tokens of a nested invocation).
  std::optional<MacroRecordTable::Extent> Invocation =
      Records.linkInvocation(Loc, SM);
  if (!Invocation)
    return makeError(ReasonToReject::NoSymbolFound);
  llvm::ArrayRef<syntax::Token> Spelled = AST.getTokens().spelledTokens(Main);
  auto Outside = [&](unsigned Offset) {
    return Offset < Invocation->Begin || Offset >= Invocation->End;
  };
  auto Proven = [&](unsigned Offset) {
    return Outside(Offset) || AnySymbol(Offset);
  };
  std::vector<MacroRecordTable::Unproven> Unproven =
      Records.unprovenOccurrences(OldName, Spelled, SM, Proven);
  // Disagreeing records refuse before Proven is asked.
  llvm::erase_if(Unproven, [&](const MacroRecordTable::Unproven &U) {
    return Outside(U.Offset) || AnySymbol.inactive(U.Offset);
  });
  if (!Unproven.empty())
    return macroRenameError(
        MainFilePath,
        quoteOccurrence(SM, SM.getComposedLoc(Main, Unproven.front().Offset)),
        Unproven.front().Reason);

  tooling::Replacements Replacements;
  for (const MacroRecordTable::Extent &M : Group)
    if (auto Err = Replacements.add(tooling::Replacement(
            SM,
            CharSourceRange::getCharRange(SM.getComposedLoc(Main, M.Begin),
                                          SM.getComposedLoc(Main, M.End)),
            NewName)))
      return std::move(Err);
  RenameResult Result;
  Result.Target = extentRange(*Cursor, SM);
  Result.Placeholder = OldName.str();
  Edit MainFileEdits(Code, std::move(Replacements));
  for (const TextEdit &TE : MainFileEdits.asTextEdits())
    Result.LocalChanges.push_back(TE.range);
  // No other file can name the group: the main file's edits are complete.
  Result.GlobalChanges =
      FileEdits({std::make_pair(MainFilePath, std::move(MainFileEdits))});
  return Result;
}

std::string getName(const NamedDecl &RenameDecl) {
  if (const auto *MD = dyn_cast<ObjCMethodDecl>(&RenameDecl))
    return MD->getSelector().getAsString();
  if (const auto *ID = RenameDecl.getIdentifier())
    return ID->getName().str();
  return "";
}

// Check if we can rename the given RenameDecl into NewName.
// Return details if the rename would produce a conflict.
llvm::Error checkName(const NamedDecl &RenameDecl, llvm::StringRef NewName,
                      llvm::StringRef OldName) {
  trace::Span Tracer("CheckName");
  static constexpr trace::Metric InvalidNameMetric(
      "rename_name_invalid", trace::Metric::Counter, "invalid_kind");

  if (OldName == NewName)
    return makeError(ReasonToReject::SameName);

  if (const auto *MD = dyn_cast<ObjCMethodDecl>(&RenameDecl)) {
    const auto Sel = MD->getSelector();
    if (Sel.getNumArgs() != NewName.count(':') &&
        NewName != "__clangd_rename_placeholder")
      return makeError(InvalidName{InvalidName::BadIdentifier, NewName.str()});
  }

  auto &ASTCtx = RenameDecl.getASTContext();
  std::optional<InvalidName> Result;
  if (isKeyword(NewName, ASTCtx.getLangOpts()))
    Result = InvalidName{InvalidName::Keywords, NewName.str()};
  else if (!mayBeValidIdentifier(NewName, isa<ObjCMethodDecl>(&RenameDecl)))
    Result = InvalidName{InvalidName::BadIdentifier, NewName.str()};
  else {
    // Name conflict detection.
    // Function conflicts are subtle (overloading), so ignore them.
    if (RenameDecl.getKind() != Decl::Function &&
        RenameDecl.getKind() != Decl::CXXMethod) {
      if (auto *Conflict = lookupSiblingWithName(ASTCtx, RenameDecl, NewName))
        Result = InvalidName{
            InvalidName::Conflict,
            Conflict->getLocation().printToString(ASTCtx.getSourceManager())};
    }
  }
  if (Result) {
    InvalidNameMetric.record(1, toString(Result->K));
    return makeError(*Result);
  }
  return llvm::Error::success();
}

bool isSelectorLike(const syntax::Token &Cur, const syntax::Token &Next) {
  return Cur.kind() == tok::identifier && Next.kind() == tok::colon &&
         // We require the selector name and : to be contiguous.
         // e.g. support `foo:` but not `foo :`.
         Cur.endLocation() == Next.location();
}

bool isMatchingSelectorName(const syntax::Token &Cur, const syntax::Token &Next,
                            const SourceManager &SM,
                            llvm::StringRef SelectorName) {
  if (SelectorName.empty())
    return Cur.kind() == tok::colon;
  return isSelectorLike(Cur, Next) && Cur.text(SM) == SelectorName;
}

// Scan through Tokens to find ranges for each selector fragment in Sel assuming
// its first segment is located at Tokens.front().
// The search will terminate upon seeing Terminator or a ; at the top level.
std::optional<SymbolRange>
findAllSelectorPieces(llvm::ArrayRef<syntax::Token> Tokens,
                      const SourceManager &SM, const RenameSymbolName &Name,
                      tok::TokenKind Terminator) {
  assert(!Tokens.empty());

  ArrayRef<std::string> NamePieces = Name.getNamePieces();
  unsigned NumArgs = NamePieces.size();
  llvm::SmallVector<tok::TokenKind, 8> Closes;
  std::vector<Range> SelectorPieces;
  for (unsigned Index = 0, Last = Tokens.size(); Index < Last - 1; ++Index) {
    const auto &Tok = Tokens[Index];

    if (Closes.empty()) {
      auto PieceCount = SelectorPieces.size();
      if (PieceCount < NumArgs &&
          isMatchingSelectorName(Tok, Tokens[Index + 1], SM,
                                 NamePieces[PieceCount])) {
        // If 'foo:' instead of ':' (empty selector), we need to skip the ':'
        // token after the name. We don't currently properly support empty
        // selectors since we may lex them improperly due to ternary statements
        // as well as don't properly support storing their ranges for edits.
        if (!NamePieces[PieceCount].empty())
          ++Index;
        SelectorPieces.push_back(
            halfOpenToRange(SM, Tok.range(SM).toCharRange(SM)));
        continue;
      }
      // If we've found all pieces but the current token looks like another
      // selector piece, it means the method being renamed is a strict prefix of
      // the selector we've found - should be skipped.
      if (SelectorPieces.size() >= NumArgs &&
          isSelectorLike(Tok, Tokens[Index + 1]))
        return std::nullopt;
    }

    if (Closes.empty() && Tok.kind() == Terminator)
      return SelectorPieces.size() == NumArgs
                 ? std::optional(SymbolRange(SelectorPieces))
                 : std::nullopt;

    switch (Tok.kind()) {
    case tok::l_square:
      Closes.push_back(tok::r_square);
      break;
    case tok::l_paren:
      Closes.push_back(tok::r_paren);
      break;
    case tok::l_brace:
      Closes.push_back(tok::r_brace);
      break;
    case tok::r_square:
    case tok::r_paren:
    case tok::r_brace:
      if (Closes.empty() || Closes.back() != Tok.kind())
        return std::nullopt;
      Closes.pop_back();
      break;
    case tok::semi:
      // top level ; terminates all statements.
      if (Closes.empty())
        return SelectorPieces.size() == NumArgs
                   ? std::optional(SymbolRange(SelectorPieces))
                   : std::nullopt;
      break;
    default:
      break;
    }
  }
  return std::nullopt;
}

/// Collects all ranges of the given identifier/selector in the source code.
///
/// If `Name` is an Objective-C symbol name, this does a full lex of the given
/// source code in order to identify all selector fragments (e.g. in method
/// exprs/decls) since they are non-contiguous.
std::vector<SymbolRange>
collectRenameIdentifierRanges(const RenameSymbolName &Name,
                              llvm::StringRef Content,
                              const LangOptions &LangOpts) {
  std::vector<SymbolRange> Ranges;
  if (auto SinglePiece = Name.getSinglePiece()) {
    auto IdentifierRanges =
        collectIdentifierRanges(*SinglePiece, Content, LangOpts);
    for (const auto &R : IdentifierRanges)
      Ranges.emplace_back(R);
    return Ranges;
  }
  // FIXME: InMemoryFileAdapter crashes unless the buffer is null terminated!
  std::string NullTerminatedCode = Content.str();
  SourceManagerForFile FileSM("mock_file_name.cpp", NullTerminatedCode);
  auto &SM = FileSM.get();

  // We track parens and brackets to ensure that we don't accidentally try
  // parsing a method declaration or definition which isn't at the top level or
  // similar looking expressions (e.g. an @selector() expression).
  llvm::SmallVector<tok::TokenKind, 8> Closes;
  llvm::StringRef FirstSelPiece = Name.getNamePieces()[0];

  auto Tokens = syntax::tokenize(SM.getMainFileID(), SM, LangOpts);
  unsigned Last = Tokens.size() - 1;
  for (unsigned Index = 0; Index < Last; ++Index) {
    const auto &Tok = Tokens[Index];

    // Search for the first selector piece to begin a match, but make sure we're
    // not in () to avoid the @selector(foo:bar:) case.
    if ((Closes.empty() || Closes.back() == tok::r_square) &&
        isMatchingSelectorName(Tok, Tokens[Index + 1], SM, FirstSelPiece)) {
      // We found a candidate for our match, this might be a method call,
      // declaration, or unrelated identifier eg:
      // - [obj ^sel0: X sel1: Y ... ]
      //
      // or
      //
      // @interface Foo
      //  - (int)^sel0:(int)x sel1:(int)y;
      // @end
      //
      // or
      //
      // @implementation Foo
      //  - (int)^sel0:(int)x sel1:(int)y {}
      // @end
      //
      // but not @selector(sel0:sel1:)
      //
      // Check if we can find all the relevant selector peices starting from
      // this token
      auto SelectorRanges =
          findAllSelectorPieces(ArrayRef(Tokens).slice(Index), SM, Name,
                                Closes.empty() ? tok::l_brace : Closes.back());
      if (SelectorRanges)
        Ranges.emplace_back(std::move(*SelectorRanges));
    }

    switch (Tok.kind()) {
    case tok::l_square:
      Closes.push_back(tok::r_square);
      break;
    case tok::l_paren:
      Closes.push_back(tok::r_paren);
      break;
    case tok::r_square:
    case tok::r_paren:
      if (Closes.empty()) // Invalid code, give up on the rename.
        return std::vector<SymbolRange>();

      if (Closes.back() == Tok.kind())
        Closes.pop_back();
      break;
    default:
      break;
    }
  }
  return Ranges;
}

clangd::Range tokenRangeForLoc(ParsedAST &AST, SourceLocation TokLoc,
                               const SourceManager &SM,
                               const LangOptions &LangOpts) {
  const auto *Token = AST.getTokens().spelledTokenContaining(TokLoc);
  assert(Token && "rename expects spelled tokens");
  clangd::Range Result;
  Result.start = sourceLocToPosition(SM, Token->location());
  Result.end = sourceLocToPosition(SM, Token->endLocation());
  return Result;
}

// AST-based ObjC method rename, it renames all occurrences in the main file
// even for selectors which may have multiple tokens.
llvm::Expected<tooling::Replacements>
renameObjCMethodWithinFile(ParsedAST &AST, const ObjCMethodDecl *MD,
                           llvm::StringRef NewName,
                           std::vector<SourceLocation> SelectorOccurences) {
  const SourceManager &SM = AST.getSourceManager();
  auto Code = SM.getBufferData(SM.getMainFileID());
  llvm::SmallVector<llvm::StringRef, 8> NewNames;
  NewName.split(NewNames, ":");

  std::vector<Range> Ranges;
  const auto &LangOpts = MD->getASTContext().getLangOpts();
  for (const auto &Loc : SelectorOccurences)
    Ranges.push_back(tokenRangeForLoc(AST, Loc, SM, LangOpts));
  auto FilePath = AST.tuPath();
  auto RenameRanges = collectRenameIdentifierRanges(
      RenameSymbolName(MD->getDeclName()), Code, LangOpts);
  auto RenameEdit = buildRenameEdit(FilePath, Code, RenameRanges, NewNames);
  if (!RenameEdit)
    return error("failed to rename in file {0}: {1}", FilePath,
                 RenameEdit.takeError());
  return RenameEdit->Replacements;
}

// AST-based rename, it renames all occurrences in the main file, with the
// quote tokens QuoteEdits, as the macro reference records decide.
llvm::Expected<tooling::Replacements>
renameWithinFile(ParsedAST &AST, const NamedDecl &RenameDecl,
                 llvm::StringRef NewName, llvm::StringRef MainFilePath,
                 llvm::ArrayRef<SourceLocation> QuoteEdits) {
  trace::Span Tracer("RenameWithinFile");
  const SourceManager &SM = AST.getSourceManager();

  tooling::Replacements FilteredChanges;
  std::vector<SourceLocation> Locs;
  // We don't rename in macro bodies, but allow renaming a symbol spelled in
  // a top-level macro argument in the main file. Expression-macro injection
  // references are checked separately for plain tokens in their quote.
  for (SourceLocation Loc : findOccurrencesWithinFile(AST, RenameDecl))
    if (std::optional<SourceLocation> RenameLoc =
            mainFileRenameLocation(SM, Loc))
      Locs.push_back(*RenameLoc);
  llvm::append_range(Locs, QuoteEdits);
  if (auto Err = applyMacroReferences(AST, RenameDecl, MainFilePath, Locs))
    return std::move(Err);
  if (auto Err = joinMacroLinks(AST, RenameDecl, MainFilePath, Locs))
    return std::move(Err);
  if (const auto *MD = dyn_cast<ObjCMethodDecl>(&RenameDecl)) {
    // The custom ObjC selector logic doesn't handle the zero arg selector
    // case, as it relies on parsing selectors via the trailing `:`.
    // We also choose to use regular rename logic for the single-arg selectors
    // as the AST/Index has the right locations in that case.
    if (MD->getSelector().getNumArgs() > 1)
      return renameObjCMethodWithinFile(AST, MD, NewName, std::move(Locs));

    // Eat trailing : for single argument methods since they're actually
    // considered a separate token during rename.
    NewName.consume_back(":");
  }
  for (const auto &Loc : Locs) {
    if (auto Err = FilteredChanges.add(tooling::Replacement(
            SM, CharSourceRange::getTokenRange(Loc), NewName)))
      return std::move(Err);
  }
  return FilteredChanges;
}

Range toRange(const SymbolLocation &L) {
  Range R;
  R.start.line = L.Start.line();
  R.start.character = L.Start.column();
  R.end.line = L.End.line();
  R.end.character = L.End.column();
  return R;
}

// Walk down from a virtual method to overriding methods, we rename them as a
// group. Note that canonicalRenameDecl() ensures we're starting from the base
// method.
void insertTransitiveOverrides(SymbolID Base, llvm::DenseSet<SymbolID> &IDs,
                               const SymbolIndex &Index) {
  RelationsRequest Req;
  Req.Predicate = RelationKind::OverriddenBy;

  llvm::DenseSet<SymbolID> Pending = {Base};
  while (!Pending.empty()) {
    Req.Subjects = std::move(Pending);
    Pending.clear();

    Index.relations(Req, [&](const SymbolID &, const Symbol &Override) {
      if (IDs.insert(Override.ID).second)
        Pending.insert(Override.ID);
    });
  }
}

// Return all rename occurrences (using the index) outside of the main file,
// grouped by the absolute file path.
llvm::Expected<llvm::StringMap<std::vector<Range>>>
findOccurrencesOutsideFile(const NamedDecl &RenameDecl,
                           llvm::StringRef MainFile, const SymbolIndex &Index,
                           size_t MaxLimitFiles) {
  trace::Span Tracer("FindOccurrencesOutsideFile");
  RefsRequest RQuest;
  RQuest.IDs.insert(getSymbolID(&RenameDecl));

  if (const auto *MethodDecl = llvm::dyn_cast<CXXMethodDecl>(&RenameDecl))
    if (MethodDecl->isVirtual())
      insertTransitiveOverrides(*RQuest.IDs.begin(), RQuest.IDs, Index);

  // Absolute file path => rename occurrences in that file.
  llvm::StringMap<std::vector<Range>> AffectedFiles;
  bool HasMore = Index.refs(RQuest, [&](const Ref &R) {
    if (AffectedFiles.size() >= MaxLimitFiles)
      return;
    if ((R.Kind & RefKind::Spelled) == RefKind::Unknown)
      return;
    if (auto RefFilePath = filePath(R.Location, /*HintFilePath=*/MainFile)) {
      if (!pathEqual(*RefFilePath, MainFile))
        AffectedFiles[*RefFilePath].push_back(toRange(R.Location));
    }
  });

  if (AffectedFiles.size() >= MaxLimitFiles)
    return error("The number of affected files exceeds the max limit {0}",
                 MaxLimitFiles);
  if (HasMore)
    return error("The symbol {0} has too many occurrences",
                 RenameDecl.getQualifiedNameAsString());
  // Sort and deduplicate the results, in case that index returns duplications.
  for (auto &FileAndOccurrences : AffectedFiles) {
    auto &Ranges = FileAndOccurrences.getValue();
    llvm::sort(Ranges);
    Ranges.erase(llvm::unique(Ranges), Ranges.end());

    SPAN_ATTACH(Tracer, FileAndOccurrences.first(),
                static_cast<int64_t>(Ranges.size()));
  }
  return AffectedFiles;
}

// Index-based rename, it renames all occurrences outside of the main file.
//
// The cross-file rename is purely based on the index, as we don't want to
// build all ASTs for affected files, which may cause a performance hit.
// We choose to trade off some correctness for performance and scalability.
// QuoteTokenTable covers only the main-file AST, so a quote token in another
// affected file makes the rename refuse (found by a text scan).
//
// Clangd builds a dynamic index for all opened files on top of the static
// index of the whole codebase. Dynamic index is up-to-date (respects dirty
// buffers) as long as clangd finishes processing opened files, while static
// index (background index) is relatively stale. We choose the dirty buffers
// as the file content we rename on, and fallback to file content on disk if
// there is no dirty buffer.
llvm::Expected<FileEdits>
renameOutsideFile(const NamedDecl &RenameDecl, llvm::StringRef MainFilePath,
                  llvm::StringRef NewName, const SymbolIndex &Index,
                  size_t MaxLimitFiles, llvm::vfs::FileSystem &FS) {
  trace::Span Tracer("RenameOutsideFile");
  auto AffectedFiles = findOccurrencesOutsideFile(RenameDecl, MainFilePath,
                                                  Index, MaxLimitFiles);
  if (!AffectedFiles)
    return AffectedFiles.takeError();
  FileEdits Results;
  const IdentifierInfo *OldIdentifier = RenameDecl.getIdentifier();
  llvm::StringRef OldName = OldIdentifier ? OldIdentifier->getName() : "";
  for (auto &FileAndOccurrences : *AffectedFiles) {
    llvm::StringRef FilePath = FileAndOccurrences.first();

    auto ExpBuffer = FS.getBufferForFile(FilePath);
    if (!ExpBuffer) {
      elog("Fail to read file content: Fail to open file {0}: {1}", FilePath,
           ExpBuffer.getError().message());
      continue;
    }
    RenameSymbolName RenameName(RenameDecl.getDeclName());
    llvm::SmallVector<llvm::StringRef, 8> NewNames;
    NewName.split(NewNames, ":");

    auto AffectedFileCode = (*ExpBuffer)->getBuffer();
    auto RenameRanges = adjustRenameRanges(
        AffectedFileCode, RenameName, std::move(FileAndOccurrences.second),
        RenameDecl.getASTContext().getLangOpts());
    if (!RenameRanges) {
      // Our heuristics fails to adjust rename ranges to the current state of
      // the file, it is most likely the index is stale, so we give up the
      // entire rename.
      return error("Index results don't match the content of file {0} "
                   "(the index may be stale)",
                   FilePath);
    }
    auto RenameEdit =
        buildRenameEdit(FilePath, AffectedFileCode, *RenameRanges, NewNames);
    if (!RenameEdit)
      return error("failed to rename in file {0}: {1}", FilePath,
                   RenameEdit.takeError());
    // Quote tokens are only known for the main-file AST: refuse rather than
    // silently leave a quote token in another file behind. So are the
    // records of macro invocations.
    if (!OldName.empty() && !RenameEdit->Replacements.empty()) {
      if (auto Occurrence = findQuoteTokenInText(AffectedFileCode, OldName))
        return quoteRenameError(FilePath, *Occurrence,
                                "the quote is in another file");
      std::vector<Range> Edited;
      for (const SymbolRange &R : *RenameRanges)
        Edited.push_back(R.range());
      if (auto Occurrence = findMacroInvocationTokenInText(
              AffectedFileCode, OldName, Edited,
              RenameDecl.getASTContext().getLangOpts()))
        return macroRenameError(FilePath, *Occurrence,
                                "the invocation is in another file");
    }
    if (!RenameEdit->Replacements.empty())
      Results.insert({FilePath, std::move(*RenameEdit)});
  }
  return Results;
}

// A simple edit is either changing line or column, but not both.
bool impliesSimpleEdit(const Position &LHS, const Position &RHS) {
  return LHS.line == RHS.line || LHS.character == RHS.character;
}

// Performs a DFS to enumerate all possible near-miss matches.
// It finds the locations where the indexed occurrences are now spelled in
// Lexed occurrences, a near miss is defined as:
//   - a near miss maps all of the **name** occurrences from the index onto a
//     *subset* of lexed occurrences (we allow a single name refers to more
//     than one symbol)
//   - all indexed occurrences must be mapped, and Result must be distinct and
//     preserve order (only support detecting simple edits to ensure a
//     robust mapping)
//   - each indexed -> lexed occurrences mapping correspondence may change the
//     *line* or *column*, but not both (increases chance of a robust mapping)
void findNearMiss(
    std::vector<size_t> &PartialMatch, ArrayRef<Range> IndexedRest,
    ArrayRef<SymbolRange> LexedRest, int LexedIndex, int &Fuel,
    llvm::function_ref<void(const std::vector<size_t> &)> MatchedCB) {
  if (--Fuel < 0)
    return;
  if (IndexedRest.size() > LexedRest.size())
    return;
  if (IndexedRest.empty()) {
    MatchedCB(PartialMatch);
    return;
  }
  if (impliesSimpleEdit(IndexedRest.front().start,
                        LexedRest.front().range().start)) {
    PartialMatch.push_back(LexedIndex);
    findNearMiss(PartialMatch, IndexedRest.drop_front(), LexedRest.drop_front(),
                 LexedIndex + 1, Fuel, MatchedCB);
    PartialMatch.pop_back();
  }
  findNearMiss(PartialMatch, IndexedRest, LexedRest.drop_front(),
               LexedIndex + 1, Fuel, MatchedCB);
}

} // namespace

const NamedDecl *linkedDeclaration(ParsedAST &AST, SourceLocation Def) {
  const SourceManager &SM = AST.getSourceManager();
  // A reference record at the token says what it means (K3); only one that
  // the entity's rename may edit names the declaration.
  MacroRecordTable::ReferenceLookup Recorded =
      AST.getMacroRecordTable().referenceAt(Def, SM);
  if (Recorded.Ref && Recorded.Ref->RenameThrough &&
      !renameThroughRefusal(AST, Recorded.Ref->Range,
                            Recorded.Ref->Entity->getDeclName().getAsString()))
    return Recorded.Ref->Entity;
  if (Recorded.Ref || Recorded.Disagree)
    return nullptr;
  // Else the declaration whose name the token is. SelectionTree finds what
  // encloses a token; one that is no declaration's name names none.
  llvm::SmallPtrSet<const NamedDecl *, 1> Named;
  for (const NamedDecl *D : locateDeclAt(AST, Def))
    for (const Decl *Redecl : D->redecls())
      if (SM.getSpellingLoc(nameLocation(*Redecl, SM)) == Def)
        Named.insert(D);
  return Named.size() == 1 ? *Named.begin() : nullptr;
}

RenameSymbolName::RenameSymbolName() : NamePieces({}) {}

namespace {
std::vector<std::string> extractNamePieces(const DeclarationName &DeclName) {
  if (DeclName.getNameKind() ==
          DeclarationName::NameKind::ObjCMultiArgSelector ||
      DeclName.getNameKind() == DeclarationName::NameKind::ObjCOneArgSelector) {
    const Selector &Sel = DeclName.getObjCSelector();
    std::vector<std::string> Result;
    for (unsigned Slot = 0; Slot < Sel.getNumArgs(); ++Slot) {
      Result.push_back(Sel.getNameForSlot(Slot).str());
    }
    return Result;
  }
  return {DeclName.getAsString()};
}
} // namespace

RenameSymbolName::RenameSymbolName(const DeclarationName &DeclName)
    : RenameSymbolName(extractNamePieces(DeclName)) {}

RenameSymbolName::RenameSymbolName(ArrayRef<std::string> NamePieces) {
  for (const auto &Piece : NamePieces)
    this->NamePieces.push_back(Piece);
}

std::optional<std::string> RenameSymbolName::getSinglePiece() const {
  if (getNamePieces().size() == 1) {
    return NamePieces.front();
  }
  return std::nullopt;
}

std::string RenameSymbolName::getAsString() const {
  std::string Result;
  llvm::raw_string_ostream OS(Result);
  this->print(OS);
  return Result;
}

void RenameSymbolName::print(raw_ostream &OS) const {
  llvm::interleave(NamePieces, OS, ":");
}

SymbolRange::SymbolRange(Range R) : Ranges({R}) {}

SymbolRange::SymbolRange(std::vector<Range> Ranges)
    : Ranges(std::move(Ranges)) {}

Range SymbolRange::range() const { return Ranges.front(); }

bool operator==(const SymbolRange &LHS, const SymbolRange &RHS) {
  return LHS.Ranges == RHS.Ranges;
}
bool operator!=(const SymbolRange &LHS, const SymbolRange &RHS) {
  return !(LHS == RHS);
}
bool operator<(const SymbolRange &LHS, const SymbolRange &RHS) {
  return LHS.range() < RHS.range();
}

llvm::Expected<RenameResult> rename(const RenameInputs &RInputs) {
  assert(!RInputs.Index == !RInputs.FS &&
         "Index and FS must either both be specified or both null.");
  trace::Span Tracer("Rename flow");
  const auto &Opts = RInputs.Opts;
  ParsedAST &AST = RInputs.AST;
  const SourceManager &SM = AST.getSourceManager();
  llvm::StringRef MainFileCode = SM.getBufferData(SM.getMainFileID());
  // Try to find the tokens adjacent to the cursor position.
  auto Loc = sourceLocationInMainFile(SM, RInputs.Pos);
  if (!Loc)
    return Loc.takeError();
  Range CurrentIdentifier;
  llvm::DenseSet<const NamedDecl *> DeclsUnderCursor;
  const MacroRecordTable &MacroRecords = AST.getMacroRecordTable();
  // A macro's link records (K4) come first: the token is a definition or a
  // use of a DSL-local name. A linked token that is no name (a number, a
  // punctuator) is left to the paths below, which refuse it as they refuse
  // it unlinked.
  std::optional<MacroRecordTable::Extent> LinkMember =
      MacroRecords.linkMember(*Loc, AST.getTokens());
  if (LinkMember) {
    const syntax::Token *Tok = recordedToken(AST, *LinkMember);
    if (!Tok || (!tok::isAnyIdentifier(Tok->kind()) &&
                 !tok::getKeywordSpelling(Tok->kind())))
      LinkMember.reset();
  }
  // A macro's reference record at the token (K3) says what the token means;
  // this also covers a token that is no identifier, such as `for`.
  MacroRecordTable::ReferenceLookup Recorded =
      LinkMember ? MacroRecordTable::ReferenceLookup()
                 : MacroRecords.referenceTouching(*Loc, AST.getTokens());
  if (LinkMember) {
    SourceLocation MemberLoc =
        SM.getComposedLoc(SM.getMainFileID(), LinkMember->Begin);
    if (MacroRecords.linksDisagree(MemberLoc, SM))
      return macroRenameError(RInputs.MainFilePath,
                              extentOccurrence(SM, *LinkMember),
                              "the links at the token disagree");
    llvm::SmallVector<MacroRecordTable::Extent, 4> Group =
        MacroRecords.linkGroup(MemberLoc, SM);
    // A truncated group proves nothing, whichever rename it would be: a link
    // that its invocation dropped may have joined other tokens to it.
    if (MacroRecords.linksTruncated(MemberLoc, SM))
      return macroRenameError(RInputs.MainFilePath,
                              extentOccurrence(SM, Group.front()),
                              "the invocation's records were truncated");
    // A group whose root names a declaration is that declaration's: the
    // rename is the one started at the root, and the join edits the token.
    const NamedDecl *Linked = nullptr;
    if (std::optional<MacroRecordTable::Extent> Root =
            linkGroupRoot(MacroRecords, Group, SM)) {
      SourceLocation RootLoc =
          SM.getComposedLoc(SM.getMainFileID(), Root->Begin);
      // A reference record at the root that renames its entity through the
      // token, but cannot, names no declaration (linkedDeclaration), and the
      // token is no DSL-local name either: K3's refusal.
      MacroRecordTable::ReferenceLookup RootRecord =
          MacroRecords.referenceAt(RootLoc, SM);
      if (RootRecord.Ref && RootRecord.Ref->RenameThrough)
        if (std::optional<std::string> Refusal = renameThroughRefusal(
                AST, RootRecord.Ref->Range,
                RootRecord.Ref->Entity->getDeclName().getAsString()))
          return macroRenameError(RInputs.MainFilePath,
                                  extentOccurrence(SM, RootRecord.Range),
                                  *Refusal);
      Linked = linkedDeclaration(AST, RootLoc);
    }
    if (!Linked)
      return renameMacroLinkGroup(AST, MemberLoc, Group, RInputs.NewName,
                                  RInputs.MainFilePath);
    CurrentIdentifier = extentRange(*LinkMember, SM);
    DeclsUnderCursor.insert(canonicalRenameDecl(Linked));
  } else if (Recorded.Disagree || Recorded.Ref) {
    QuoteTokenOccurrence Occurrence = extentOccurrence(SM, Recorded.Range);
    if (Recorded.Disagree)
      return macroRenameError(RInputs.MainFilePath, Occurrence,
                              "the records at the token disagree");
    const MacroRecordTable::Reference &Ref = *Recorded.Ref;
    if (!Ref.RenameThrough)
      return macroRenameError(
          RInputs.MainFilePath, Occurrence,
          llvm::formatv("the macro does not rename '{0}' through this token",
                        Ref.Entity->getQualifiedNameAsString())
              .str());
    if (std::optional<std::string> Refusal = renameThroughRefusal(
            AST, Ref.Range, Ref.Entity->getDeclName().getAsString()))
      return macroRenameError(RInputs.MainFilePath, Occurrence, *Refusal);
    CurrentIdentifier = extentRange(Ref.Range, SM);
    DeclsUnderCursor.insert(canonicalRenameDecl(Ref.Entity));
  } else {
    const syntax::Token *IdentifierToken =
        spelledIdentifierTouching(*Loc, AST.getTokens());

    // Renames should only triggered on identifiers.
    if (!IdentifierToken)
      return makeError(ReasonToReject::NoSymbolFound);
    CurrentIdentifier = halfOpenToRange(
        SM, CharSourceRange::getCharRange(IdentifierToken->location(),
                                          IdentifierToken->endLocation()));
    // FIXME: Renaming macros is not supported yet, the macro-handling code
    // should be moved to rename tooling library.
    if (locateMacroAt(*IdentifierToken, AST.getPreprocessor()))
      return makeError(ReasonToReject::UnsupportedSymbol);

    const QuoteTokenTable &QuoteTokens = AST.getQuoteTokenTable();
    bool CursorInQuote = QuoteTokens.contains(IdentifierToken->location(), SM);
    if (CursorInQuote) {
      SourceLocation QuoteLoc =
          QuoteTokens.tokenLocation(IdentifierToken->location(), SM);
      QuoteTokenOccurrence Occurrence = quoteOccurrence(SM, QuoteLoc);
      const auto &LangOpts = AST.getASTContext().getLangOpts();
      if (isHeaderFile(RInputs.MainFilePath, LangOpts))
        return quoteRenameError(RInputs.MainFilePath, Occurrence,
                                "the quote is in a header");
      if (LangOpts.isCompilingModule())
        return quoteRenameError(RInputs.MainFilePath, Occurrence,
                                "the quote is in a module interface");
      const auto *Resolution =
          QuoteTokens.lookup(IdentifierToken->location(), SM);
      if (!Resolution || !Resolution->Expansions)
        return quoteRenameError(RInputs.MainFilePath, Occurrence,
                                "the token has no expansions");
      if (Resolution->Ambiguous)
        return quoteRenameError(RInputs.MainFilePath, Occurrence,
                                "expansions resolve to different symbols");
      if (Resolution->Targets.size() != 1)
        return quoteRenameError(RInputs.MainFilePath, Occurrence,
                                "the token does not resolve to one symbol");
      if (Resolution->Targets.front().Role != QuoteTokenRole::Reference)
        return quoteRenameError(RInputs.MainFilePath, Occurrence,
                                "the token declares a symbol");
      DeclsUnderCursor.insert(
          canonicalRenameDecl(Resolution->Targets.front().Decl));
    } else {
      DeclsUnderCursor = locateDeclAt(AST, IdentifierToken->location());
    }
  }
  filterRenameTargets(DeclsUnderCursor);
  if (DeclsUnderCursor.empty())
    return makeError(ReasonToReject::NoSymbolFound);
  if (DeclsUnderCursor.size() > 1)
    return makeError(ReasonToReject::AmbiguousSymbol);

  const auto &RenameDecl = **DeclsUnderCursor.begin();
  static constexpr trace::Metric RenameTriggerCounter(
      "rename_trigger_count", trace::Metric::Counter, "decl_kind");
  RenameTriggerCounter.record(1, RenameDecl.getDeclKindName());

  std::string Placeholder = getName(RenameDecl);
  auto Invalid = checkName(RenameDecl, RInputs.NewName, Placeholder);
  if (Invalid)
    return std::move(Invalid);

  auto Reject =
      renameable(RenameDecl, RInputs.MainFilePath, RInputs.Index, Opts);
  if (Reject)
    return makeError(*Reject);

  if (auto Err =
          checkMacroInvocationTokens(AST, RenameDecl, RInputs.MainFilePath))
    return std::move(Err);
  auto QuoteEdits =
      quoteTokenRenameEdits(AST, RenameDecl, RInputs.MainFilePath);
  if (!QuoteEdits)
    return QuoteEdits.takeError();

  // We have two implementations of the rename:
  //   - AST-based rename: used for renaming local symbols, e.g. variables
  //     defined in a function body;
  //   - index-based rename: used for renaming non-local symbols, and not
  //     feasible for local symbols (as by design our index don't index these
  //     symbols by design;
  // To make cross-file rename work for local symbol, we use a hybrid solution:
  //   - run AST-based rename on the main file;
  //   - run index-based rename on other affected files;
  auto MainFileRenameEdit = renameWithinFile(AST, RenameDecl, RInputs.NewName,
                                             RInputs.MainFilePath, *QuoteEdits);
  if (!MainFileRenameEdit)
    return MainFileRenameEdit.takeError();
  if (!MainFileRenameEdit->empty() && RenameDecl.getIdentifier()) {
    if (auto InjectedQuote = findInjectedQuoteReference(AST, RenameDecl)) {
      SourceLocation QuoteLoc = InjectedQuote->second.Loc;
      if (!SM.isInMainFile(QuoteLoc))
        return quoteRenameError(SM.getFilename(QuoteLoc), InjectedQuote->second,
                                "the quote is outside the main file");
    }
  }

  llvm::DenseSet<Range> RenamedRanges;
  if (!isa<ObjCMethodDecl>(RenameDecl)) {
    // TODO: Insert the ranges from the ObjCMethodDecl/ObjCMessageExpr selector
    // pieces which are being renamed. This will require us to make changes to
    // locateDeclAt to preserve this AST node.
    RenamedRanges.insert(CurrentIdentifier);
  }

  // Check the rename-triggering location is actually being renamed.
  // This is a robustness check to avoid surprising rename results -- if the
  // the triggering location is not actually the name of the node we identified
  // (e.g. for broken code), then rename is likely not what users expect, so we
  // reject this kind of rename.
  for (const auto &Range : RenamedRanges) {
    auto StartOffset = positionToOffset(MainFileCode, Range.start);
    auto EndOffset = positionToOffset(MainFileCode, Range.end);
    if (!StartOffset)
      return StartOffset.takeError();
    if (!EndOffset)
      return EndOffset.takeError();
    if (llvm::none_of(
            *MainFileRenameEdit,
            [&StartOffset, &EndOffset](const clang::tooling::Replacement &R) {
              return R.getOffset() == *StartOffset &&
                     R.getLength() == *EndOffset - *StartOffset;
            })) {
      return makeError(ReasonToReject::NoSymbolFound);
    }
  }
  RenameResult Result;
  Result.Target = CurrentIdentifier;
  Result.Placeholder = Placeholder;
  Edit MainFileEdits = Edit(MainFileCode, std::move(*MainFileRenameEdit));
  for (const TextEdit &TE : MainFileEdits.asTextEdits())
    Result.LocalChanges.push_back(TE.range);

  // return the main file edit if this is a within-file rename or the symbol
  // being renamed is function local.
  if (isLocalSymbol(RenameDecl)) {
    Result.GlobalChanges = FileEdits(
        {std::make_pair(RInputs.MainFilePath, std::move(MainFileEdits))});
    return Result;
  }

  // If the index is nullptr, we don't know the completeness of the result, so
  // we don't populate the field GlobalChanges.
  if (!RInputs.Index) {
    assert(Result.GlobalChanges.empty());
    return Result;
  }

  auto OtherFilesEdits = renameOutsideFile(
      RenameDecl, RInputs.MainFilePath, RInputs.NewName, *RInputs.Index,
      Opts.LimitFiles == 0 ? std::numeric_limits<size_t>::max()
                           : Opts.LimitFiles,
      *RInputs.FS);
  if (!OtherFilesEdits)
    return OtherFilesEdits.takeError();
  Result.GlobalChanges = *OtherFilesEdits;
  // Attach the rename edits for the main file.
  Result.GlobalChanges.try_emplace(RInputs.MainFilePath,
                                   std::move(MainFileEdits));
  return Result;
}

llvm::Expected<Edit> buildRenameEdit(llvm::StringRef AbsFilePath,
                                     llvm::StringRef InitialCode,
                                     std::vector<SymbolRange> Occurrences,
                                     llvm::ArrayRef<llvm::StringRef> NewNames) {
  trace::Span Tracer("BuildRenameEdit");
  SPAN_ATTACH(Tracer, "file_path", AbsFilePath);
  SPAN_ATTACH(Tracer, "rename_occurrences",
              static_cast<int64_t>(Occurrences.size()));

  assert(llvm::is_sorted(Occurrences));
  assert(llvm::unique(Occurrences) == Occurrences.end() &&
         "Occurrences must be unique");

  // These two always correspond to the same position.
  Position LastPos{0, 0};
  size_t LastOffset = 0;

  auto Offset = [&](const Position &P) -> llvm::Expected<size_t> {
    assert(LastPos <= P && "malformed input");
    Position Shifted = {
        P.line - LastPos.line,
        P.line > LastPos.line ? P.character : P.character - LastPos.character};
    auto ShiftedOffset =
        positionToOffset(InitialCode.substr(LastOffset), Shifted);
    if (!ShiftedOffset)
      return error("fail to convert the position {0} to offset ({1})", P,
                   ShiftedOffset.takeError());
    LastPos = P;
    LastOffset += *ShiftedOffset;
    return LastOffset;
  };

  struct OccurrenceOffset {
    size_t Start;
    size_t End;
    llvm::StringRef NewName;

    OccurrenceOffset(size_t Start, size_t End, llvm::StringRef NewName)
        : Start(Start), End(End), NewName(NewName) {}
  };

  std::vector<OccurrenceOffset> OccurrencesOffsets;
  for (const auto &SR : Occurrences) {
    for (auto [Range, NewName] : llvm::zip(SR.Ranges, NewNames)) {
      auto StartOffset = Offset(Range.start);
      if (!StartOffset)
        return StartOffset.takeError();
      auto EndOffset = Offset(Range.end);
      if (!EndOffset)
        return EndOffset.takeError();
      // Nothing to do if the token/name hasn't changed.
      auto CurName =
          InitialCode.substr(*StartOffset, *EndOffset - *StartOffset);
      if (CurName == NewName)
        continue;
      OccurrencesOffsets.emplace_back(*StartOffset, *EndOffset, NewName);
    }
  }

  tooling::Replacements RenameEdit;
  for (const auto &R : OccurrencesOffsets) {
    auto ByteLength = R.End - R.Start;
    if (auto Err = RenameEdit.add(
            tooling::Replacement(AbsFilePath, R.Start, ByteLength, R.NewName)))
      return std::move(Err);
  }
  return Edit(InitialCode, std::move(RenameEdit));
}

// Details:
//  - lex the draft code to get all rename candidates, this yields a superset
//    of candidates.
//  - apply range patching heuristics to generate "authoritative" occurrences,
//    cases we consider:
//      (a) index returns a subset of candidates, we use the indexed results.
//        - fully equal, we are sure the index is up-to-date
//        - proper subset, index is correct in most cases? there may be false
//          positives (e.g. candidates got appended), but rename is still safe
//      (b) index returns non-candidate results, we attempt to map the indexed
//          ranges onto candidates in a plausible way (e.g. guess that lines
//          were inserted). If such a "near miss" is found, the rename is still
//          possible
std::optional<std::vector<SymbolRange>>
adjustRenameRanges(llvm::StringRef DraftCode, const RenameSymbolName &Name,
                   std::vector<Range> Indexed, const LangOptions &LangOpts) {
  trace::Span Tracer("AdjustRenameRanges");
  assert(!Indexed.empty());
  assert(llvm::is_sorted(Indexed));
  std::vector<SymbolRange> Lexed =
      collectRenameIdentifierRanges(Name, DraftCode, LangOpts);
  llvm::sort(Lexed);
  return getMappedRanges(Indexed, Lexed);
}

std::optional<std::vector<SymbolRange>>
getMappedRanges(ArrayRef<Range> Indexed, ArrayRef<SymbolRange> Lexed) {
  trace::Span Tracer("GetMappedRanges");
  assert(!Indexed.empty());
  assert(llvm::is_sorted(Indexed));
  assert(llvm::is_sorted(Lexed));

  if (Indexed.size() > Lexed.size()) {
    vlog("The number of lexed occurrences is less than indexed occurrences");
    SPAN_ATTACH(
        Tracer, "error",
        "The number of lexed occurrences is less than indexed occurrences");
    return std::nullopt;
  }
  // Fast check for the special subset case.
  if (llvm::includes(Indexed, Lexed))
    return Lexed.vec();

  std::vector<size_t> Best;
  size_t BestCost = std::numeric_limits<size_t>::max();
  bool HasMultiple = false;
  std::vector<size_t> ResultStorage;
  int Fuel = 10000;
  findNearMiss(ResultStorage, Indexed, Lexed, 0, Fuel,
               [&](const std::vector<size_t> &Matched) {
                 size_t MCost =
                     renameRangeAdjustmentCost(Indexed, Lexed, Matched);
                 if (MCost < BestCost) {
                   BestCost = MCost;
                   Best = std::move(Matched);
                   HasMultiple = false; // reset
                   return;
                 }
                 if (MCost == BestCost)
                   HasMultiple = true;
               });
  if (HasMultiple) {
    vlog("The best near miss is not unique.");
    SPAN_ATTACH(Tracer, "error", "The best near miss is not unique");
    return std::nullopt;
  }
  if (Best.empty()) {
    vlog("Didn't find a near miss.");
    SPAN_ATTACH(Tracer, "error", "Didn't find a near miss");
    return std::nullopt;
  }
  std::vector<SymbolRange> Mapped;
  for (auto I : Best)
    Mapped.push_back(Lexed[I]);
  SPAN_ATTACH(Tracer, "mapped_ranges", static_cast<int64_t>(Mapped.size()));
  return Mapped;
}

// The cost is the sum of the implied edit sizes between successive diffs, only
// simple edits are considered:
//   - insert/remove a line (change line offset)
//   - insert/remove a character on an existing line (change column offset)
//
// Example I, total result is 1 + 1 = 2.
//   diff[0]: line + 1 <- insert a line before edit 0.
//   diff[1]: line + 1
//   diff[2]: line + 1
//   diff[3]: line + 2 <- insert a line before edits 2 and 3.
//
// Example II, total result is 1 + 1 + 1 = 3.
//   diff[0]: line + 1  <- insert a line before edit 0.
//   diff[1]: column + 1 <- remove a line between edits 0 and 1, and insert a
//   character on edit 1.
size_t renameRangeAdjustmentCost(ArrayRef<Range> Indexed,
                                 ArrayRef<SymbolRange> Lexed,
                                 ArrayRef<size_t> MappedIndex) {
  assert(Indexed.size() == MappedIndex.size());
  assert(llvm::is_sorted(Indexed));
  assert(llvm::is_sorted(Lexed));

  int LastLine = -1;
  int LastDLine = 0, LastDColumn = 0;
  int Cost = 0;
  for (size_t I = 0; I < Indexed.size(); ++I) {
    int DLine =
        Indexed[I].start.line - Lexed[MappedIndex[I]].range().start.line;
    int DColumn = Indexed[I].start.character -
                  Lexed[MappedIndex[I]].range().start.character;
    int Line = Indexed[I].start.line;
    if (Line != LastLine)
      LastDColumn = 0; // column offsets don't carry cross lines.
    Cost += abs(DLine - LastDLine) + abs(DColumn - LastDColumn);
    std::tie(LastLine, LastDLine, LastDColumn) = std::tie(Line, DLine, DColumn);
  }
  return Cost;
}

} // namespace clangd
} // namespace clang
