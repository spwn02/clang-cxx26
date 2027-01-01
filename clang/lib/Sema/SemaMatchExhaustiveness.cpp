//===--- SemaMatchExhaustiveness.cpp - Pattern exhaustiveness checking ----===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// Implements a conservative usefulness check for C++ pattern matching.
///
//===----------------------------------------------------------------------===//

#include "clang/AST/ExprCXX.h"
#include "clang/AST/MatchPattern.h"
#include "clang/AST/Type.h"
#include "clang/Sema/Sema.h"

#include <memory>
#include <optional>

using namespace clang;

namespace {

enum class Usefulness { NotUseful, MaybeUseful, Useful };
enum class ConstructorDomain { Required, RequiredAndResidual };

struct CtorKey {
  enum Kind {
    Wildcard,
    Bool,
    Integer,
    IntegerRest,
    Enum,
    EnumRest,
    Product,
    Alternative,
    AlternativeRest,
    OpenAlternative,
    OpenAlternativeRest,
    OpenAlternativeEmpty
  } K;
  bool BoolValue = false;
  llvm::APSInt IntegralValue;
  const EnumConstantDecl *Enumerator = nullptr;
  unsigned Arity = 0;
  SmallVector<QualType, 4> FieldTypes;
  QualType AlternativeOwnerType;
  QualType AlternativeIndexType;
  unsigned AlternativeIndex = 0;
  SmallVector<QualType, 4> AlternativeTypes;
  SmallVector<unsigned char, 4> ProjectableAlternatives;
  SmallVector<unsigned char, 4> EmptyAlternatives;
  SmallVector<Expr *, 4> AlternativeValues;
  bool IsExhaustive = true;
  bool HasParameterizedIndexName = false;
  QualType OpenAlternativeType;
  bool IsOpenAlternativeInitialization = false;

  static CtorKey wildcardCtor() {
    CtorKey C;
    C.K = Wildcard;
    return C;
  }

  static CtorKey boolCtor(bool Value) {
    CtorKey C;
    C.K = Bool;
    C.BoolValue = Value;
    return C;
  }

  static CtorKey integerCtor(llvm::APSInt Value) {
    CtorKey C;
    C.K = Integer;
    C.IntegralValue = std::move(Value);
    return C;
  }

  static CtorKey integerRestCtor(llvm::APSInt Witness) {
    CtorKey C;
    C.K = IntegerRest;
    C.IntegralValue = std::move(Witness);
    return C;
  }

  static CtorKey enumCtor(llvm::APSInt Value,
                          const EnumConstantDecl *Enumerator = nullptr) {
    CtorKey C;
    C.K = Enum;
    C.IntegralValue = std::move(Value);
    C.Enumerator = Enumerator;
    return C;
  }

  static CtorKey enumRestCtor() {
    CtorKey C;
    C.K = EnumRest;
    return C;
  }

  static CtorKey productCtor(unsigned Arity,
                             ArrayRef<QualType> FieldTypes = {}) {
    CtorKey C;
    C.K = Product;
    C.Arity = Arity;
    C.FieldTypes.append(FieldTypes.begin(), FieldTypes.end());
    return C;
  }

  static CtorKey alternativeCtor(QualType OwnerType, QualType IndexType,
                                 unsigned Index,
                                 ArrayRef<QualType> Types,
                                 ArrayRef<unsigned char> Projectable,
                                 ArrayRef<unsigned char> Empty,
                                 ArrayRef<Expr *> Values, bool IsExhaustive,
                                 bool HasParameterizedIndexName) {
    CtorKey C;
    C.K = Alternative;
    C.AlternativeOwnerType = OwnerType;
    C.AlternativeIndexType = IndexType;
    C.AlternativeIndex = Index;
    C.AlternativeTypes.append(Types.begin(), Types.end());
    C.ProjectableAlternatives.append(Projectable.begin(), Projectable.end());
    C.EmptyAlternatives.append(Empty.begin(), Empty.end());
    C.AlternativeValues.append(Values.begin(), Values.end());
    C.IsExhaustive = IsExhaustive;
    C.HasParameterizedIndexName = HasParameterizedIndexName;
    return C;
  }

  static CtorKey alternativeRestCtor(QualType OwnerType) {
    CtorKey C;
    C.K = AlternativeRest;
    C.AlternativeOwnerType = OwnerType;
    return C;
  }

  static CtorKey openAlternativeCtor(QualType OwnerType, QualType Type,
                                     bool IsInitialization = false) {
    CtorKey C;
    C.K = OpenAlternative;
    C.AlternativeOwnerType = OwnerType;
    C.OpenAlternativeType = Type;
    C.IsOpenAlternativeInitialization = IsInitialization;
    return C;
  }

  static CtorKey openAlternativeRestCtor(QualType OwnerType) {
    CtorKey C;
    C.K = OpenAlternativeRest;
    C.AlternativeOwnerType = OwnerType;
    return C;
  }

  static CtorKey openAlternativeEmptyCtor(QualType OwnerType) {
    CtorKey C;
    C.K = OpenAlternativeEmpty;
    C.AlternativeOwnerType = OwnerType;
    return C;
  }

  bool operator==(const CtorKey &Other) const {
    if (K != Other.K)
      return false;
    switch (K) {
    case Wildcard:
      return true;
    case Bool:
      return BoolValue == Other.BoolValue;
    case Integer:
      return IntegralValue == Other.IntegralValue;
    case IntegerRest:
      return true;
    case Enum:
      return IntegralValue == Other.IntegralValue;
    case EnumRest:
      return true;
    case Product:
      return Arity == Other.Arity;
    case Alternative:
      return AlternativeOwnerType.getCanonicalType() ==
                 Other.AlternativeOwnerType.getCanonicalType() &&
             AlternativeIndex == Other.AlternativeIndex;
    case AlternativeRest:
      return AlternativeOwnerType.getCanonicalType() ==
             Other.AlternativeOwnerType.getCanonicalType();
    case OpenAlternative:
      return AlternativeOwnerType.getCanonicalType() ==
                 Other.AlternativeOwnerType.getCanonicalType() &&
             OpenAlternativeType.getCanonicalType() ==
                 Other.OpenAlternativeType.getCanonicalType() &&
             IsOpenAlternativeInitialization ==
                 Other.IsOpenAlternativeInitialization;
    case OpenAlternativeRest:
    case OpenAlternativeEmpty:
      return AlternativeOwnerType.getCanonicalType() ==
             Other.AlternativeOwnerType.getCanonicalType();
    }
    llvm_unreachable("unhandled constructor kind");
  }
};

struct CoveragePattern {
  struct OrAlternative {
    const OrPattern *Pattern;
    unsigned Index;
    SourceLocation Loc;
    /// Which or-pattern of the case this is. It is the same in all copies of
    /// the case, see numberOrPatterns.
    unsigned Position = 0;
  };

  enum Kind { Wild, Ctor, Opaque } K = Opaque;
  CtorKey C = CtorKey::productCtor(0);
  SmallVector<std::shared_ptr<CoveragePattern>, 4> Fields;
  SmallVector<QualType, 4> FieldTypes;
  SourceLocation Loc;
  SmallVector<OrAlternative, 2> OrAlternatives;

  static CoveragePattern wild(SourceLocation Loc = {}) {
    CoveragePattern P;
    P.K = Wild;
    P.Loc = Loc;
    return P;
  }

  static CoveragePattern opaque(SourceLocation Loc = {}) {
    CoveragePattern P;
    P.K = Opaque;
    P.Loc = Loc;
    return P;
  }

  static CoveragePattern ctor(CtorKey C, SourceLocation Loc = {}) {
    CoveragePattern P;
    P.K = Ctor;
    P.C = std::move(C);
    P.Loc = Loc;
    return P;
  }

};

using PatternRow = SmallVector<CoveragePattern, 4>;
using TypeRow = SmallVector<QualType, 4>;
using CoveragePatterns = SmallVector<CoveragePattern, 4>;

bool containsOpaquePattern(const CoveragePattern &Pattern) {
  if (Pattern.K == CoveragePattern::Opaque)
    return true;
  return llvm::any_of(Pattern.Fields, [](const auto &Field) {
    return containsOpaquePattern(*Field);
  });
}

struct IntegralValueDomain {
  llvm::APSInt Min;
  llvm::APSInt Max;

  bool contains(const llvm::APSInt &Value) const {
    return llvm::APSInt::compareValues(Min, Value) <= 0 &&
           llvm::APSInt::compareValues(Value, Max) <= 0;
  }
};

llvm::APSInt convertToIntegerLikeType(ASTContext &Ctx, llvm::APSInt V,
                                      QualType T) {
  T = T.getNonReferenceType().getUnqualifiedType();
  if (T->isBooleanType())
    return llvm::APSInt(llvm::APInt(1, !V.isZero()), true);

  QualType IntegerType =
      T->isEnumeralType() ? T->castAsEnumDecl()->getIntegerType() : T;
  unsigned Width = Ctx.getIntWidth(IntegerType);
  bool IsSigned = IntegerType->isSignedIntegerType();
  V = V.extOrTrunc(Width);
  V.setIsSigned(IsSigned);
  return V;
}

std::optional<IntegralValueDomain> integralValueDomain(ASTContext &Ctx,
                                                       QualType T) {
  T = T.getNonReferenceType().getUnqualifiedType();
  if (T->isBooleanType())
    return IntegralValueDomain{llvm::APSInt(llvm::APInt(1, 0), true),
                               llvm::APSInt(llvm::APInt(1, 1), true)};

  if (T->isIntegerType() && !T->isEnumeralType()) {
    unsigned Width = Ctx.getIntWidth(T);
    bool IsUnsigned = T->isUnsignedIntegerType();
    return IntegralValueDomain{llvm::APSInt::getMinValue(Width, IsUnsigned),
                               llvm::APSInt::getMaxValue(Width, IsUnsigned)};
  }

  if (!T->isEnumeralType())
    return std::nullopt;

  const EnumDecl *ED = T->castAsEnumDecl()->getDefinition();
  if (!ED || !ED->isCompleteDefinition())
    return std::nullopt;

  QualType IntegerType = ED->getIntegerType();
  unsigned Width = Ctx.getIntWidth(IntegerType);
  bool IsUnsigned = IntegerType->isUnsignedIntegerType();
  if (ED->isFixed())
    return IntegralValueDomain{llvm::APSInt::getMinValue(Width, IsUnsigned),
                               llvm::APSInt::getMaxValue(Width, IsUnsigned)};

  unsigned NumNegativeBits = ED->getNumNegativeBits();
  unsigned NumPositiveBits = ED->getNumPositiveBits();
  if (!NumNegativeBits) {
    llvm::APSInt Min(llvm::APInt::getZero(Width), IsUnsigned);
    llvm::APSInt Max(llvm::APInt::getLowBitsSet(Width, NumPositiveBits),
                     IsUnsigned);
    return IntegralValueDomain{std::move(Min), std::move(Max)};
  }

  unsigned NumBits = std::max(NumNegativeBits, NumPositiveBits + 1);
  llvm::APSInt Min(llvm::APInt::getSignedMinValue(NumBits).sextOrTrunc(Width),
                   false);
  llvm::APSInt Max(llvm::APInt::getSignedMaxValue(NumBits).sextOrTrunc(Width),
                   false);
  return IntegralValueDomain{std::move(Min), std::move(Max)};
}

const EnumConstantDecl *findEnumerator(ASTContext &Ctx, QualType T,
                                       llvm::APSInt &Value) {
  const EnumDecl *ED = T->castAsEnumDecl()->getDefinition();
  if (!ED)
    return nullptr;

  Value = convertToIntegerLikeType(Ctx, Value, T);
  for (const EnumConstantDecl *ECD : ED->enumerators()) {
    llvm::APSInt EnumValue = ECD->getInitVal();
    EnumValue = convertToIntegerLikeType(Ctx, EnumValue, T);
    if (EnumValue == Value)
      return ECD;
  }
  return nullptr;
}

std::optional<CoveragePatterns> constantPatternsFor(Sema &S, Expr *Condition,
                                                    QualType SubjectType,
                                                    SourceLocation Loc) {
  auto *Comparison = dyn_cast_or_null<BinaryOperator>(Condition);
  if (!Comparison || Comparison->getOpcode() != BO_EQ)
    return std::nullopt;
  if (Comparison->getRHS()->isValueDependent())
    return std::nullopt;

  Expr::EvalResult Result;
  if (!Comparison->getRHS()->EvaluateAsInt(Result, S.Context))
    return std::nullopt;

  SubjectType = SubjectType.getNonReferenceType().getUnqualifiedType();
  std::optional<IntegralValueDomain> Domain =
      integralValueDomain(S.Context, SubjectType);
  if (!Domain)
    return std::nullopt;

  // Reverse the conversions applied by built-in ==, then verify the candidate
  // by converting it forward again. This distinguishes an unsigned subject
  // compared with -1 from an unsigned char subject compared with 256.
  llvm::APSInt Compared = convertToIntegerLikeType(
      S.Context, Result.Val.getInt(), Comparison->getRHS()->getType());
  llvm::APSInt Value =
      convertToIntegerLikeType(S.Context, Compared, SubjectType);
  llvm::APSInt ConvertedSubject = convertToIntegerLikeType(
      S.Context, Value, Comparison->getLHS()->getType());
  if (!Domain->contains(Value) || ConvertedSubject != Compared)
    return CoveragePatterns{};

  if (SubjectType->isBooleanType())
    return CoveragePatterns{
        CoveragePattern::ctor(CtorKey::boolCtor(!Value.isZero()), Loc)};

  if (SubjectType->isIntegerType() && !SubjectType->isEnumeralType())
    return CoveragePatterns{
        CoveragePattern::ctor(CtorKey::integerCtor(std::move(Value)), Loc)};

  if (SubjectType->isEnumeralType()) {
    const EnumConstantDecl *ECD = findEnumerator(S.Context, SubjectType, Value);
    return CoveragePatterns{
        CoveragePattern::ctor(CtorKey::enumCtor(std::move(Value), ECD), Loc)};
  }

  return std::nullopt;
}

CoveragePatterns makePatterns(Sema &S, MatchPattern *Pattern,
                              const MatchPatternInstantiation *Instantiation,
                              QualType Type) {
  Type = Type.getNonReferenceType().getUnqualifiedType();
  switch (Pattern->getMatchPatternClass()) {
  case MatchPattern::WildcardPatternClass:
    return {CoveragePattern::wild(Pattern->getBeginLoc())};

  case MatchPattern::DeclarationPatternClass: {
    auto *P = static_cast<DeclarationPattern *>(Pattern);
    const MatchPatternInfo *Info = Instantiation->find(P);
    if (Info && Info->Projection &&
        Info->Projection->getKind() == MatchProjection::CastProjection)
      return {CoveragePattern::opaque(Pattern->getBeginLoc())};
    return {CoveragePattern::wild(Pattern->getBeginLoc())};
  }

  case MatchPattern::TypePatternClass: {
    auto *P = static_cast<TypePattern *>(Pattern);
    const MatchPatternInfo *Info = Instantiation->find(P);
    if (!Info || !Info->TypePatternResolved)
      return {CoveragePattern::opaque(Pattern->getBeginLoc())};
    if (Info->Projection)
      return {CoveragePattern::opaque(Pattern->getBeginLoc())};
    if (!Info->TypePatternMatches)
      return {};
    return {CoveragePattern::wild(Pattern->getBeginLoc())};
  }

  case MatchPattern::ExpressionPatternClass: {
    auto *P = static_cast<ExpressionPattern *>(Pattern);
    const MatchPatternInfo *Info = Instantiation->find(P);
    if (Info && Info->IsAlternativeValuePattern) {
      CoveragePatterns Results;
      for (unsigned Index : Info->SelectedAlternatives)
        Results.push_back(CoveragePattern::ctor(
            CtorKey::alternativeCtor(
                Info->AlternativeTraitsType, Info->AlternativeIndexType, Index,
                Info->AlternativeTypes,
                Info->ProjectableAlternatives, Info->EmptyAlternatives,
                Info->AlternativeValues, Info->IsExhaustive,
                Info->HasParameterizedIndexName),
            P->getBeginLoc()));
      return Results;
    }
    if (auto Constants = constantPatternsFor(
            S, Info ? Info->Condition : nullptr, Type, P->getBeginLoc()))
      return std::move(*Constants);
    return {CoveragePattern::opaque(Pattern->getBeginLoc())};
  }

  case MatchPattern::ParenPatternClass:
    return makePatterns(S,
                        static_cast<ParenPattern *>(Pattern)->getSubPattern(),
                        Instantiation, Type);

  case MatchPattern::OrPatternClass: {
    auto *P = static_cast<OrPattern *>(Pattern);
    CoveragePatterns Results;
    for (auto [I, Alternative] : llvm::enumerate(P->alternatives())) {
      if (!Instantiation->isViableOrAlternative(P, I))
        continue;
      CoveragePatterns ChildPatterns =
          makePatterns(S, Alternative, Instantiation, Type);
      for (CoveragePattern &Child : ChildPatterns) {
        Child.OrAlternatives.push_back(
            {P, static_cast<unsigned>(I), Alternative->getBeginLoc()});
        Results.push_back(std::move(Child));
      }
    }
    return Results;
  }

  case MatchPattern::DecompositionPatternClass: {
    auto *P = static_cast<DecompositionPattern *>(Pattern);
    ArrayRef<MatchPattern *> Patterns =
        Instantiation->getDecompositionPatterns(P);
    CoveragePattern Initial = CoveragePattern::ctor(
        CtorKey::productCtor(Patterns.size()), P->getBeginLoc());
    CoveragePatterns Results = {std::move(Initial)};
    const MatchPatternInfo *Info = Instantiation->find(P);
    DecompositionDecl *DD = Info && Info->Projection
                                ? Info->Projection->getDecomposedDecl()
                                : nullptr;
    unsigned I = 0;
    for (MatchPattern *Child : Patterns) {
      QualType FieldType = S.Context.DependentTy;
      if (DD && I < DD->bindings().size())
        FieldType = DD->bindings()[I]->getBinding()->getType();
      CoveragePatterns Children =
          makePatterns(S, Child, Instantiation, FieldType);
      CoveragePatterns Expanded;
      for (const CoveragePattern &Result : Results) {
        for (const CoveragePattern &ChildPattern : Children) {
          CoveragePattern Copy = Result;
          Copy.FieldTypes.push_back(FieldType);
          Copy.Fields.push_back(
              std::make_shared<CoveragePattern>(ChildPattern));
          llvm::append_range(Copy.OrAlternatives, ChildPattern.OrAlternatives);
          Expanded.push_back(std::move(Copy));
        }
      }
      Results = std::move(Expanded);
      ++I;
    }
    for (CoveragePattern &Result : Results)
      Result.C.FieldTypes = Result.FieldTypes;
    return Results;
  }

  case MatchPattern::AlternativePatternClass: {
    auto *P = static_cast<AlternativePattern *>(Pattern);
    const MatchPatternInfo *Info = Instantiation->find(P);
    if (Info && Info->IsOpenAlternative) {
      if (P->isEmpty())
        return {CoveragePattern::ctor(CtorKey::openAlternativeEmptyCtor(Type),
                                      P->getBeginLoc())};
      if (Info->OpenAlternativeType.isNull())
        return {CoveragePattern::opaque(P->getBeginLoc())};

      CtorKey C =
          CtorKey::openAlternativeCtor(Type, Info->OpenAlternativeType,
                                       Info->IsOpenAlternativeInitialization);
      CoveragePattern Initial =
          CoveragePattern::ctor(std::move(C), P->getBeginLoc());
      CoveragePatterns Results;
      QualType FieldType = Info->OpenAlternativeType;
      if (Info->Projection && Info->Projection->getProjectedExpr())
        FieldType = Info->Projection->getProjectedExpr()->getType();
      for (CoveragePattern &Child :
           makePatterns(S, P->getSubPattern(), Instantiation, FieldType)) {
        CoveragePattern Result = Initial;
        Result.FieldTypes.push_back(FieldType);
        llvm::append_range(Result.OrAlternatives, Child.OrAlternatives);
        Result.Fields.push_back(
            std::make_shared<CoveragePattern>(std::move(Child)));
        Results.push_back(std::move(Result));
      }
      return Results;
    }
    if (!Info || Info->SelectedAlternatives.empty())
      return {CoveragePattern::opaque(Pattern->getBeginLoc())};

    CoveragePatterns Results;
    for (unsigned Index : Info->SelectedAlternatives) {
      CtorKey C = CtorKey::alternativeCtor(
          Info->AlternativeTraitsType, Info->AlternativeIndexType, Index,
                Info->AlternativeTypes,
          Info->ProjectableAlternatives, Info->EmptyAlternatives,
          Info->AlternativeValues, Info->IsExhaustive,
          Info->HasParameterizedIndexName);
      CoveragePattern Result =
          CoveragePattern::ctor(std::move(C), P->getBeginLoc());
      if (!Info->ProjectableAlternatives[Index] || !P->getSubPattern()) {
        Results.push_back(std::move(Result));
        continue;
      }

      QualType FieldType = Info->AlternativeTypes[Index];
      if (Info->Projection && Info->Projection->getProjectedExpr())
        FieldType = Info->Projection->getProjectedExpr()->getType();
      CoveragePatterns Children;
      if (const TypePattern *Selector = P->getTypeSelector()) {
        const MatchPatternInfo *SelectorInfo = Instantiation->find(Selector);
        if (!SelectorInfo || !SelectorInfo->TypePatternResolved)
          Children = {CoveragePattern::opaque(Selector->getBeginLoc())};
        else if (!SelectorInfo->TypePatternMatches)
          continue;
        else if (SelectorInfo->Projection)
          Children = {CoveragePattern::opaque(Selector->getBeginLoc())};
      }
      if (Children.empty())
        Children =
            makePatterns(S, P->getSubPattern(), Instantiation, FieldType);
      for (CoveragePattern &Child : Children) {
        CoveragePattern Copy = Result;
        Copy.FieldTypes.push_back(FieldType);
        llvm::append_range(Copy.OrAlternatives, Child.OrAlternatives);
        Copy.Fields.push_back(
            std::make_shared<CoveragePattern>(std::move(Child)));
        Results.push_back(std::move(Copy));
      }
    }
    return Results;
  }
  }
  llvm_unreachable("unhandled pattern kind");
}

CoveragePattern makeAlternativeDomainPattern(
    const MatchPatternInfo &Info, unsigned Index,
    std::optional<CoveragePattern> Field, SourceLocation Loc) {
  CtorKey C = CtorKey::alternativeCtor(
      Info.AlternativeTraitsType, Info.AlternativeIndexType, Index,
      Info.AlternativeTypes,
      Info.ProjectableAlternatives, Info.EmptyAlternatives,
      Info.AlternativeValues, Info.IsExhaustive,
      Info.HasParameterizedIndexName);
  CoveragePattern Result = CoveragePattern::ctor(std::move(C), Loc);
  if (Field && Info.ProjectableAlternatives[Index]) {
    Result.FieldTypes.push_back(Info.AlternativeTypes[Index]);
    Result.Fields.push_back(
        std::make_shared<CoveragePattern>(std::move(*Field)));
  }
  return Result;
}

// Build an upper bound on the candidate's structural domain. Constraints away
// from the path to Candidate become wildcards, so an imprecise result can only
// retain an unnecessary specialization.
/// \p InOrPattern is set if \p Candidate is in an or-pattern of \p Pattern.
std::optional<CoveragePattern> makeCandidateDomainPattern(
    MatchPattern *Pattern, const AlternativePattern *Candidate,
    const Sema::MatchPatternState &State, bool &InOrPattern) {
  if (Pattern == Candidate) {
    const MatchPatternInfo *Info = State.find(Pattern);
    if (!Info || Info->SelectedAlternatives.size() != 1)
      return std::nullopt;
    std::optional<CoveragePattern> Field;
    if (Candidate->getSubPattern())
      Field = CoveragePattern::wild(Candidate->getSubPattern()->getBeginLoc());
    return makeAlternativeDomainPattern(
        *Info, Info->SelectedAlternatives.front(), std::move(Field),
        Pattern->getBeginLoc());
  }

  switch (Pattern->getMatchPatternClass()) {
  case MatchPattern::ParenPatternClass:
    return makeCandidateDomainPattern(
        static_cast<ParenPattern *>(Pattern)->getSubPattern(), Candidate, State,
        InOrPattern);

  case MatchPattern::OrPatternClass:
    for (MatchPattern *Child : Pattern->children())
      if (std::optional<CoveragePattern> Domain =
              makeCandidateDomainPattern(Child, Candidate, State,
                                         InOrPattern)) {
        InOrPattern = true;
        return Domain;
      }
    break;

  case MatchPattern::AlternativePatternClass: {
    auto *Alternative = static_cast<AlternativePattern *>(Pattern);
    const MatchPatternInfo *Info = State.find(Alternative);
    if (!Info || Info->SelectedAlternatives.size() != 1 ||
        !Alternative->getSubPattern())
      break;
    std::optional<CoveragePattern> Field = makeCandidateDomainPattern(
        Alternative->getSubPattern(), Candidate, State, InOrPattern);
    if (!Field)
      break;
    return makeAlternativeDomainPattern(
        *Info, Info->SelectedAlternatives.front(), std::move(*Field),
        Pattern->getBeginLoc());
  }

  case MatchPattern::DecompositionPatternClass: {
    auto *Decomposition = static_cast<DecompositionPattern *>(Pattern);
    const MatchPatternInfo *Info = State.find(Decomposition);
    if (!Info || !Info->Projection ||
        !Info->Projection->getDecomposedDecl())
      break;

    ArrayRef<MatchPattern *> Patterns =
        Info->HasExpandedPatterns ? Info->ExpandedPatterns
                                  : Decomposition->patterns();
    SmallVector<BindingDecl *, 4> Bindings;
    llvm::append_range(
        Bindings, Info->Projection->getDecomposedDecl()->flat_bindings());
    if (Bindings.size() != Patterns.size())
      break;

    std::optional<unsigned> CandidateField;
    std::optional<CoveragePattern> CandidateDomain;
    for (auto [I, Child] : llvm::enumerate(Patterns)) {
      CandidateDomain =
          makeCandidateDomainPattern(Child, Candidate, State, InOrPattern);
      if (CandidateDomain) {
        CandidateField = I;
        break;
      }
    }
    if (!CandidateField)
      break;

    CoveragePattern Result = CoveragePattern::ctor(
        CtorKey::productCtor(Patterns.size()), Pattern->getBeginLoc());
    for (auto [I, Child, Binding] : llvm::enumerate(Patterns, Bindings)) {
      QualType FieldType = Binding->getBinding()->getType();
      Result.FieldTypes.push_back(FieldType);
      CoveragePattern Field =
          I == *CandidateField
              ? std::move(*CandidateDomain)
              : CoveragePattern::wild(Child->getBeginLoc());
      Result.Fields.push_back(
          std::make_shared<CoveragePattern>(std::move(Field)));
    }
    Result.C.FieldTypes = Result.FieldTypes;
    return Result;
  }

  case MatchPattern::WildcardPatternClass:
  case MatchPattern::DeclarationPatternClass:
  case MatchPattern::TypePatternClass:
  case MatchPattern::ExpressionPatternClass:
    break;
  }
  return std::nullopt;
}

void appendCtorFields(const CoveragePattern &P, const CtorKey &C,
                      PatternRow &OutPatterns, TypeRow &OutTypes) {
  switch (C.K) {
  case CtorKey::Wildcard:
    llvm_unreachable("wildcard witnesses are not pattern constructors");
  case CtorKey::Bool:
  case CtorKey::Integer:
  case CtorKey::IntegerRest:
  case CtorKey::Enum:
  case CtorKey::EnumRest:
    return;
  case CtorKey::Product:
    for (unsigned I = 0; I < C.Arity; ++I) {
      if (P.K == CoveragePattern::Ctor && P.C == C && I < P.Fields.size()) {
        OutPatterns.push_back(*P.Fields[I]);
        OutTypes.push_back(P.FieldTypes[I]);
      } else {
        OutPatterns.push_back(CoveragePattern::wild(P.Loc));
        OutTypes.push_back(I < P.FieldTypes.size()   ? P.FieldTypes[I]
                           : I < C.FieldTypes.size() ? C.FieldTypes[I]
                                                     : QualType());
      }
    }
    return;
  case CtorKey::Alternative:
    if (!C.ProjectableAlternatives[C.AlternativeIndex])
      return;
    if (P.K == CoveragePattern::Ctor && P.C == C && !P.Fields.empty()) {
      OutPatterns.push_back(*P.Fields.front());
      OutTypes.push_back(P.FieldTypes.front());
    } else {
      OutPatterns.push_back(CoveragePattern::wild(P.Loc));
      OutTypes.push_back(C.AlternativeTypes[C.AlternativeIndex]);
    }
    return;
  case CtorKey::AlternativeRest:
    return;
  case CtorKey::OpenAlternative:
    if (P.K == CoveragePattern::Ctor && P.C == C && !P.Fields.empty()) {
      OutPatterns.push_back(*P.Fields.front());
      OutTypes.push_back(P.FieldTypes.front());
    } else {
      OutPatterns.push_back(CoveragePattern::wild(P.Loc));
      OutTypes.push_back(C.OpenAlternativeType);
    }
    return;
  case CtorKey::OpenAlternativeRest:
  case CtorKey::OpenAlternativeEmpty:
    return;
  }
  llvm_unreachable("unhandled constructor kind");
}

bool specializePattern(const CoveragePattern &P, const CtorKey &C,
                       PatternRow &OutPatterns, TypeRow &OutTypes) {
  switch (P.K) {
  case CoveragePattern::Opaque:
    return false;
  case CoveragePattern::Wild:
    appendCtorFields(P, C, OutPatterns, OutTypes);
    return true;
  case CoveragePattern::Ctor:
    if (!(P.C == C))
      return false;
    appendCtorFields(P, C, OutPatterns, OutTypes);
    return true;
  }
  llvm_unreachable("unhandled coverage pattern kind");
}

std::optional<llvm::APSInt>
firstMissingValueInRange(const IntegralValueDomain &Domain,
                         ArrayRef<llvm::APSInt> SortedValues) {
  auto FindMissing =
      [&](llvm::APSInt Lower,
          const llvm::APSInt &Upper) -> std::optional<llvm::APSInt> {
    llvm::APSInt Expected = std::move(Lower);
    for (const llvm::APSInt &Value : SortedValues) {
      if (llvm::APSInt::compareValues(Value, Expected) < 0)
        continue;
      if (llvm::APSInt::compareValues(Value, Upper) > 0)
        break;
      if (Value != Expected)
        return Expected;
      if (Expected == Upper)
        return std::nullopt;
      ++Expected;
    }
    return Expected;
  };

  // Prefer a small nonnegative witness before looking through negative values.
  llvm::APSInt Zero(llvm::APInt::getZero(Domain.Min.getBitWidth()),
                    Domain.Min.isUnsigned());
  if (Domain.contains(Zero)) {
    if (std::optional<llvm::APSInt> Missing = FindMissing(Zero, Domain.Max))
      return Missing;
    if (Domain.Min != Zero) {
      llvm::APSInt MinusOne(llvm::APInt::getAllOnes(Domain.Min.getBitWidth()),
                            false);
      return FindMissing(Domain.Min, MinusOne);
    }
    return std::nullopt;
  }
  return FindMissing(Domain.Min, Domain.Max);
}

std::optional<SmallVector<CtorKey, 4>>
constructorsForType(Sema &S, QualType Type, ArrayRef<PatternRow> Matrix,
                    const CoveragePattern &Candidate,
                    ConstructorDomain Domain) {
  Type = Type.getNonReferenceType().getUnqualifiedType();
  SmallVector<CtorKey, 4> Ctors;

  if (Type->isVoidType()) {
    Ctors.push_back(CtorKey::productCtor(0));
    return Ctors;
  }

  if (Type->isBooleanType()) {
    Ctors.push_back(CtorKey::boolCtor(false));
    Ctors.push_back(CtorKey::boolCtor(true));
    return Ctors;
  }

  if (Type->isIntegerType() && !Type->isEnumeralType()) {
    std::optional<IntegralValueDomain> ValueDomain =
        integralValueDomain(S.Context, Type);
    if (!ValueDomain)
      return std::nullopt;

    auto AddPatternValue = [&](const CoveragePattern &P) {
      if (P.K != CoveragePattern::Ctor || P.C.K != CtorKey::Integer)
        return;
      if (!ValueDomain->contains(P.C.IntegralValue))
        return;
      bool Seen = llvm::any_of(Ctors, [&](const CtorKey &C) {
        return C.K == CtorKey::Integer && C.IntegralValue == P.C.IntegralValue;
      });
      if (!Seen)
        Ctors.push_back(CtorKey::integerCtor(P.C.IntegralValue));
    };
    AddPatternValue(Candidate);
    for (const PatternRow &Row : Matrix) {
      if (!Row.empty())
        AddPatternValue(Row.front());
    }

    SmallVector<llvm::APSInt, 4> Values;
    for (const CtorKey &C : Ctors)
      Values.push_back(C.IntegralValue);
    llvm::sort(Values, [](const llvm::APSInt &LHS, const llvm::APSInt &RHS) {
      return llvm::APSInt::compareValues(LHS, RHS) < 0;
    });
    if (std::optional<llvm::APSInt> Missing =
            firstMissingValueInRange(*ValueDomain, Values))
      Ctors.push_back(CtorKey::integerRestCtor(std::move(*Missing)));
    return Ctors;
  }

  if (Type->isEnumeralType()) {
    const EnumDecl *ED = Type->castAsEnumDecl()->getDefinition();
    if (!ED || !ED->isCompleteDefinition())
      return std::nullopt;
    std::optional<IntegralValueDomain> ValueDomain =
        integralValueDomain(S.Context, Type);
    if (!ValueDomain)
      return std::nullopt;

    auto AddEnumValue = [&](llvm::APSInt Value,
                            const EnumConstantDecl *Enumerator = nullptr) {
      Value = convertToIntegerLikeType(S.Context, std::move(Value), Type);
      auto Existing = llvm::find_if(Ctors, [&](const CtorKey &C) {
        return C.K == CtorKey::Enum && C.IntegralValue == Value;
      });
      if (Existing == Ctors.end())
        Ctors.push_back(CtorKey::enumCtor(std::move(Value), Enumerator));
      else if (!Existing->Enumerator)
        Existing->Enumerator = Enumerator;
    };

    for (const EnumConstantDecl *ECD : ED->enumerators()) {
      // Follow switch diagnostics for now: an unavailable enumerator cannot be
      // named, so it is not required coverage. Requiring a wildcard for such
      // values remains an open design question for hard exhaustiveness.
      if (ECD->getAvailability() == AR_Unavailable)
        continue;
      AddEnumValue(ECD->getInitVal(), ECD);
    }

    if (Domain == ConstructorDomain::RequiredAndResidual) {
      auto AddPatternValue = [&](const CoveragePattern &P) {
        if (P.K != CoveragePattern::Ctor || P.C.K != CtorKey::Enum)
          return;
        if (ValueDomain->contains(P.C.IntegralValue))
          AddEnumValue(P.C.IntegralValue, P.C.Enumerator);
      };
      AddPatternValue(Candidate);
      for (const PatternRow &Row : Matrix) {
        if (!Row.empty())
          AddPatternValue(Row.front());
      }

      SmallVector<llvm::APSInt, 4> Values;
      for (const CtorKey &C : Ctors) {
        if (C.K == CtorKey::Enum)
          Values.push_back(C.IntegralValue);
      }
      llvm::sort(Values, [](const llvm::APSInt &LHS, const llvm::APSInt &RHS) {
        return llvm::APSInt::compareValues(LHS, RHS) < 0;
      });

      // Unnamed enum values are useful to match but are not required coverage.
      if (firstMissingValueInRange(*ValueDomain, Values))
        Ctors.push_back(CtorKey::enumRestCtor());
    }
    return Ctors;
  }

  auto AddProduct = [&](const CoveragePattern &P) -> bool {
    if (P.K != CoveragePattern::Ctor || P.C.K != CtorKey::Product)
      return false;
    Ctors.push_back(P.C);
    return true;
  };

  if (AddProduct(Candidate))
    return Ctors;
  for (const PatternRow &Row : Matrix) {
    if (!Row.empty() && AddProduct(Row.front()))
      return Ctors;
  }

  auto AddAlternatives = [&](const CoveragePattern &P) -> bool {
    if (P.K != CoveragePattern::Ctor || P.C.K != CtorKey::Alternative)
      return false;
    for (unsigned I = 0; I < P.C.AlternativeTypes.size(); ++I)
      Ctors.push_back(CtorKey::alternativeCtor(
          P.C.AlternativeOwnerType, P.C.AlternativeIndexType, I,
          P.C.AlternativeTypes,
          P.C.ProjectableAlternatives, P.C.EmptyAlternatives,
          P.C.AlternativeValues, P.C.IsExhaustive,
          P.C.HasParameterizedIndexName));
    // A protocol can advertise an out-of-range state, such as a valueless
    // variant, without making that state required for exhaustiveness.
    if (Domain == ConstructorDomain::RequiredAndResidual && !P.C.IsExhaustive)
      Ctors.push_back(CtorKey::alternativeRestCtor(P.C.AlternativeOwnerType));
    return true;
  };

  if (AddAlternatives(Candidate))
    return Ctors;
  for (const PatternRow &Row : Matrix) {
    if (!Row.empty() && AddAlternatives(Row.front()))
      return Ctors;
  }

  std::optional<CtorKey> OpenPrototype;
  SmallVector<std::pair<QualType, bool>, 4> OpenTypes;
  bool HasOpenEmpty = false;
  auto AddOpenAlternative = [&](const CoveragePattern &P) {
    bool IsOpen =
        P.K == CoveragePattern::Ctor && (P.C.K == CtorKey::OpenAlternative ||
                                         P.C.K == CtorKey::OpenAlternativeRest ||
                                         P.C.K == CtorKey::OpenAlternativeEmpty);
    if (!IsOpen)
      return;
    if (!OpenPrototype)
      OpenPrototype = P.C;
    if (P.K == CoveragePattern::Ctor && P.C.K == CtorKey::OpenAlternative &&
        llvm::none_of(OpenTypes, [&](const auto &Entry) {
          return Entry.second == P.C.IsOpenAlternativeInitialization &&
                 S.Context.hasSameType(Entry.first, P.C.OpenAlternativeType);
        }))
      OpenTypes.emplace_back(P.C.OpenAlternativeType,
                             P.C.IsOpenAlternativeInitialization);
    HasOpenEmpty |= P.C.K == CtorKey::OpenAlternativeEmpty;
  };

  AddOpenAlternative(Candidate);
  for (const PatternRow &Row : Matrix)
    if (!Row.empty())
      AddOpenAlternative(Row.front());
  if (OpenPrototype) {
    for (auto [Type, IsInitialization] : OpenTypes)
      Ctors.push_back(CtorKey::openAlternativeCtor(
          OpenPrototype->AlternativeOwnerType, Type, IsInitialization));
    Ctors.push_back(
        CtorKey::openAlternativeRestCtor(OpenPrototype->AlternativeOwnerType));
    if (HasOpenEmpty)
      Ctors.push_back(CtorKey::openAlternativeEmptyCtor(
          OpenPrototype->AlternativeOwnerType));
    return Ctors;
  }

  return std::nullopt;
}

Usefulness isUseful(Sema &S, ArrayRef<PatternRow> Matrix, PatternRow Candidate,
                    TypeRow Types, ConstructorDomain Domain,
                    SmallVectorImpl<CtorKey> *Witness) {
  if (Candidate.empty())
    return Matrix.empty() ? Usefulness::Useful : Usefulness::NotUseful;
  if (Types.empty() || Types.front().isNull())
    return Usefulness::MaybeUseful;

  const CoveragePattern &Head = Candidate.front();
  if (Head.K == CoveragePattern::Opaque) {
    PatternRow WildCandidate = Candidate;
    WildCandidate.front() = CoveragePattern::wild(Head.Loc);
    Usefulness Remaining =
        isUseful(S, Matrix, std::move(WildCandidate), Types,
                 ConstructorDomain::RequiredAndResidual, nullptr);
    return Remaining == Usefulness::NotUseful ? Usefulness::NotUseful
                                              : Usefulness::MaybeUseful;
  }

  auto CheckConstructors = [&](ArrayRef<CtorKey> Ctors,
                               SmallVectorImpl<CtorKey> *CtorWitness) {
    bool AnyMaybeUseful = false;
    for (const CtorKey &C : Ctors) {
      SmallVector<PatternRow, 8> SpecializedMatrix;
      for (const PatternRow &Row : Matrix) {
        if (Row.empty())
          continue;
        PatternRow Specialized;
        TypeRow SpecializedTypes;
        if (!specializePattern(Row.front(), C, Specialized, SpecializedTypes))
          continue;
        Specialized.append(Row.begin() + 1, Row.end());
        SpecializedMatrix.push_back(std::move(Specialized));
      }

      PatternRow SpecializedCandidate;
      TypeRow SpecializedTypes;
      if (!specializePattern(Head, C, SpecializedCandidate, SpecializedTypes))
        continue;
      SpecializedCandidate.append(Candidate.begin() + 1, Candidate.end());
      SpecializedTypes.append(Types.begin() + 1, Types.end());

      SmallVector<CtorKey, 4> SubWitness;
      Usefulness Result;
      if (C.K == CtorKey::Alternative &&
          C.ProjectableAlternatives[C.AlternativeIndex] &&
          SpecializedMatrix.empty()) {
        assert(!SpecializedCandidate.empty() && !SpecializedTypes.empty());
        SpecializedCandidate.erase(SpecializedCandidate.begin());
        SpecializedTypes.erase(SpecializedTypes.begin());
        SmallVector<CtorKey, 4> RemainingWitness;
        Result = isUseful(S, SpecializedMatrix, std::move(SpecializedCandidate),
                          std::move(SpecializedTypes), Domain,
                          CtorWitness ? &RemainingWitness : nullptr);
        if (Result == Usefulness::Useful && CtorWitness) {
          SubWitness.push_back(CtorKey::wildcardCtor());
          SubWitness.append(RemainingWitness.begin(), RemainingWitness.end());
        }
      } else {
        Result = isUseful(S, SpecializedMatrix, std::move(SpecializedCandidate),
                          std::move(SpecializedTypes), Domain,
                          CtorWitness ? &SubWitness : nullptr);
      }
      if (Result == Usefulness::Useful) {
        if (CtorWitness) {
          CtorWitness->push_back(C);
          CtorWitness->append(SubWitness.begin(), SubWitness.end());
        }
        return Usefulness::Useful;
      }
      AnyMaybeUseful |= Result == Usefulness::MaybeUseful;
    }

    return AnyMaybeUseful ? Usefulness::MaybeUseful : Usefulness::NotUseful;
  };

  if (Head.K == CoveragePattern::Ctor) {
    CtorKey Ctor = Head.C;
    return CheckConstructors(ArrayRef(Ctor), Witness);
  }

  auto KnownCtors = constructorsForType(S, Types.front(), Matrix, Head, Domain);
  if (KnownCtors)
    return CheckConstructors(*KnownCtors, Witness);

  SmallVector<PatternRow, 8> DefaultMatrix;
  for (const PatternRow &Row : Matrix) {
    if (Row.empty() || Row.front().K != CoveragePattern::Wild)
      continue;
    PatternRow DefaultRow;
    DefaultRow.append(Row.begin() + 1, Row.end());
    DefaultMatrix.push_back(std::move(DefaultRow));
  }

  PatternRow DefaultCandidate;
  DefaultCandidate.append(Candidate.begin() + 1, Candidate.end());
  TypeRow DefaultTypes;
  DefaultTypes.append(Types.begin() + 1, Types.end());
  SmallVector<CtorKey, 4> SubWitness;
  Usefulness Result = isUseful(S, DefaultMatrix, std::move(DefaultCandidate),
                               std::move(DefaultTypes), Domain,
                               Witness ? &SubWitness : nullptr);
  if (Result == Usefulness::Useful && Witness) {
    Witness->push_back(CtorKey::wildcardCtor());
    Witness->append(SubWitness.begin(), SubWitness.end());
  }
  return Result;
}

std::string printCtor(const CtorKey &C) {
  switch (C.K) {
  case CtorKey::Wildcard:
    return "_";
  case CtorKey::Bool:
    return C.BoolValue ? "true" : "false";
  case CtorKey::Integer:
  case CtorKey::IntegerRest: {
    SmallString<32> Str;
    C.IntegralValue.toString(Str, 10);
    return std::string(Str);
  }
  case CtorKey::Enum: {
    if (C.Enumerator) {
      const auto *Enum = cast<EnumDecl>(C.Enumerator->getDeclContext());
      std::string Name;
      llvm::raw_string_ostream OS(Name);
      if (Enum->getParentFunctionOrMethod()) {
        // The scope of the function cannot be named.
        SmallVector<const TagDecl *, 4> Scopes;
        for (const DeclContext *DC = Enum; isa<TagDecl>(DC);
             DC = DC->getParent()) {
          const auto *Tag = cast<TagDecl>(DC);
          if (Tag->getIdentifier() && (Tag != Enum || Enum->isScoped()))
            Scopes.push_back(Tag);
        }
        for (const TagDecl *Tag : llvm::reverse(Scopes))
          OS << *Tag << "::";
        OS << *C.Enumerator;
      } else {
        PrintingPolicy Policy = Enum->getASTContext().getPrintingPolicy();
        Policy.SuppressUnwrittenScope = true;
        C.Enumerator->printQualifiedName(OS, Policy);
      }
      return Name;
    }
    SmallString<32> Str;
    C.IntegralValue.toString(Str, 10);
    return std::string(Str);
  }
  case CtorKey::EnumRest:
    return "_";
  case CtorKey::Product:
    return "_";
  case CtorKey::Alternative:
  case CtorKey::OpenAlternative:
    llvm_unreachable("alternative constructors are printed recursively");
  case CtorKey::AlternativeRest:
  case CtorKey::OpenAlternativeRest:
    return "_";
  case CtorKey::OpenAlternativeEmpty:
    return "{}";
  }
  llvm_unreachable("unhandled constructor kind");
}

std::string printTypePattern(ASTContext &Context, QualType Type) {
  Type = Type.getDesugaredType(Context);
  if (Type->hasUnnamedOrLocalType())
    return "_";
  return Type.getAsString(Context.getPrintingPolicy());
}

/// The public constant of a class such as std::strong_ordering that has the
/// value \p Value, or null.
const VarDecl *findConstantOfClass(ASTContext &Context, QualType Type,
                                   const APValue &Value) {
  const CXXRecordDecl *Record = Type->getAsCXXRecordDecl();
  if (!Record || !Record->hasDefinition() || !Value.hasValue())
    return nullptr;
  llvm::FoldingSetNodeID ID;
  Value.Profile(ID);
  for (const Decl *D : Record->getDefinition()->decls()) {
    const auto *Var = dyn_cast<VarDecl>(D);
    if (!Var || !Var->isStaticDataMember() || Var->getAccess() != AS_public ||
        !Context.hasSameUnqualifiedType(Var->getType(), Type))
      continue;
    const VarDecl *Definition = nullptr;
    if (!Var->getAnyInitializer(Definition) || !Definition->isConstexpr() ||
        Definition->getInit()->isValueDependent())
      continue;
    const APValue *Constant = Definition->evaluateValue();
    if (!Constant)
      continue;
    llvm::FoldingSetNodeID ConstantID;
    Constant->Profile(ConstantID);
    if (ID == ConstantID)
      return Var;
  }
  return nullptr;
}

std::string printExpressionPattern(ASTContext &Context, const Expr *E) {
  std::string Result;
  llvm::raw_string_ostream OS(Result);
  // The value of an alternative is what the traits reflect: a constant, or a
  // value that no expression in the program stands for.
  PrintingPolicy Policy = Context.getPrintingPolicy();
  Policy.SuppressUnwrittenScope = true;
  const ValueDecl *Named = nullptr;
  if (const auto *Reference = dyn_cast<DeclRefExpr>(E->IgnoreParenImpCasts()))
    Named = Reference->getDecl();
  if (const auto *Constant = dyn_cast<ConstantExpr>(E);
      Constant && isa<OpaqueValueExpr>(Constant->getSubExpr())) {
    APValue Value = Constant->getAPValueResult();
    if (Constant->isGLValue() && Value.isLValue() && Value.hasLValuePath() &&
        Value.getLValuePath().empty())
      Named = Value.getLValueBase().dyn_cast<const ValueDecl *>();
    // A reflection of a value has an object of its own.
    if (const auto *Object = dyn_cast_or_null<TemplateParamObjectDecl>(Named)) {
      Value = Object->getValue();
      Named = nullptr;
    }
    if (!Named)
      Named = findConstantOfClass(Context, E->getType(), Value);
    if (!Named) {
      Value.printPretty(OS, Policy, E->getType(), &Context);
      return Result;
    }
  }
  if (Named) {
    Named->printQualifiedName(OS, Policy);
    return Result;
  }
  E->printPretty(OS, nullptr, Context.getPrintingPolicy());
  return Result;
}

std::string printWitnessPattern(Sema &S, SourceLocation Loc,
                                ArrayRef<CtorKey> Witness, unsigned &Offset);

/// Print the state that \p C stands for so that it can be told from the others:
/// by its name, by its type if no other one has it, or by its index.
std::string printAlternativeWitness(Sema &S, SourceLocation Loc,
                                    const CtorKey &C,
                                    ArrayRef<CtorKey> Witness,
                                    unsigned &Offset) {
  ASTContext &Context = S.Context;
  unsigned Index = C.AlternativeIndex;
  if (C.EmptyAlternatives[Index])
    return "{}";
  if (Index < C.AlternativeValues.size() && C.AlternativeValues[Index])
    return printExpressionPattern(Context, C.AlternativeValues[Index]);

  bool IsProjectable = C.ProjectableAlternatives[Index];
  std::string Projected =
      IsProjectable ? printWitnessPattern(S, Loc, Witness, Offset) : "";
  QualType Type = C.AlternativeTypes[Index];
  // There is nothing in `void` that a pattern could match.
  std::string Suffix =
      IsProjectable && !Type->isVoidType() ? ": " + Projected : "";

  std::string ByIndex;
  if (C.HasParameterizedIndexName)
    ByIndex = "{ .index<" + llvm::utostr(Index) + ">" + Suffix + " }";
  if (const IdentifierInfo *Name = S.getAlternativeStateName(
          Loc, C.AlternativeOwnerType, C.AlternativeIndexType,
          C.AlternativeTypes.size(), Index))
    return "{ ." + Name->getName().str() + Suffix + " }";
  if (!IsProjectable)
    return ByIndex.empty() ? "_" : ByIndex;

  bool IsOnlyProjection = true;
  bool HasUniqueType = true;
  for (unsigned I = 0; I < C.AlternativeTypes.size(); ++I) {
    if (I == Index || !C.ProjectableAlternatives[I])
      continue;
    IsOnlyProjection = false;
    if (Context.hasSameUnqualifiedType(
            C.AlternativeTypes[I].getNonReferenceType(),
            Type.getNonReferenceType()))
      HasUniqueType = false;
  }

  std::string TypeName = printTypePattern(Context, Type);
  if (!ByIndex.empty() && (!HasUniqueType || TypeName == "_"))
    return ByIndex;
  if (Projected == "_")
    return "{ " + TypeName + " }";
  if (IsOnlyProjection || !HasUniqueType || TypeName == "_")
    return "{ " + Projected + " }";
  // The type before the colon is the one that the traits advertise.
  return "{ " +
         printTypePattern(Context,
                          Type.getNonReferenceType().getUnqualifiedType()) +
         ": " + Projected + " }";
}

std::string printWitnessPattern(Sema &S, SourceLocation Loc,
                                ArrayRef<CtorKey> Witness, unsigned &Offset) {
  ASTContext &Context = S.Context;
  if (Offset == Witness.size())
    return "_";

  const CtorKey &C = Witness[Offset++];
  if (C.K == CtorKey::Alternative)
    return printAlternativeWitness(S, Loc, C, Witness, Offset);
  if (C.K == CtorKey::OpenAlternative) {
    if (C.IsOpenAlternativeInitialization)
      return "{ " + printTypePattern(Context, C.OpenAlternativeType) + " _ }";
    if (Offset < Witness.size() && Witness[Offset].K == CtorKey::Wildcard) {
      ++Offset;
      return "{ " + printTypePattern(Context, C.OpenAlternativeType) + ": _ }";
    }
    return "{ " + printTypePattern(Context, C.OpenAlternativeType) + ": " +
           printWitnessPattern(S, Loc, Witness, Offset) + " }";
  }
  if (C.K == CtorKey::OpenAlternativeRest)
    return "_";
  if (C.K == CtorKey::OpenAlternativeEmpty)
    return "{}";
  if (C.K != CtorKey::Product)
    return printCtor(C);

  std::string Result = "[";
  for (unsigned I = 0; I < C.Arity; ++I) {
    if (I != 0)
      Result += ", ";
    Result += printWitnessPattern(S, Loc, Witness, Offset);
  }
  Result += "]";
  return Result;
}

std::string printWitness(Sema &S, SourceLocation Loc,
                         ArrayRef<CtorKey> Witness) {
  unsigned Offset = 0;
  return printWitnessPattern(S, Loc, Witness, Offset);
}

void collectOrPatterns(const MatchPattern *Pattern,
                       llvm::SmallDenseMap<const OrPattern *, unsigned> &Found) {
  if (const auto *Or = dyn_cast<OrPattern>(Pattern))
    Found.try_emplace(Or, Found.size());
  for (const MatchPattern *Child : Pattern->children())
    collectOrPatterns(Child, Found);
}

/// Sets the position of the or-patterns in \p Root. A case is checked once for
/// each alternative that a pattern such as `{T: _}` selects, with a copy of the
/// pattern: the or-patterns of the copies correspond by their order. (Their
/// locations do not tell: several can come from the same injected tokens.)
void numberOrPatterns(const MatchPattern *Root, CoveragePatterns &Patterns) {
  if (llvm::all_of(Patterns, [](const CoveragePattern &Pattern) {
        return Pattern.OrAlternatives.empty();
      }))
    return;
  llvm::SmallDenseMap<const OrPattern *, unsigned> Found;
  collectOrPatterns(Root, Found);
  for (CoveragePattern &Pattern : Patterns)
    for (CoveragePattern::OrAlternative &Alternative : Pattern.OrAlternatives) {
      auto Position = Found.find(Alternative.Pattern);
      assert(Position != Found.end() && "or-pattern of another case");
      Alternative.Position = Position->second;
    }
}

bool hasGuard(const MatchCaseInstantiation &Case) {
  return Case.Guard.hasGuard() || Case.IfLoc.isValid();
}

} // namespace

struct Sema::MatchUsefulnessContext::Impl {
  struct Candidate {
    unsigned CaseIndex;
    bool ContributesCoverage;
    CoveragePatterns Patterns;
  };

  TypeRow InitialTypes;
  SmallVector<PatternRow, 8> CoverageMatrix;
  SmallVector<Candidate, 16> Candidates;
  bool HasUnresolvedPattern = false;
  bool HasOpaquePattern = false;
  bool ToldWhereWritten = false;

  explicit Impl(QualType SubjectType) { InitialTypes.push_back(SubjectType); }

  Usefulness addCandidate(Sema &S, unsigned CaseIndex,
                          CoveragePatterns Patterns, bool ContributesCoverage,
                          bool ClassifyContinuation,
                          bool RecordOpaquePattern) {
    if (RecordOpaquePattern)
      HasOpaquePattern |= llvm::any_of(Patterns, containsOpaquePattern);
    bool AnyUseful = false;
    bool AnyMaybeUseful = false;
    for (const CoveragePattern &Pattern : Patterns) {
      PatternRow Row;
      Row.push_back(Pattern);
      if (ClassifyContinuation) {
        Usefulness Result =
            isUseful(S, CoverageMatrix, Row, InitialTypes,
                     ConstructorDomain::RequiredAndResidual, nullptr);
        AnyUseful |= Result == Usefulness::Useful;
        AnyMaybeUseful |= Result == Usefulness::MaybeUseful;
      }

      if (ContributesCoverage && Pattern.K != CoveragePattern::Opaque)
        CoverageMatrix.push_back(std::move(Row));
    }

    Candidates.push_back(
        {CaseIndex, ContributesCoverage, std::move(Patterns)});
    if (AnyUseful)
      return Usefulness::Useful;
    if (AnyMaybeUseful)
      return Usefulness::MaybeUseful;
    return Usefulness::NotUseful;
  }
};

Sema::MatchUsefulnessContext::MatchUsefulnessContext(QualType SubjectType)
    : State(std::make_unique<Impl>(SubjectType)) {}

Sema::MatchUsefulnessContext::~MatchUsefulnessContext() = default;

void Sema::MatchUsefulnessContext::setToldWhereWritten() {
  State->ToldWhereWritten = true;
}

/// Whether the pattern has an or-pattern whose alternative is not chosen yet: a
/// transformation that keeps its match for a later one (the body of a generic
/// lambda of a template, see TreeTransform::TransformMatchSelectExpr) leaves
/// every alternative of an or-pattern that declares something viable, and the
/// transformation that has the subject chooses the one that applies.
static bool hasUnchosenOrAlternative(
    const MatchPattern *Pattern,
    const MatchPatternInstantiation *Instantiation) {
  if (const auto *Or = dyn_cast<OrPattern>(Pattern)) {
    if (Sema::MatchAlternativeSelectionPlan::isRequired(Or)) {
      unsigned Viable = 0;
      for (unsigned I = 0, N = Or->alternatives().size(); I != N; ++I)
        Viable += Instantiation->isViableOrAlternative(Or, I);
      if (Viable > 1)
        return true;
    }
    // Nothing is chosen in an alternative that does not apply.
    for (auto [I, Alternative] : llvm::enumerate(Or->alternatives()))
      if (Instantiation->isViableOrAlternative(Or, I) &&
          hasUnchosenOrAlternative(Alternative, Instantiation))
        return true;
    return false;
  }
  return llvm::any_of(Pattern->children(), [&](const MatchPattern *Child) {
    return hasUnchosenOrAlternative(Child, Instantiation);
  });
}

/// The dependence of a checked pattern: that of the pattern as it is written,
/// except that the pack of an arity-inferred subpattern (`[auto&&... rest]`)
/// that the check expanded is replaced by the elements it was expanded to.
/// The pack is declared with a pack type, which depends on an instantiation as
/// long as it is not expanded; once the arity of the decomposition is known the
/// elements are ordinary declarations, and a pattern that has only them is
/// resolved (it covers what its elements cover, and the arms after it can be
/// redundant).
static ExprDependence
getResolvedPatternDependence(const MatchPattern *Pattern,
                             const MatchPatternInstantiation *Instantiation) {
  ExprDependence Written = Pattern->getDependence();
  if (!Instantiation || !(Written & (ExprDependence::Instantiation |
                                     ExprDependence::Error)))
    return Written;
  ExprDependence FromChildren = ExprDependence::None;
  ExprDependence FromResolvedChildren = ExprDependence::None;
  if (const auto *Decomposition = dyn_cast<DecompositionPattern>(Pattern)) {
    const MatchPatternInfo *Info = Instantiation->find(Decomposition);
    if (Info && Info->HasExpandedPatterns) {
      // The elements stand for the pack: the pack itself is not a child of the
      // pattern that was analyzed.
      for (const MatchPattern *Element : Info->ExpandedPatterns)
        FromResolvedChildren |=
            getResolvedPatternDependence(Element, Instantiation);
      return FromResolvedChildren;
    }
  }
  const auto *Or = dyn_cast<OrPattern>(Pattern);
  for (const auto &[Index, Child] : llvm::enumerate(Pattern->children())) {
    FromChildren |= Child->getDependence();
    // An alternative of an or-pattern that the check did not take is not
    // analyzed in this instantiation, so its pack is never expanded, and its
    // dependence does not tell anything about the arm: the arm covers what the
    // alternatives that apply cover. (An arm like
    // `[0, auto&&... r] or [auto&&... r, 2]` stands for one candidate for each
    // alternative; the pack of the other one stays as it was written.)
    if (Or && !Instantiation->isViableOrAlternative(Or, Index))
      continue;
    FromResolvedChildren |= getResolvedPatternDependence(Child, Instantiation);
  }
  // What the pattern adds to the dependence of its children (the arguments of
  // a type constraint, say) stays.
  return (Written & ~FromChildren) | FromResolvedChildren;
}

Sema::MatchPatternUsefulness Sema::UpdateMatchUsefulness(
    MatchUsefulnessContext &Context, MatchPattern *Pattern,
    const MatchPatternInstantiation *PatternInstantiation, unsigned CaseIndex,
    bool ContributesCoverage) {
  MatchUsefulnessContext::Impl &State = *Context.State;
  ExprDependence Dependence =
      getResolvedPatternDependence(Pattern, PatternInstantiation);
  State.HasUnresolvedPattern |= static_cast<bool>(
      Dependence & (ExprDependence::Instantiation | ExprDependence::Error));
  // A pattern that still depends on a substitution may not apply at all: it
  // covers nothing, and the arms after it are not redundant before then.
  if (Dependence & ExprDependence::Instantiation)
    ContributesCoverage = false;
  // The alternatives that apply to the subject are not known yet: the arm
  // covers nothing, and the arms after it are not redundant before then (a
  // pattern of another arity does not apply), like for a pattern that still
  // depends on a substitution.
  if (hasUnchosenOrAlternative(Pattern, PatternInstantiation)) {
    State.HasUnresolvedPattern = true;
    ContributesCoverage = false;
  }
  CoveragePatterns Patterns = makePatterns(*this, Pattern, PatternInstantiation,
                                           State.InitialTypes.front());
  numberOrPatterns(Pattern, Patterns);
  Usefulness Result = State.addCandidate(*this, CaseIndex, std::move(Patterns),
                                         ContributesCoverage,
                                         /*ClassifyContinuation=*/true,
                                         /*RecordOpaquePattern=*/true);
  if (Result == Usefulness::Useful)
    return MatchPatternUsefulness::Useful;
  if (Result == Usefulness::MaybeUseful)
    return MatchPatternUsefulness::MaybeUseful;
  return MatchPatternUsefulness::NotUseful;
}

Sema::MatchPatternUsefulness Sema::UpdateMatchCandidateDomainUsefulness(
    MatchUsefulnessContext &Context, MatchPattern *RootPattern,
    AlternativePattern *Candidate, const MatchPatternState &PatternState,
    unsigned CaseIndex, bool RecordNotUseful) {
  MatchUsefulnessContext::Impl &State = *Context.State;
  if (State.CoverageMatrix.empty())
    return MatchPatternUsefulness::Useful;

  bool InOrPattern = false;
  CoveragePattern Domain =
      makeCandidateDomainPattern(RootPattern, Candidate, PatternState,
                                 InOrPattern)
          .value_or(CoveragePattern::wild(RootPattern->getBeginLoc()));
  PatternRow Row;
  Row.push_back(Domain);
  Usefulness Result =
      isUseful(*this, State.CoverageMatrix, Row, State.InitialTypes,
               ConstructorDomain::RequiredAndResidual, nullptr);
  if (Result == Usefulness::Useful)
    return MatchPatternUsefulness::Useful;
  if (Result == Usefulness::MaybeUseful)
    return MatchPatternUsefulness::MaybeUseful;

  // Another alternative of the or-pattern can still be useful: the complete
  // pattern decides.
  if (RecordNotUseful && InOrPattern)
    return MatchPatternUsefulness::MaybeUseful;

  if (RecordNotUseful)
    State.addCandidate(*this, CaseIndex, CoveragePatterns{std::move(Domain)},
                       /*ContributesCoverage=*/false,
                       /*ClassifyContinuation=*/false,
                       /*RecordOpaquePattern=*/false);
  return MatchPatternUsefulness::NotUseful;
}

std::optional<Sema::MatchExhaustivenessResult>
Sema::FinalizeMatchUsefulness(MatchUsefulnessContext &UsefulnessContext,
                              Expr *Subject, ArrayRef<MatchCase> Cases) {
  MatchUsefulnessContext::Impl &State = *UsefulnessContext.State;
  if (!Subject || Subject->isTypeDependent() || State.HasUnresolvedPattern)
    return std::nullopt;

  std::optional<SFINAETrap> ToldWhereWritten;
  if (State.ToldWhereWritten)
    ToldWhereWritten.emplace(*this);

  QualType SubjectType = Subject->getType();
  SmallVector<PatternRow, 8> DefiniteMatrix;

  for (unsigned I = 0; I < State.Candidates.size();) {
    assert(State.Candidates[I].CaseIndex < Cases.size());
    unsigned CaseIndex = State.Candidates[I].CaseIndex;
    unsigned GroupEnd = I + 1;
    while (GroupEnd < State.Candidates.size() &&
           State.Candidates[GroupEnd].CaseIndex == CaseIndex)
      ++GroupEnd;

    bool AnyPattern = false;
    bool AnyUseful = false;
    bool AnyMaybeUseful = false;
    struct OrAlternativeUsefulness {
      unsigned Position;
      unsigned Index;
      SourceLocation Loc;
      bool Useful = false;
      bool MaybeUseful = false;
    };
    SmallVector<OrAlternativeUsefulness, 4> OrUsefulness;
    SmallVector<PatternRow, 8> IntraCaseMatrix(DefiniteMatrix.begin(),
                                               DefiniteMatrix.end());
    for (unsigned J = I; J < GroupEnd; ++J) {
      const MatchUsefulnessContext::Impl::Candidate &Candidate =
          State.Candidates[J];
      const CoveragePatterns &Patterns = Candidate.Patterns;
      AnyPattern |= !Patterns.empty();
      for (const CoveragePattern &Pattern : Patterns) {
        PatternRow Row;
        Row.push_back(Pattern);
        Usefulness Result =
            isUseful(*this, IntraCaseMatrix, Row, State.InitialTypes,
                     ConstructorDomain::RequiredAndResidual, nullptr);
        AnyUseful |= Result == Usefulness::Useful;
        AnyMaybeUseful |= Result == Usefulness::MaybeUseful;
        for (const CoveragePattern::OrAlternative &Alternative :
             Pattern.OrAlternatives) {
          // One of the copies of the case being useful is enough.
          auto Existing = llvm::find_if(OrUsefulness, [&](const auto &Use) {
            return Use.Index == Alternative.Index &&
                   Use.Position == Alternative.Position;
          });
          if (Existing == OrUsefulness.end()) {
            OrUsefulness.push_back(
                {Alternative.Position, Alternative.Index, Alternative.Loc});
            Existing = std::prev(OrUsefulness.end());
          }
          Existing->Useful |= Result == Usefulness::Useful;
          Existing->MaybeUseful |= Result == Usefulness::MaybeUseful;
        }
        if (Pattern.K != CoveragePattern::Opaque)
          IntraCaseMatrix.push_back(Row);
      }
      if (!Candidate.ContributesCoverage || Cases[CaseIndex].MaybeUseful)
        continue;
      for (const CoveragePattern &Pattern : Patterns) {
        if (Pattern.K == CoveragePattern::Opaque)
          continue;
        PatternRow Row;
        Row.push_back(Pattern);
        DefiniteMatrix.push_back(std::move(Row));
      }
    }
    bool GroupIsMaybeUseful = Cases[CaseIndex].MaybeUseful;
    if (!GroupIsMaybeUseful && !AnyPattern)
      Diag(Cases[CaseIndex].Pattern->getBeginLoc(),
           diag::err_match_case_impossible)
          << SubjectType;
    else if (!GroupIsMaybeUseful && !AnyUseful && !AnyMaybeUseful)
      Diag(Cases[CaseIndex].Pattern->getBeginLoc(),
           diag::err_match_case_redundant);
    else if (!GroupIsMaybeUseful)
      for (const OrAlternativeUsefulness &Alternative : OrUsefulness)
        if (!Alternative.Useful && !Alternative.MaybeUseful)
          Diag(Alternative.Loc, diag::err_or_pattern_alternative_redundant);
    I = GroupEnd;
  }

  PatternRow WildRow;
  WildRow.push_back(CoveragePattern::wild(Subject->getBeginLoc()));
  SmallVector<CtorKey, 4> Witness;
  Usefulness Exhaustive =
      isUseful(*this, State.CoverageMatrix, WildRow, State.InitialTypes,
               ConstructorDomain::Required, &Witness);
  if (Exhaustive == Usefulness::Useful) {
    std::string Missing =
        State.HasOpaquePattern
            ? "_"
            : printWitness(*this, Subject->getBeginLoc(), Witness);
    Diag(Subject->getBeginLoc(), diag::err_match_not_exhaustive)
        << true << Missing;
  }

  bool IsFullyCovered =
      isUseful(*this, State.CoverageMatrix, WildRow, State.InitialTypes,
               ConstructorDomain::RequiredAndResidual,
               nullptr) == Usefulness::NotUseful;
  return MatchExhaustivenessResult{Exhaustive == Usefulness::NotUseful,
                                   IsFullyCovered};
}

std::optional<Sema::MatchExhaustivenessResult>
Sema::CheckMatchExhaustiveness(Expr *Subject, ArrayRef<MatchCase> Cases,
                               ArrayRef<MatchCaseInstantiation> Instantiations) {
  if (!Subject || Subject->isTypeDependent() ||
      llvm::any_of(Instantiations, [&](const MatchCaseInstantiation &Case) {
        return static_cast<bool>(
            getResolvedPatternDependence(Case.Pattern,
                                         Case.PatternInstantiation) &
            (ExprDependence::Instantiation | ExprDependence::Error));
      }))
    return std::nullopt;
  // (The type that holds several subjects is not dependent if the one of a
  // subject is that an or-pattern declares: the match is made again then.)
  if (isMatchSubjectProductType(Subject->getType()) &&
      llvm::any_of(
          Subject->getType().getNonReferenceType()->getAsRecordDecl()->fields(),
          [](const FieldDecl *Field) {
            return Field->getType()->isDependentType();
          }))
    return std::nullopt;

  MatchUsefulnessContext Usefulness(Subject->getType());
  for (const MatchCaseInstantiation &Case : Instantiations) {
    CoveragePatterns Patterns = makePatterns(
        *this, Case.Pattern, Case.PatternInstantiation, Subject->getType());
    numberOrPatterns(Case.Pattern, Patterns);
    Usefulness.State->addCandidate(*this, Case.CaseIndex, std::move(Patterns),
                                   /*ContributesCoverage=*/!hasGuard(Case),
                                   /*ClassifyContinuation=*/false,
                                   /*RecordOpaquePattern=*/true);
  }
  return FinalizeMatchUsefulness(Usefulness, Subject, Cases);
}
