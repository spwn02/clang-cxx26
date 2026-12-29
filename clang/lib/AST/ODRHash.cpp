//===-- ODRHash.cpp - Hashing to diagnose ODR failures ----------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// This file implements the ODRHash class, which calculates a hash based
/// on AST nodes, which is stable across different runs.
///
//===----------------------------------------------------------------------===//

#include "clang/AST/ODRHash.h"

#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/Attr.h"
#include "clang/AST/DeclVisitor.h"
#include "clang/AST/NestedNameSpecifier.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/TypeVisitor.h"
#include "clang/Basic/LangOptions.h"
#include "clang/Basic/Module.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/SmallString.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/SaveAndRestore.h"
#include "llvm/Support/raw_ostream.h"

using namespace clang;

namespace {
/// Set while the return type of the call operator of a lambda-expression is
/// hashed with the code of the lambda (ODRHash::setHashLambdaBodies): a return
/// type that is deduced is hashed as the placeholder that is written. The
/// lambda in a function that is a template (or declared in one) has its return
/// type deduced when it is instantiated, the same lambda in a function that is
/// not has it deduced where it is written: it is the same text (the body, that
/// the type is deduced from, is hashed on its own).
thread_local bool HashDeducedTypeAsWritten = false;
} // namespace

void ODRHash::AddStmt(const Stmt *S) {
  assert(S && "Expecting non-null pointer.");
  // The code that is hashed is the first statement that is added.
  if (HashLambdaBodies && WrittenRange.isInvalid())
    WrittenRange = S->getSourceRange();
  S->ProcessODRHash(ID, *this);
}

void ODRHash::AddIdentifierInfo(const IdentifierInfo *II) {
  assert(II && "Expecting non-null pointer.");
  ID.AddString(II->getName());
}

void ODRHash::AddDeclarationNameInfo(DeclarationNameInfo NameInfo,
                                     bool TreatAsDecl) {
  if (TreatAsDecl)
    // Matches the NamedDecl check in AddDecl
    AddBoolean(true);

  AddDeclarationNameInfoImpl(NameInfo);

  if (TreatAsDecl)
    // Matches the ClassTemplateSpecializationDecl check in AddDecl
    AddBoolean(false);
}

void ODRHash::AddDeclarationNameInfoImpl(DeclarationNameInfo NameInfo) {
  DeclarationName Name = NameInfo.getName();
  // Index all DeclarationName and use index numbers to refer to them.
  auto Result = DeclNameMap.insert(std::make_pair(Name, DeclNameMap.size()));
  ID.AddInteger(Result.first->second);
  if (!Result.second) {
    // If found in map, the DeclarationName has previously been processed.
    return;
  }

  // First time processing each DeclarationName, also process its details.
  AddBoolean(Name.isEmpty());
  if (Name.isEmpty())
    return;

  auto Kind = Name.getNameKind();
  ID.AddInteger(Kind);
  switch (Kind) {
  case DeclarationName::Identifier:
    AddIdentifierInfo(Name.getAsIdentifierInfo());
    break;
  case DeclarationName::ObjCZeroArgSelector:
  case DeclarationName::ObjCOneArgSelector:
  case DeclarationName::ObjCMultiArgSelector: {
    Selector S = Name.getObjCSelector();
    AddBoolean(S.isNull());
    AddBoolean(S.isKeywordSelector());
    AddBoolean(S.isUnarySelector());
    unsigned NumArgs = S.getNumArgs();
    ID.AddInteger(NumArgs);
    // Compare all selector slots. For selectors with arguments it means all arg
    // slots. And if there are no arguments, compare the first-and-only slot.
    unsigned SlotsToCheck = NumArgs > 0 ? NumArgs : 1;
    for (unsigned i = 0; i < SlotsToCheck; ++i) {
      const IdentifierInfo *II = S.getIdentifierInfoForSlot(i);
      AddBoolean(II);
      if (II) {
        AddIdentifierInfo(II);
      }
    }
    break;
  }
  case DeclarationName::CXXConstructorName:
  case DeclarationName::CXXDestructorName:
  case DeclarationName::CXXConversionFunctionName:
    if (auto *TSI = NameInfo.getNamedTypeInfo())
      AddQualType(TSI->getType());
    else
      AddQualType(Name.getCXXNameType());
    break;
  case DeclarationName::CXXOperatorName:
    ID.AddInteger(Name.getCXXOverloadedOperator());
    break;
  case DeclarationName::CXXLiteralOperatorName:
    AddIdentifierInfo(Name.getCXXLiteralIdentifier());
    break;
  case DeclarationName::CXXUsingDirective:
    break;
  case DeclarationName::CXXDeductionGuideName: {
    auto *Template = Name.getCXXDeductionGuideTemplate();
    AddBoolean(Template);
    if (Template) {
      AddDecl(Template);
    }
  }
  }
}

void ODRHash::AddNestedNameSpecifier(NestedNameSpecifier NNS) {
  if (HashLambdaBodies)
    NNS = NNS.getCanonical();
  auto Kind = NNS.getKind();
  ID.AddInteger(llvm::to_underlying(Kind));
  switch (Kind) {
  case NestedNameSpecifier::Kind::Namespace: {
    auto [Namespace, Prefix] = NNS.getAsNamespaceAndPrefix();
    AddDecl(Namespace);
    AddNestedNameSpecifier(Prefix);
    break;
  }
  case NestedNameSpecifier::Kind::Type:
    AddType(NNS.getAsType());
    break;
  case NestedNameSpecifier::Kind::Splice:
  case NestedNameSpecifier::Kind::SpliceWithTemplate: {
    const SpliceSpecifier *Splice = NNS.getAsSplice();
    AddStmt(Splice->getOperand());
    AddBoolean(Splice->isSpecialization());
    if (Splice->isSpecialization()) {
      const ASTTemplateArgumentListInfo *Args = Splice->getTemplateArgs();
      ID.AddInteger(Args->getNumTemplateArgs());
      for (unsigned I = 0, N = Args->getNumTemplateArgs(); I != N; ++I)
        AddTemplateArgument(Args->getTemplateArgs()[I].getArgument());
    }
    break;
  }
  case NestedNameSpecifier::Kind::Null:
  case NestedNameSpecifier::Kind::Global:
  case NestedNameSpecifier::Kind::MicrosoftSuper:
    break;
  }
}

void ODRHash::AddDependentTemplateName(const DependentTemplateStorage &Name) {
  AddNestedNameSpecifier(Name.getQualifier());
  if (IdentifierOrOverloadedOperator IO = Name.getName();
      const IdentifierInfo *II = IO.getIdentifier())
    AddIdentifierInfo(II);
  else
    ID.AddInteger(IO.getOperator());
}

void ODRHash::AddTemplateName(TemplateName Name) {
  // The template that is named, not how it is named (see AddQualType).
  if (HashLambdaBodies)
    while (std::optional<TemplateName> Underlying =
               Name.desugar(/*IgnoreDeduced=*/true))
      Name = *Underlying;

  auto Kind = Name.getKind();
  ID.AddInteger(Kind);

  switch (Kind) {
  case TemplateName::Template:
    AddDecl(Name.getAsTemplateDecl());
    break;
  case TemplateName::QualifiedTemplate: {
    QualifiedTemplateName *QTN = Name.getAsQualifiedTemplateName();
    AddNestedNameSpecifier(QTN->getQualifier());
    AddBoolean(QTN->hasTemplateKeyword());
    AddTemplateName(QTN->getUnderlyingTemplate());
    break;
  }
  case TemplateName::DependentTemplate: {
    AddDependentTemplateName(*Name.getAsDependentTemplateName());
    break;
  }
  case TemplateName::PackIndexingTemplate: {
    PackIndexingTemplateStorage *PI = Name.getAsPackIndexingTemplate();
    AddTemplateName(PI->getPattern());
    AddStmt(PI->getIndexExpr());
    if (HashLambdaBodies) {
      ID.AddInteger(PI->getExpansions().size());
      for (TemplateName Expansion : PI->getExpansions())
        AddTemplateName(Expansion);
    }
    break;
  }
  // TODO: Support these cases.
  case TemplateName::OverloadedTemplate:
  case TemplateName::AssumedTemplate:
  case TemplateName::SubstTemplateTemplateParm:
  case TemplateName::SubstTemplateTemplateParmPack:
  case TemplateName::UsingTemplate:
    break;
  case TemplateName::DeducedTemplate:
    llvm_unreachable("Unexpected DeducedTemplate");
  }
}

void ODRHash::AddTemplateArgument(TemplateArgument TA) {
  llvm::SaveAndRestore<bool> InType(InCanonicalType,
                                    HashLambdaBodies || InCanonicalType);
  const auto Kind = TA.getKind();
  ID.AddInteger(Kind);

  switch (Kind) {
    case TemplateArgument::Null:
      llvm_unreachable("Expected valid TemplateArgument");
    case TemplateArgument::Type:
      AddQualType(TA.getAsType());
      break;
    case TemplateArgument::Declaration:
      if (HashLambdaBodies)
        AddQualType(TA.getParamTypeForDecl());
      AddDecl(TA.getAsDecl());
      break;
    case TemplateArgument::NullPtr:
      if (HashLambdaBodies)
        AddQualType(TA.getNullPtrType());
      ID.AddPointer(nullptr);
      break;
    case TemplateArgument::Integral: {
      // There are integrals (e.g.: _BitInt(128)) that cannot be represented as
      // any builtin integral type, so we use the hash of APSInt instead.
      if (HashLambdaBodies)
        AddQualType(TA.getIntegralType());
      TA.getAsIntegral().Profile(ID);
      break;
    }
    case TemplateArgument::StructuralValue:
      AddQualType(TA.getStructuralValueType());
      if (HashLambdaBodies)
        AddValueOfTemplateArgument(TA.getAsStructuralValue());
      else
        AddStructuralValue(TA.getAsStructuralValue());
      break;
    case TemplateArgument::Template:
    case TemplateArgument::TemplateExpansion:
      AddTemplateName(TA.getAsTemplateOrTemplatePattern());
      break;
    case TemplateArgument::Expression:
      AddStmt(TA.getAsExpr());
      break;
    case TemplateArgument::Pack:
      ID.AddInteger(TA.pack_size());
      for (auto SubTA : TA.pack_elements()) {
        AddTemplateArgument(SubTA);
      }
      break;
  }
}

void ODRHash::AddTemplateParameterList(const TemplateParameterList *TPL) {
  assert(TPL && "Expecting non-null pointer.");

  ID.AddInteger(TPL->size());
  for (auto *ND : TPL->asArray()) {
    AddSubDecl(ND);
  }
}

void ODRHash::clear() {
  DeclNameMap.clear();
  Bools.clear();
  ID.clear();
}

unsigned ODRHash::CalculateHash() {
  // Append the bools to the end of the data segment backwards.  This allows
  // for the bools data to be compressed 32 times smaller compared to using
  // ID.AddBoolean
  const unsigned unsigned_bits = sizeof(unsigned) * CHAR_BIT;
  const unsigned size = Bools.size();
  const unsigned remainder = size % unsigned_bits;
  const unsigned loops = size / unsigned_bits;
  auto I = Bools.rbegin();
  unsigned value = 0;
  for (unsigned i = 0; i < remainder; ++i) {
    value <<= 1;
    value |= *I;
    ++I;
  }
  ID.AddInteger(value);

  for (unsigned i = 0; i < loops; ++i) {
    value = 0;
    for (unsigned j = 0; j < unsigned_bits; ++j) {
      value <<= 1;
      value |= *I;
      ++I;
    }
    ID.AddInteger(value);
  }

  assert(I == Bools.rend());
  Bools.clear();
  return ID.computeStableHash();
}

namespace {
// Process a Decl pointer.  Add* methods call back into ODRHash while Visit*
// methods process the relevant parts of the Decl.
class ODRDeclVisitor : public ConstDeclVisitor<ODRDeclVisitor> {
  typedef ConstDeclVisitor<ODRDeclVisitor> Inherited;
  llvm::FoldingSetNodeID &ID;
  ODRHash &Hash;

public:
  ODRDeclVisitor(llvm::FoldingSetNodeID &ID, ODRHash &Hash)
      : ID(ID), Hash(Hash) {}

  void AddStmt(const Stmt *S) {
    Hash.AddBoolean(S);
    if (S) {
      Hash.AddStmt(S);
    }
  }

  void AddIdentifierInfo(const IdentifierInfo *II) {
    Hash.AddBoolean(II);
    if (II) {
      Hash.AddIdentifierInfo(II);
    }
  }

  void AddQualType(QualType T) {
    Hash.AddQualType(T);
  }

  void AddDecl(const Decl *D) {
    Hash.AddBoolean(D);
    if (D) {
      Hash.AddDecl(D);
    }
  }

  void AddTemplateArgument(TemplateArgument TA) {
    Hash.AddTemplateArgument(TA);
  }

  void Visit(const Decl *D) {
    ID.AddInteger(D->getKind());
    // The members of a class that a lambda-expression defines: what the
    // attributes of a member say is part of the code (see AddAttributes).
    if (Hash.hashesLambdaBodies())
      Hash.AddAttributes(D);
    Inherited::Visit(D);
  }

  // The hash of a function that is a member of a class that a lambda-expression
  // defines: its code is the code of the lambda-expressions in it as well (the
  // hash of a function is the one of its code with the lambda-expressions told
  // by their signature, which is what the ODR check of a function needs).
  unsigned getStructuralFunctionHash(const FunctionDecl *D) {
    ODRHash FunctionHash;
    FunctionHash.setHashLambdaBodies();
    FunctionHash.setWrittenRange(Hash.getWrittenRange());
    FunctionHash.AddFunctionDecl(D);
    FunctionHash.AddFunctionSpecifiers(D);
    return FunctionHash.CalculateHash();
  }

  void VisitNamedDecl(const NamedDecl *D) {
    if (const auto *FD = dyn_cast<FunctionDecl>(D))
      Hash.AddDeclarationNameInfo(FD->getNameInfo());
    else
      Hash.AddDeclarationName(D->getDeclName());
    Inherited::VisitNamedDecl(D);
  }

  void VisitValueDecl(const ValueDecl *D) {
    if (auto *DD = dyn_cast<DeclaratorDecl>(D); DD && DD->getTypeSourceInfo())
      AddQualType(DD->getTypeSourceInfo()->getType());

    Inherited::VisitValueDecl(D);
  }

  void VisitVarDecl(const VarDecl *D) {
    Hash.AddBoolean(D->isStaticLocal());
    Hash.AddBoolean(D->isConstexpr());
    const bool HasInit = D->hasInit();
    Hash.AddBoolean(HasInit);
    if (HasInit) {
      AddStmt(D->getInit());
    }
    Inherited::VisitVarDecl(D);
  }

  void VisitParmVarDecl(const ParmVarDecl *D) {
    // TODO: Handle default arguments.
    Inherited::VisitParmVarDecl(D);
  }

  void VisitAccessSpecDecl(const AccessSpecDecl *D) {
    ID.AddInteger(D->getAccess());
    Inherited::VisitAccessSpecDecl(D);
  }

  void VisitStaticAssertDecl(const StaticAssertDecl *D) {
    AddStmt(D->getAssertExpr());
    AddStmt(D->getMessage());

    Inherited::VisitStaticAssertDecl(D);
  }

  void VisitFieldDecl(const FieldDecl *D) {
    const bool IsBitfield = D->isBitField();
    Hash.AddBoolean(IsBitfield);

    if (IsBitfield) {
      AddStmt(D->getBitWidth());
    }

    Hash.AddBoolean(D->isMutable());
    AddStmt(D->getInClassInitializer());

    Inherited::VisitFieldDecl(D);
  }

  void VisitObjCIvarDecl(const ObjCIvarDecl *D) {
    ID.AddInteger(D->getCanonicalAccessControl());
    Inherited::VisitObjCIvarDecl(D);
  }

  void VisitObjCPropertyDecl(const ObjCPropertyDecl *D) {
    ID.AddInteger(D->getPropertyAttributes());
    ID.AddInteger(D->getPropertyImplementation());
    AddQualType(D->getTypeSourceInfo()->getType());
    AddDecl(D);

    Inherited::VisitObjCPropertyDecl(D);
  }

  void VisitFunctionDecl(const FunctionDecl *D) {
    // Handled by the ODRHash for FunctionDecl
    ID.AddInteger(Hash.hashesLambdaBodies() ? getStructuralFunctionHash(D)
                                            : D->getODRHash());

    Inherited::VisitFunctionDecl(D);
  }

  void VisitCXXMethodDecl(const CXXMethodDecl *D) {
    // Handled by the ODRHash for FunctionDecl

    Inherited::VisitCXXMethodDecl(D);
  }

  // A using-declaration of a member of a class that a lambda-expression
  // defines: what it names ('using A::f;' is not 'using B::f;').
  void VisitUsingDecl(const UsingDecl *D) {
    Hash.AddNestedNameSpecifier(D->getQualifier());
    Hash.AddDeclarationNameInfo(D->getNameInfo());
    Hash.AddBoolean(D->hasTypename());
    Inherited::VisitUsingDecl(D);
  }

  void VisitUsingEnumDecl(const UsingEnumDecl *D) {
    Hash.AddDecl(D->getEnumDecl());
    Inherited::VisitUsingEnumDecl(D);
  }

  void VisitObjCMethodDecl(const ObjCMethodDecl *Method) {
    ID.AddInteger(Method->getDeclKind());
    Hash.AddBoolean(Method->isInstanceMethod()); // false if class method
    Hash.AddBoolean(Method->isVariadic());
    Hash.AddBoolean(Method->isSynthesizedAccessorStub());
    Hash.AddBoolean(Method->isDefined());
    Hash.AddBoolean(Method->isDirectMethod());
    Hash.AddBoolean(Method->isThisDeclarationADesignatedInitializer());
    Hash.AddBoolean(Method->hasSkippedBody());

    ID.AddInteger(llvm::to_underlying(Method->getImplementationControl()));
    ID.AddInteger(Method->getMethodFamily());
    ImplicitParamDecl *Cmd = Method->getCmdDecl();
    Hash.AddBoolean(Cmd);
    if (Cmd)
      ID.AddInteger(llvm::to_underlying(Cmd->getParameterKind()));

    ImplicitParamDecl *Self = Method->getSelfDecl();
    Hash.AddBoolean(Self);
    if (Self)
      ID.AddInteger(llvm::to_underlying(Self->getParameterKind()));

    AddDecl(Method);

    if (Method->getReturnTypeSourceInfo())
      AddQualType(Method->getReturnTypeSourceInfo()->getType());

    ID.AddInteger(Method->param_size());
    for (auto Param : Method->parameters())
      Hash.AddSubDecl(Param);

    if (Method->hasBody()) {
      const bool IsDefinition = Method->isThisDeclarationADefinition();
      Hash.AddBoolean(IsDefinition);
      if (IsDefinition) {
        Stmt *Body = Method->getBody();
        Hash.AddBoolean(Body);
        if (Body)
          AddStmt(Body);

        // Filter out sub-Decls which will not be processed in order to get an
        // accurate count of Decl's.
        llvm::SmallVector<const Decl *, 16> Decls;
        for (Decl *SubDecl : Method->decls())
          if (ODRHash::isSubDeclToBeProcessed(SubDecl, Method))
            Decls.push_back(SubDecl);

        ID.AddInteger(Decls.size());
        for (auto SubDecl : Decls)
          Hash.AddSubDecl(SubDecl);
      }
    } else {
      Hash.AddBoolean(false);
    }

    Inherited::VisitObjCMethodDecl(Method);
  }

  void VisitTypedefNameDecl(const TypedefNameDecl *D) {
    AddQualType(D->getUnderlyingType());

    Inherited::VisitTypedefNameDecl(D);
  }

  void VisitTypedefDecl(const TypedefDecl *D) {
    Inherited::VisitTypedefDecl(D);
  }

  void VisitTypeAliasDecl(const TypeAliasDecl *D) {
    Inherited::VisitTypeAliasDecl(D);
  }

  void VisitFriendDecl(const FriendDecl *D) {
    TypeSourceInfo *TSI = D->getFriendType();
    Hash.AddBoolean(TSI);
    if (TSI) {
      AddQualType(TSI->getType());
    } else {
      AddDecl(D->getFriendDecl());
    }
    Hash.AddBoolean(D->isPackExpansion());
  }

  void VisitTemplateTypeParmDecl(const TemplateTypeParmDecl *D) {
    // Only care about default arguments as part of the definition.
    const bool hasDefaultArgument =
        D->hasDefaultArgument() && !D->defaultArgumentWasInherited();
    Hash.AddBoolean(hasDefaultArgument);
    if (hasDefaultArgument) {
      AddTemplateArgument(D->getDefaultArgument().getArgument());
    }
    Hash.AddBoolean(D->isParameterPack());

    const TypeConstraint *TC = D->getTypeConstraint();
    Hash.AddBoolean(TC != nullptr);
    if (TC)
      AddStmt(TC->getImmediatelyDeclaredConstraint());

    Inherited::VisitTemplateTypeParmDecl(D);
  }

  void VisitNonTypeTemplateParmDecl(const NonTypeTemplateParmDecl *D) {
    // Only care about default arguments as part of the definition.
    const bool hasDefaultArgument =
        D->hasDefaultArgument() && !D->defaultArgumentWasInherited();
    Hash.AddBoolean(hasDefaultArgument);
    if (hasDefaultArgument) {
      AddTemplateArgument(D->getDefaultArgument().getArgument());
    }
    Hash.AddBoolean(D->isParameterPack());

    Inherited::VisitNonTypeTemplateParmDecl(D);
  }

  void VisitTemplateTemplateParmDecl(const TemplateTemplateParmDecl *D) {
    // Only care about default arguments as part of the definition.
    const bool hasDefaultArgument =
        D->hasDefaultArgument() && !D->defaultArgumentWasInherited();
    Hash.AddBoolean(hasDefaultArgument);
    if (hasDefaultArgument) {
      AddTemplateArgument(D->getDefaultArgument().getArgument());
    }
    Hash.AddBoolean(D->isParameterPack());

    Inherited::VisitTemplateTemplateParmDecl(D);
  }

  void VisitTemplateDecl(const TemplateDecl *D) {
    Hash.AddTemplateParameterList(D->getTemplateParameters());

    Inherited::VisitTemplateDecl(D);
  }

  void VisitRedeclarableTemplateDecl(const RedeclarableTemplateDecl *D) {
    Hash.AddBoolean(D->isMemberSpecialization());
    Inherited::VisitRedeclarableTemplateDecl(D);
  }

  void VisitFunctionTemplateDecl(const FunctionTemplateDecl *D) {
    AddDecl(D->getTemplatedDecl());
    ID.AddInteger(Hash.hashesLambdaBodies()
                      ? getStructuralFunctionHash(D->getTemplatedDecl())
                      : D->getTemplatedDecl()->getODRHash());
    Inherited::VisitFunctionTemplateDecl(D);
  }

  void VisitEnumConstantDecl(const EnumConstantDecl *D) {
    AddStmt(D->getInitExpr());
    Inherited::VisitEnumConstantDecl(D);
  }
};
} // namespace

// Only allow a small portion of Decl's to be processed.  Remove this once
// all Decl's can be handled.
bool ODRHash::isSubDeclToBeProcessed(const Decl *D, const DeclContext *Parent) {
  if (D->isImplicit()) return false;
  if (D->getDeclContext() != Parent) return false;

  switch (D->getKind()) {
    default:
      return false;
    case Decl::AccessSpec:
    case Decl::CXXConstructor:
    case Decl::CXXDestructor:
    case Decl::CXXMethod:
    case Decl::EnumConstant: // Only found in EnumDecl's.
    case Decl::Field:
    case Decl::Friend:
    case Decl::FunctionTemplate:
    case Decl::StaticAssert:
    case Decl::TypeAlias:
    case Decl::Typedef:
    case Decl::Var:
    case Decl::ObjCMethod:
    case Decl::ObjCIvar:
    case Decl::ObjCProperty:
      return true;
  }
}

void ODRHash::AddSubDecl(const Decl *D) {
  assert(D && "Expecting non-null pointer.");

  ODRDeclVisitor(ID, *this).Visit(D);
}

void ODRHash::AddCXXRecordDecl(const CXXRecordDecl *Record) {
  assert(Record && Record->hasDefinition() &&
         "Expected non-null record to be a definition.");

  // (A class that the code declares is hashed wherever the code is.)
  const DeclContext *DC = HashLambdaBodies ? nullptr : Record;
  while (DC) {
    if (isa<ClassTemplateSpecializationDecl>(DC)) {
      return;
    }
    DC = DC->getParent();
  }

  AddDecl(Record);

  // A class that a lambda-expression defines is a struct, a class or a union
  // (the access of its members is told by the access specifiers only when the
  // default is changed), with the attributes it is written with.
  if (HashLambdaBodies) {
    ID.AddInteger(llvm::to_underlying(Record->getTagKind()));
    AddAttributes(Record);
  }

  // Filter out sub-Decls which will not be processed in order to get an
  // accurate count of Decl's.
  llvm::SmallVector<const Decl *, 16> Decls;
  for (Decl *SubDecl : Record->decls()) {
    if (isSubDeclToBeProcessed(SubDecl, Record)) {
      Decls.push_back(SubDecl);
      if (auto *Function = dyn_cast<FunctionDecl>(SubDecl);
          Function && !HashLambdaBodies) {
        // Compute/Preload ODRHash into FunctionDecl.
        Function->getODRHash();
      }
    }
  }

  ID.AddInteger(Decls.size());
  for (auto SubDecl : Decls) {
    AddSubDecl(SubDecl);
  }

  // What the members of a class that a lambda-expression defines are, that the
  // hash of a class does not take (it is the one that the ODR check of a class
  // needs, whose members are the ones above): the conversion functions, the
  // classes and the enumerations that it defines (each with its members), and
  // the using-declarations.
  if (HashLambdaBodies) {
    llvm::SmallVector<const Decl *, 4> Others;
    for (const Decl *SubDecl : Record->decls()) {
      if (SubDecl->isImplicit() || SubDecl->getDeclContext() != Record)
        continue;
      if (isa<CXXConversionDecl, UsingDecl, UsingEnumDecl,
              UnresolvedUsingValueDecl, UnresolvedUsingTypenameDecl>(SubDecl) ||
          (isa<CXXRecordDecl>(SubDecl) &&
           cast<CXXRecordDecl>(SubDecl)->isThisDeclarationADefinition()) ||
          (isa<EnumDecl>(SubDecl) &&
           cast<EnumDecl>(SubDecl)->isCompleteDefinition()))
        Others.push_back(SubDecl);
    }
    ID.AddInteger(Others.size());
    for (const Decl *SubDecl : Others) {
      ID.AddInteger(SubDecl->getKind());
      if (const auto *Nested = dyn_cast<CXXRecordDecl>(SubDecl))
        AddCXXRecordDecl(Nested);
      else if (const auto *Enum = dyn_cast<EnumDecl>(SubDecl))
        AddEnumDecl(Enum);
      else
        AddSubDecl(SubDecl);
    }
  }

  const ClassTemplateDecl *TD = Record->getDescribedClassTemplate();
  AddBoolean(TD);
  if (TD) {
    AddTemplateParameterList(TD->getTemplateParameters());
  }

  ID.AddInteger(Record->getNumBases());
  auto Bases = Record->bases();
  for (const auto &Base : Bases) {
    AddQualType(Base.getTypeSourceInfo()->getType());
    ID.AddInteger(Base.isVirtual());
    ID.AddInteger(Base.getAccessSpecifierAsWritten());
  }
}

void ODRHash::AddRecordDecl(const RecordDecl *Record) {
  assert(!isa<CXXRecordDecl>(Record) &&
         "For CXXRecordDecl should call AddCXXRecordDecl.");
  AddDecl(Record);

  // Filter out sub-Decls which will not be processed in order to get an
  // accurate count of Decl's.
  llvm::SmallVector<const Decl *, 16> Decls;
  for (Decl *SubDecl : Record->decls()) {
    if (isSubDeclToBeProcessed(SubDecl, Record))
      Decls.push_back(SubDecl);
  }

  ID.AddInteger(Decls.size());
  for (const Decl *SubDecl : Decls)
    AddSubDecl(SubDecl);
}

void ODRHash::AddObjCInterfaceDecl(const ObjCInterfaceDecl *IF) {
  AddDecl(IF);

  auto *SuperClass = IF->getSuperClass();
  AddBoolean(SuperClass);
  if (SuperClass)
    ID.AddInteger(SuperClass->getODRHash());

  // Hash referenced protocols.
  ID.AddInteger(IF->getReferencedProtocols().size());
  for (const ObjCProtocolDecl *RefP : IF->protocols()) {
    // Hash the name only as a referenced protocol can be a forward declaration.
    AddDeclarationName(RefP->getDeclName());
  }

  // Filter out sub-Decls which will not be processed in order to get an
  // accurate count of Decl's.
  llvm::SmallVector<const Decl *, 16> Decls;
  for (Decl *SubDecl : IF->decls())
    if (isSubDeclToBeProcessed(SubDecl, IF))
      Decls.push_back(SubDecl);

  ID.AddInteger(Decls.size());
  for (auto *SubDecl : Decls)
    AddSubDecl(SubDecl);
}

void ODRHash::AddFunctionDecl(const FunctionDecl *Function,
                              bool SkipBody) {
  assert(Function && "Expecting non-null pointer.");

  // Skip functions that are specializations or in specialization context.
  // (Not a function that the code declares, wherever the code is.)
  const DeclContext *DC = HashLambdaBodies ? nullptr : Function;
  while (DC) {
    if (isa<ClassTemplateSpecializationDecl>(DC)) return;
    if (auto *F = dyn_cast<FunctionDecl>(DC)) {
      if (F->isFunctionTemplateSpecialization()) {
        if (!isa<CXXMethodDecl>(DC)) return;
        if (DC->getLexicalParent()->isFileContext()) return;
        // Skip class scope explicit function template specializations,
        // as they have not yet been instantiated.
        if (F->getDependentSpecializationInfo())
          return;
        // Inline method specializations are the only supported
        // specialization for now.
      }
    }
    DC = DC->getParent();
  }

  ID.AddInteger(Function->getDeclKind());

  const auto *SpecializationArgs = Function->getTemplateSpecializationArgs();
  AddBoolean(SpecializationArgs);
  if (SpecializationArgs) {
    ID.AddInteger(SpecializationArgs->size());
    for (const TemplateArgument &TA : SpecializationArgs->asArray()) {
      AddTemplateArgument(TA);
    }
  }

  if (const auto *Method = dyn_cast<CXXMethodDecl>(Function)) {
    AddBoolean(Method->isConst());
    AddBoolean(Method->isVolatile());
  }

  ID.AddInteger(Function->getStorageClass());
  AddBoolean(Function->isInlineSpecified());
  AddBoolean(Function->isVirtualAsWritten());
  AddBoolean(Function->isPureVirtual());
  AddBoolean(Function->isDeletedAsWritten());
  AddBoolean(Function->isExplicitlyDefaulted());

  StringLiteral *DeletedMessage = Function->getDeletedMessage();
  AddBoolean(DeletedMessage);

  if (DeletedMessage)
    ID.AddString(DeletedMessage->getBytes());

  AddDecl(Function);

  {
    llvm::SaveAndRestore<bool> AsWritten(HashDeducedTypeAsWritten,
                                         HashLambdaBodies);
    AddQualType(Function->getReturnType());
  }

  ID.AddInteger(Function->param_size());
  for (auto *Param : Function->parameters())
    AddSubDecl(Param);

  if (SkipBody) {
    AddBoolean(false);
    return;
  }

  const bool HasBody = Function->isThisDeclarationADefinition() &&
                       !Function->isDefaulted() && !Function->isDeleted() &&
                       !Function->isLateTemplateParsed();
  AddBoolean(HasBody);
  if (!HasBody) {
    return;
  }

  auto *Body = Function->getBody();
  AddBoolean(Body);
  if (Body)
    AddStmt(Body);

  // The code of a constructor is what initializes the bases and the members
  // as well: two classes that a predicate declares are the same class only if
  // they have the same initializers.
  if (const auto *Constructor = dyn_cast<CXXConstructorDecl>(Function);
      Constructor && HashLambdaBodies) {
    SmallVector<const CXXCtorInitializer *, 4> Written;
    for (const CXXCtorInitializer *Initializer : Constructor->inits())
      if (Initializer->isWritten())
        Written.push_back(Initializer);
    llvm::sort(Written, [](const CXXCtorInitializer *LHS,
                           const CXXCtorInitializer *RHS) {
      return LHS->getSourceOrder() < RHS->getSourceOrder();
    });
    ID.AddInteger(Written.size());
    for (const CXXCtorInitializer *Initializer : Written) {
      AddBoolean(Initializer->isAnyMemberInitializer());
      if (Initializer->isAnyMemberInitializer())
        AddDecl(Initializer->getAnyMember());
      else
        AddQualType(Initializer->getTypeSourceInfo()->getType());
      AddBoolean(Initializer->isPackExpansion());
      AddBoolean(Initializer->getInit());
      if (Initializer->getInit())
        AddStmt(Initializer->getInit());
    }
  }

  // Filter out sub-Decls which will not be processed in order to get an
  // accurate count of Decl's.
  llvm::SmallVector<const Decl *, 16> Decls;
  for (Decl *SubDecl : Function->decls()) {
    if (isSubDeclToBeProcessed(SubDecl, Function)) {
      Decls.push_back(SubDecl);
    }
  }

  ID.AddInteger(Decls.size());
  for (auto SubDecl : Decls) {
    AddSubDecl(SubDecl);
  }
}

void ODRHash::ProfileAttributes(
    llvm::FoldingSetNodeID &ID, ArrayRef<const Attr *> Attrs,
    const SourceManager *SM, SourceRange WrittenRange, bool IncludeImplicit,
    llvm::function_ref<void(const Stmt *)> VisitStmt,
    llvm::function_ref<void(QualType)> VisitType) {
  // The implicit attributes are what the language or the build adds (a
  // calling convention, the CUDA target, a pragma), the same code can have
  // them in one translation unit and not in another.
  SmallVector<const Attr *, 4> Written;
  for (const Attr *A : Attrs) {
    if ((A->isImplicit() && !IncludeImplicit) || A->isInherited())
      continue;
    // A pragma applies the attribute to the declaration (the text of the
    // pragma is not in the code that is hashed): it is not part of the code.
    if (SM && WrittenRange.isValid() && A->getLocation().isValid() &&
        !SM->isPointWithin(A->getLocation(), WrittenRange.getBegin(),
                           WrittenRange.getEnd()))
      continue;
    Written.push_back(A);
  }
  // As many words as the attributes of a declaration that has none are.
  ID.AddInteger(static_cast<unsigned>(Written.size()));
  if (Written.empty())
    return;

  struct ArgumentFinder : RecursiveASTVisitor<ArgumentFinder> {
    SmallVector<const Stmt *, 2> Stmts;
    SmallVector<QualType, 2> Types;
    bool TraverseStmt(Stmt *S, DataRecursionQueue * = nullptr) {
      if (S)
        Stmts.push_back(S);
      return true;
    }
    bool TraverseTypeLoc(TypeLoc TL, bool = true) {
      Types.push_back(TL.getType());
      return true;
    }
  };

  // Any other argument is told by the text of the attribute, which has no
  // pointer in it.
  LangOptions LangOpts;
  LangOpts.CPlusPlus = true;
  LangOpts.CPlusPlus11 = true;
  PrintingPolicy Policy(LangOpts);
  for (const Attr *A : Written) {
    ID.AddInteger(A->getKind());
    ArgumentFinder Arguments;
    Arguments.TraverseAttr(const_cast<Attr *>(A));
    ID.AddInteger(Arguments.Stmts.size());
    ID.AddInteger(Arguments.Types.size());
    for (const Stmt *Argument : Arguments.Stmts)
      VisitStmt(Argument);
    for (QualType Argument : Arguments.Types)
      VisitType(Argument);
    if (const auto *Hint = dyn_cast<LoopHintAttr>(A)) {
      ID.AddInteger(Hint->getOption());
      ID.AddInteger(Hint->getState());
    } else if (const auto *Annotate = dyn_cast<AnnotateAttr>(A)) {
      ID.AddString(Annotate->getAnnotation());
    }
    if (!Arguments.Stmts.empty() || !Arguments.Types.empty())
      continue;
    SmallString<64> Text;
    llvm::raw_svector_ostream OS(Text);
    A->printPretty(OS, Policy);
    ID.AddString(Text);
  }
}

void ODRHash::AddAttributes(const Decl *D) {
  if (!D->hasAttrs()) {
    ID.AddInteger(0);
    return;
  }
  ProfileAttributes(
      ID, ArrayRef<const Attr *>(D->getAttrs().begin(), D->getAttrs().end()),
      &D->getASTContext().getSourceManager(), WrittenRange,
      /*IncludeImplicit=*/false, [&](const Stmt *S) { AddStmt(S); },
      [&](QualType T) { AddQualType(T); });
}

/// The constexpr specifier of a function as it is written. The call operator
/// of a lambda-expression is made constexpr when it can be, where the closure
/// type is not dependent, and the same text has none until it is instantiated
/// in a function that is a template: the keyword is what is told apart. A
/// lambda that does not capture has it written when the function that is
/// declared for it to convert to a pointer to function (the invoker) is
/// constexpr: it is declared with the closure type, before the call operator
/// is found to be constexpr, and is only for one that is written so. One that
/// captures has no invoker, and its keyword cannot be told from what is
/// inferred (the same text is the same, as it has been).
static ConstexprSpecKind getWrittenConstexprKind(const FunctionDecl *Function) {
  ConstexprSpecKind Kind = Function->getConstexprKind();
  const auto *Method = dyn_cast<CXXMethodDecl>(Function);
  if (Kind != ConstexprSpecKind::Constexpr || !Method ||
      !isLambdaCallOperator(Method) ||
      Method->getParent()->isDependentContext())
    return Kind;
  const CXXMethodDecl *Invoker = Method->getParent()->getLambdaStaticInvoker();
  return Invoker && Invoker->isConstexpr() ? ConstexprSpecKind::Constexpr
                                           : ConstexprSpecKind::Unspecified;
}

void ODRHash::AddFunctionSpecifiers(const FunctionDecl *Function) {
  AddBoolean(Function->isVariadic());
  // What the exception specification and the constexpr-ness of a destructor or
  // of a defaulted function are is worked out when it is needed (the same
  // function has one in a translation unit that uses it and another in one
  // that does not): it is not part of the code.
  const bool WorkedOut =
      isa<CXXDestructorDecl>(Function) || Function->isDefaulted();
  AddBoolean(WorkedOut);
  if (!WorkedOut) {
    ID.AddInteger(llvm::to_underlying(getWrittenConstexprKind(Function)));
    if (const auto *FPT = Function->getType()->getAs<FunctionProtoType>()) {
      ID.AddInteger(FPT->getExceptionSpecType());
      if (const Expr *Noexcept = FPT->getNoexceptExpr())
        AddStmt(Noexcept);
    }
  } else if (Function->getExceptionSpecSourceRange().isValid()) {
    // The exception specification that is written is part of the code ('~L()
    // noexcept(false)' is not '~L()'): the one that is not is what the
    // declaration has once it is worked out.
    if (const auto *FPT = Function->getType()->getAs<FunctionProtoType>()) {
      ID.AddInteger(FPT->getExceptionSpecType());
      if (const Expr *Noexcept = FPT->getNoexceptExpr())
        AddStmt(Noexcept);
    }
  }
  if (const auto *FPT = Function->getType()->getAs<FunctionProtoType>())
    ID.AddInteger(FPT->getRefQualifier());
  // Whether a constructor or a conversion function is explicit is not in its
  // type: 'explicit L(int)' and 'explicit(false) L(int)' are told, while
  // 'explicit' and 'explicit(true)' are the same.
  const ExplicitSpecifier Explicit = ExplicitSpecifier::getFromDecl(Function);
  ID.AddInteger(llvm::to_underlying(Explicit.getKind()));
  if (Explicit.getKind() == ExplicitSpecKind::Unresolved)
    AddStmt(Explicit.getExpr());
  AddAttributes(Function);
}

void ODRHash::AddEnumDecl(const EnumDecl *Enum) {
  assert(Enum);
  AddDeclarationName(Enum->getDeclName());

  AddBoolean(Enum->isScoped());
  if (Enum->isScoped())
    AddBoolean(Enum->isScopedUsingClassTag());

  if (Enum->getIntegerTypeSourceInfo())
    AddQualType(Enum->getIntegerType().getCanonicalType());

  if (HashLambdaBodies)
    AddAttributes(Enum);

  // Filter out sub-Decls which will not be processed in order to get an
  // accurate count of Decl's.
  llvm::SmallVector<const Decl *, 16> Decls;
  for (Decl *SubDecl : Enum->decls()) {
    if (isSubDeclToBeProcessed(SubDecl, Enum)) {
      assert(isa<EnumConstantDecl>(SubDecl) && "Unexpected Decl");
      Decls.push_back(SubDecl);
    }
  }

  ID.AddInteger(Decls.size());
  for (auto SubDecl : Decls) {
    AddSubDecl(SubDecl);
  }

}

void ODRHash::AddObjCProtocolDecl(const ObjCProtocolDecl *P) {
  AddDecl(P);

  // Hash referenced protocols.
  ID.AddInteger(P->getReferencedProtocols().size());
  for (const ObjCProtocolDecl *RefP : P->protocols()) {
    // Hash the name only as a referenced protocol can be a forward declaration.
    AddDeclarationName(RefP->getDeclName());
  }

  // Filter out sub-Decls which will not be processed in order to get an
  // accurate count of Decl's.
  llvm::SmallVector<const Decl *, 16> Decls;
  for (Decl *SubDecl : P->decls()) {
    if (isSubDeclToBeProcessed(SubDecl, P)) {
      Decls.push_back(SubDecl);
    }
  }

  ID.AddInteger(Decls.size());
  for (auto *SubDecl : Decls) {
    AddSubDecl(SubDecl);
  }
}

namespace {
/// The specializations that a hash has met while the type or the declaration
/// that is being added to it is hashed, with the number of the occurrence that
/// each of them was met first by (see ODRHash::AddDecl). It is the state of
/// the one outermost call (a type that is hashed after another one is not
/// told by what was met in that), kept here and not in the hash so that the
/// members of ODRHash that everything that hashes is built with stay what
/// they are.
struct SpecializationMemo {
  const ODRHash *Owner = nullptr;
  llvm::DenseMap<const void *, unsigned> Index;
};

thread_local SpecializationMemo *ActiveSpecializationMemo = nullptr;

/// The memo of the call that is running for \p Hash: the one of the outermost
/// call of it (the arguments of a specialization are hashed by calls that are
/// inside it), or a new one where there is none or it is of another hash (a
/// statement in a type is hashed by a hash of its own).
class SpecializationMemoScope {
  SpecializationMemo Own;
  SpecializationMemo *Saved = ActiveSpecializationMemo;
  SpecializationMemo *Current;

public:
  explicit SpecializationMemoScope(const ODRHash *Hash) {
    if (Saved && Saved->Owner == Hash) {
      Current = Saved;
      return;
    }
    Own.Owner = Hash;
    Current = &Own;
    ActiveSpecializationMemo = &Own;
  }
  ~SpecializationMemoScope() { ActiveSpecializationMemo = Saved; }
  llvm::DenseMap<const void *, unsigned> &get() { return Current->Index; }
};
} // namespace

void ODRHash::AddPlaceInText(llvm::FoldingSetNodeID &ID,
                             const SourceManager &SM, SourceLocation Loc) {
  for (SourceLocation L : {SM.getSpellingLoc(Loc), SM.getExpansionLoc(Loc)}) {
    PresumedLoc Place = SM.getPresumedLoc(L);
    if (Place.isInvalid())
      continue;
    ID.AddString(llvm::sys::path::filename(Place.getFilename()));
    ID.AddInteger(Place.getLine());
    ID.AddInteger(Place.getColumn());
  }
}

bool ODRHash::isDeclaredByCode(const Decl *D) const {
  // 'int f();' in a block declares the function of the namespace.
  if (const auto *VD = dyn_cast<ValueDecl>(D); VD && VD->isLocalExternDecl())
    return false;
  // A variable of the body of a do-expression in a type can be the one of
  // another declaration that has the same type: it is not in the range.
  if (isWithinDoExprBody(D->getDeclContext()))
    return true;
  return WrittenRange.isValid() && D->getLocation().isValid() &&
         D->getASTContext().getSourceManager().isPointWithin(
             D->getLocation(), WrittenRange.getBegin(), WrittenRange.getEnd());
}

/// The scope that \p D is a member of: 'A::X' is not 'B::X'. The code that is
/// hashed is in a scope of its own (the function that it happens to be parsed
/// in): a declaration in it has the classes that the code declares only.
void ODRHash::AddScope(const NamedDecl *D) {
  const DeclContext *DC = D->getDeclContext();
  // (A function that a block declares is a member of the function that the
  // block is in as long as that one is a template.)
  if (const auto *VD = dyn_cast<ValueDecl>(D); VD && VD->isLocalExternDecl())
    DC = DC->getEnclosingNamespaceContext();
  while (isa<LinkageSpecDecl, ExportDecl, RequiresExprBodyDecl, CapturedDecl,
             ExpansionStmtDecl>(DC))
    DC = DC->getParent();
  const bool ByCode = isDeclaredByCode(D);
  const auto *Class = dyn_cast<TagDecl>(DC);
  if (DC->isTranslationUnit() ||
      (ByCode && !(Class && isDeclaredByCode(Class)))) {
    ID.AddInteger(0);
    if (ByCode)
      return;
  } else {
    ID.AddInteger(1);
    AddEntity(cast<Decl>(DC));
    // Two blocks of a function can declare one name each.
    if (DC->isFunctionOrMethod() && isa<TagDecl, VarDecl>(D))
      ID.AddInteger(D->getASTContext().getManglingNumber(D));
  }
  // 'X' of a named module is not the 'X' of another one.
  if (const Module *M = D->getOwningModuleForLinkage();
      M && DC->isFileContext())
    ID.AddString(M->getPrimaryModuleInterfaceName());
}

/// What a class or an enumeration without a name is told by.
void ODRHash::AddUnnamedTag(const TagDecl *D) {
  // The name that it has for linkage purposes ([dcl.typedef], [dcl.enum]).
  if (const TypedefNameDecl *Typedef = D->getTypedefNameForAnonDecl()) {
    AddDeclarationName(Typedef->getDeclName());
    return;
  }
  if (const auto *Enum = dyn_cast<EnumDecl>(D)) {
    if (!Enum->enumerators().empty())
      AddDeclarationName((*Enum->enumerator_begin())->getDeclName());
    return;
  }
  const auto *Record = dyn_cast<CXXRecordDecl>(D);
  if (!Record || !Record->isLambda()) {
    if (const FieldDecl *Field =
            cast<RecordDecl>(D)->findFirstNamedDataMember())
      AddDeclarationName(Field->getDeclName());
    return;
  }
  // A closure type outside of the code is told by what it is the initializer
  // of and by its number there, as it is in its mangled name.
  if (isDeclaredByCode(D))
    return;
  const auto *Context =
      dyn_cast_or_null<NamedDecl>(Record->getLambdaContextDecl());
  if (Context)
    AddEntity(Context);
  if (Context || Record->getDeclContext()->isFunctionOrMethod())
    ID.AddInteger(Record->getLambdaManglingNumber());
}

/// A declaration that the code names, by what every translation unit knows it
/// by. The functions of a name are told by their parameters, a specialization
/// by its arguments, and an object that is a template argument by its value.
void ODRHash::AddEntity(const Decl *D) {
  D = D->getCanonicalDecl();
  ID.AddInteger(D->getKind());
  const auto *ND = dyn_cast<NamedDecl>(D);
  if (!ND)
    return;

  // Two declarations of a template can have other names for its parameters.
  if (D->isTemplateParameter()) {
    auto AddPosition = [&](const auto *Parm) {
      ID.AddInteger(Parm->getDepth());
      ID.AddInteger(Parm->getIndex());
    };
    if (const auto *Type = dyn_cast<TemplateTypeParmDecl>(D))
      AddPosition(Type);
    else if (const auto *Value = dyn_cast<NonTypeTemplateParmDecl>(D))
      AddPosition(Value);
    else
      AddPosition(cast<TemplateTemplateParmDecl>(D));
    return;
  }

  if (const auto *Object = dyn_cast<TemplateParamObjectDecl>(D)) {
    AddQualType(Object->getType());
    AddValueOfTemplateArgument(Object->getValue());
    return;
  }

  // (What is named again in a type or in a declaration is hashed once.)
  SpecializationMemoScope Scope(this);
  AddScope(ND);
  const auto *Function = dyn_cast<FunctionDecl>(D);
  if (Function)
    AddDeclarationNameInfo(Function->getNameInfo());
  else
    AddDeclarationName(ND->getDeclName());
  if (const auto *Tag = dyn_cast<TagDecl>(D); Tag && !Tag->getIdentifier())
    AddUnnamedTag(Tag);

  ArrayRef<TemplateArgument> Args;
  if (const auto *Class = dyn_cast<ClassTemplateSpecializationDecl>(D))
    Args = Class->getTemplateArgs().asArray();
  else if (const auto *Var = dyn_cast<VarTemplateSpecializationDecl>(D))
    Args = Var->getTemplateArgs().asArray();
  else if (Function && Function->getTemplateSpecializationArgs())
    Args = Function->getTemplateSpecializationArgs()->asArray();

  const FunctionProtoType *Proto = nullptr;
  if (Function && !isDeclaredByCode(D))
    Proto = Function->getType()->getAs<FunctionProtoType>();
  if (Args.empty() && !Proto)
    return;

  auto [Pos, IsNew] = Scope.get().try_emplace(D, Scope.get().size());
  ID.AddInteger(IsNew ? 0 : Pos->second + 1);
  if (!IsNew)
    return;
  for (const TemplateArgument &Arg : Args)
    AddTemplateArgument(Arg);
  if (Proto) {
    ID.AddInteger(Proto->getNumParams());
    for (QualType Param : Proto->param_types())
      AddQualType(Param);
    AddBoolean(Proto->isVariadic());
    ID.AddInteger(Proto->getMethodQuals().getAsOpaqueValue());
    ID.AddInteger(Proto->getRefQualifier());
  }
}

void ODRHash::AddDecl(const Decl *D) {
  assert(D && "Expecting non-null pointer.");
  if (HashLambdaBodies) {
    AddEntity(D);
    return;
  }
  D = D->getCanonicalDecl();

  const NamedDecl *ND = dyn_cast<NamedDecl>(D);
  AddBoolean(ND);
  if (!ND) {
    ID.AddInteger(D->getKind());
    return;
  }

  // The predicate of a contract is the same with another name for a parameter
  // of the template that has the contract ([dcl.contract.func]p7): what the
  // code that is hashed does not declare itself is told by its position.
  if (WrittenRange.isValid() && D->isTemplateParameter() &&
      !D->getASTContext().getSourceManager().isPointWithin(
          D->getLocation(), WrittenRange.getBegin(), WrittenRange.getEnd())) {
    auto AddPosition = [&](unsigned Depth, unsigned Index) {
      ID.AddInteger(Depth);
      ID.AddInteger(Index);
    };
    ID.AddInteger(D->getKind());
    if (const auto *Type = dyn_cast<TemplateTypeParmDecl>(D))
      AddPosition(Type->getDepth(), Type->getIndex());
    else if (const auto *Value = dyn_cast<NonTypeTemplateParmDecl>(D))
      AddPosition(Value->getDepth(), Value->getIndex());
    else
      AddPosition(cast<TemplateTemplateParmDecl>(D)->getDepth(),
                  cast<TemplateTemplateParmDecl>(D)->getIndex());
    return;
  }

  if (auto *FD = dyn_cast<FunctionDecl>(D))
    AddDeclarationNameInfo(FD->getNameInfo());
  else
    AddDeclarationName(ND->getDeclName());

  if (const auto *Tag = dyn_cast<TagDecl>(D); Tag && WrittenRange.isValid()) {
    // The hash stands for the type in the predicate of a contract. A class that
    // is a member of another one is told by that as well. (The class that the
    // function is a member of can be the context of what the predicate
    // declares.)
    const auto *Class = dyn_cast<CXXRecordDecl>(D->getDeclContext());
    const bool ByCode = isDeclaredByCode(D);
    if (Class && (!ByCode || isDeclaredByCode(Class)))
      AddDecl(Class);
    // The closure type of a lambda-expression that is not in the predicate is
    // told by where it is: a default template argument makes one for each use.
    if (const auto *Record = dyn_cast<CXXRecordDecl>(D);
        Record && Record->isLambda() && !ByCode)
      AddPlaceInText(ID, D->getASTContext().getSourceManager(),
                     Record->getLocation());
  }

  // If this was a specialization we should take into account its template
  // arguments. This helps to reduce collisions coming when visiting template
  // specialization types (eg. when processing type template arguments).
  ArrayRef<TemplateArgument> Args;
  if (auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(D))
    Args = CTSD->getTemplateArgs().asArray();
  else if (auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(D))
    Args = VTSD->getTemplateArgs().asArray();
  else if (auto *FD = dyn_cast<FunctionDecl>(D))
    if (FD->getTemplateSpecializationArgs())
      Args = FD->getTemplateSpecializationArgs()->asArray();

  if (Args.empty())
    return;

  // A specialization is the argument of each of the types that are built on it
  // ('W<W<X, X>, W<X, X>>' is the type that has W<X, X> twice, and the type of
  // which that is one of two arguments has it four times): hashing the
  // arguments each time takes a time that doubles with each level of such a
  // type. The specialization that has been hashed already is told by the
  // number of its first occurrence in the hash that is being made, and
  // is hashed once, so that the time it takes is that of the distinct types.
  SpecializationMemoScope Scope(this);
  auto [Pos, IsNew] = Scope.get().try_emplace(D, Scope.get().size());
  ID.AddInteger(IsNew ? 0 : Pos->second + 1);
  if (!IsNew)
    return;

  for (auto &TA : Args)
    AddTemplateArgument(TA);
}

namespace {
// Process a Type pointer.  Add* methods call back into ODRHash while Visit*
// methods process the relevant parts of the Type.
class ODRTypeVisitor : public TypeVisitor<ODRTypeVisitor> {
  typedef TypeVisitor<ODRTypeVisitor> Inherited;
  llvm::FoldingSetNodeID &ID;
  ODRHash &Hash;

public:
  ODRTypeVisitor(llvm::FoldingSetNodeID &ID, ODRHash &Hash)
      : ID(ID), Hash(Hash) {}

  void AddStmt(Stmt *S) {
    Hash.AddBoolean(S);
    if (S) {
      Hash.AddStmt(S);
    }
  }

  void AddDecl(const Decl *D) {
    Hash.AddBoolean(D);
    if (D) {
      Hash.AddDecl(D);
    }
  }

  void AddQualType(QualType T) {
    Hash.AddQualType(T);
  }

  void AddType(const Type *T) {
    Hash.AddBoolean(T);
    if (T) {
      Hash.AddType(T);
    }
  }

  void AddNestedNameSpecifier(NestedNameSpecifier NNS) {
    Hash.AddNestedNameSpecifier(NNS);
  }

  void AddIdentifierInfo(const IdentifierInfo *II) {
    Hash.AddBoolean(II);
    if (II) {
      Hash.AddIdentifierInfo(II);
    }
  }

  void VisitQualifiers(Qualifiers Quals) {
    ID.AddInteger(Quals.getAsOpaqueValue());
  }

  // Handle typedefs which only strip away a keyword.
  bool handleTypedef(const Type *T) {
    const auto *TypedefT = dyn_cast<TypedefType>(T);
    if (!TypedefT)
      return false;

    QualType UnderlyingType = TypedefT->desugar();

    if (UnderlyingType.hasLocalQualifiers())
      return false;

    const auto *TagT = dyn_cast<TagType>(UnderlyingType);
    if (!TagT || TagT->getQualifier())
      return false;

    if (TypedefT->getDecl()->getIdentifier() !=
        TagT->getDecl()->getIdentifier())
      return false;

    ID.AddInteger(TagT->getTypeClass());
    VisitTagType(TagT, /*ElaboratedOverride=*/TypedefT);
    return true;
  }

  void Visit(const Type *T) {
    if (handleTypedef(T))
      return;
    ID.AddInteger(T->getTypeClass());
    Inherited::Visit(T);
  }

  void VisitType(const Type *T) {}

  void VisitAdjustedType(const AdjustedType *T) {
    AddQualType(T->getOriginalType());

    VisitType(T);
  }

  void VisitDecayedType(const DecayedType *T) {
    // getDecayedType and getPointeeType are derived from getAdjustedType
    // and don't need to be separately processed.
    VisitAdjustedType(T);
  }

  void VisitArrayType(const ArrayType *T) {
    AddQualType(T->getElementType());
    ID.AddInteger(llvm::to_underlying(T->getSizeModifier()));
    VisitQualifiers(T->getIndexTypeQualifiers());
    VisitType(T);
  }
  void VisitConstantArrayType(const ConstantArrayType *T) {
    T->getSize().Profile(ID);
    VisitArrayType(T);
  }

  void VisitArrayParameterType(const ArrayParameterType *T) {
    VisitConstantArrayType(T);
  }

  void VisitDependentSizedArrayType(const DependentSizedArrayType *T) {
    AddStmt(T->getSizeExpr());
    VisitArrayType(T);
  }

  void VisitIncompleteArrayType(const IncompleteArrayType *T) {
    VisitArrayType(T);
  }

  void VisitVariableArrayType(const VariableArrayType *T) {
    AddStmt(T->getSizeExpr());
    VisitArrayType(T);
  }

  void VisitAttributedType(const AttributedType *T) {
    ID.AddInteger(T->getAttrKind());
    AddQualType(T->getModifiedType());

    VisitType(T);
  }

  void VisitBlockPointerType(const BlockPointerType *T) {
    AddQualType(T->getPointeeType());
    VisitType(T);
  }

  void VisitBuiltinType(const BuiltinType *T) {
    ID.AddInteger(T->getKind());
    VisitType(T);
  }

  // The hash of a type that the ODR check needs does not hold what the types
  // below are made of. The code of a lambda-expression is told by it.
  void VisitAtomicType(const AtomicType *T) {
    if (Hash.hashesLambdaBodies())
      AddQualType(T->getValueType());
    VisitType(T);
  }

  void VisitBitIntType(const BitIntType *T) {
    if (Hash.hashesLambdaBodies()) {
      Hash.AddBoolean(T->isUnsigned());
      ID.AddInteger(T->getNumBits());
    }
    VisitType(T);
  }

  void VisitDependentBitIntType(const DependentBitIntType *T) {
    if (Hash.hashesLambdaBodies()) {
      Hash.AddBoolean(T->isUnsigned());
      AddStmt(T->getNumBitsExpr());
    }
    VisitType(T);
  }

  void VisitConstantMatrixType(const ConstantMatrixType *T) {
    if (Hash.hashesLambdaBodies()) {
      AddQualType(T->getElementType());
      ID.AddInteger(T->getNumRows());
      ID.AddInteger(T->getNumColumns());
    }
    VisitType(T);
  }

  void VisitDependentSizedMatrixType(const DependentSizedMatrixType *T) {
    if (Hash.hashesLambdaBodies()) {
      AddQualType(T->getElementType());
      AddStmt(T->getRowExpr());
      AddStmt(T->getColumnExpr());
    }
    VisitType(T);
  }

  void VisitDependentVectorType(const DependentVectorType *T) {
    if (Hash.hashesLambdaBodies()) {
      AddQualType(T->getElementType());
      AddStmt(T->getSizeExpr());
      ID.AddInteger(llvm::to_underlying(T->getVectorKind()));
    }
    VisitType(T);
  }

  void VisitPackIndexingType(const PackIndexingType *T) {
    if (Hash.hashesLambdaBodies()) {
      AddQualType(T->getPattern());
      AddStmt(T->getIndexExpr());
      ID.AddInteger(T->getExpansions().size());
      for (QualType Expansion : T->getExpansions())
        AddQualType(Expansion);
    }
    VisitType(T);
  }

  void VisitReflectionSpliceType(const ReflectionSpliceType *T) {
    if (Hash.hashesLambdaBodies())
      Hash.AddNestedNameSpecifier(NestedNameSpecifier(T->getSplice()));
    VisitType(T);
  }

  void VisitComplexType(const ComplexType *T) {
    AddQualType(T->getElementType());
    VisitType(T);
  }

  void VisitDecltypeType(const DecltypeType *T) {
    Hash.AddStmt(T->getUnderlyingExpr());
    VisitType(T);
  }

  void VisitDependentDecltypeType(const DependentDecltypeType *T) {
    VisitDecltypeType(T);
  }

  void VisitDeducedType(const DeducedType *T) {
    AddQualType(HashDeducedTypeAsWritten ? QualType() : T->getDeducedType());
    VisitType(T);
  }

  void VisitAutoType(const AutoType *T) {
    ID.AddInteger((unsigned)T->getKeyword());
    ID.AddInteger(T->isConstrained());
    if (T->isConstrained()) {
      Hash.AddTemplateName(T->getTypeConstraintConcept());
      ID.AddInteger(T->getTypeConstraintArguments().size());
      for (const auto &TA : T->getTypeConstraintArguments())
        Hash.AddTemplateArgument(TA);
    }
    VisitDeducedType(T);
  }

  void VisitDeducedTemplateSpecializationType(
      const DeducedTemplateSpecializationType *T) {
    Hash.AddTemplateName(T->getTemplateName());
    VisitDeducedType(T);
  }

  void VisitDependentAddressSpaceType(const DependentAddressSpaceType *T) {
    AddQualType(T->getPointeeType());
    AddStmt(T->getAddrSpaceExpr());
    VisitType(T);
  }

  void VisitDependentSizedExtVectorType(const DependentSizedExtVectorType *T) {
    AddQualType(T->getElementType());
    AddStmt(T->getSizeExpr());
    VisitType(T);
  }

  void VisitFunctionType(const FunctionType *T) {
    AddQualType(T->getReturnType());
    T->getExtInfo().Profile(ID);
    Hash.AddBoolean(T->isConst());
    Hash.AddBoolean(T->isVolatile());
    Hash.AddBoolean(T->isRestrict());
    VisitType(T);
  }

  void VisitFunctionNoProtoType(const FunctionNoProtoType *T) {
    VisitFunctionType(T);
  }

  void VisitFunctionProtoType(const FunctionProtoType *T) {
    ID.AddInteger(T->getNumParams());
    for (auto ParamType : T->getParamTypes())
      AddQualType(ParamType);

    // The code of a lambda-expression is told by what its types are, and
    // 'void (*)() noexcept' and 'void (&)() &' are not 'void (*)()' (the hash
    // of a type is the one of the types that the ODR check of a declaration
    // needs: it does not tell them).
    if (Hash.hashesLambdaBodies()) {
      Hash.AddBoolean(T->isVariadic());
      if (T->hasExtParameterInfos())
        for (FunctionProtoType::ExtParameterInfo Info :
             T->getExtParameterInfos())
          ID.AddInteger(Info.getOpaqueValue());
      ID.AddInteger(T->getRefQualifier());
      // An exception specification that is not worked out yet is the one the
      // type has until it is (see AddFunctionSpecifiers).
      const ExceptionSpecificationType EST = T->getExceptionSpecType();
      ID.AddInteger(isUnresolvedExceptionSpec(EST) ? EST_None : EST);
      if (EST == EST_DependentNoexcept)
        AddStmt(T->getNoexceptExpr());
      else if (EST == EST_Dynamic) {
        ID.AddInteger(T->getNumExceptions());
        for (QualType Exception : T->exceptions())
          AddQualType(Exception);
      }
    }

    VisitFunctionType(T);
  }

  void VisitInjectedClassNameType(const InjectedClassNameType *T) {
    AddDecl(T->getDecl()->getDefinitionOrSelf());
    VisitType(T);
  }

  void VisitMemberPointerType(const MemberPointerType *T) {
    AddQualType(T->getPointeeType());
    AddNestedNameSpecifier(T->getQualifier());
    VisitType(T);
  }

  void VisitObjCObjectPointerType(const ObjCObjectPointerType *T) {
    AddQualType(T->getPointeeType());
    VisitType(T);
  }

  void VisitObjCObjectType(const ObjCObjectType *T) {
    AddDecl(T->getInterface());

    auto TypeArgs = T->getTypeArgsAsWritten();
    ID.AddInteger(TypeArgs.size());
    for (auto Arg : TypeArgs) {
      AddQualType(Arg);
    }

    auto Protocols = T->getProtocols();
    ID.AddInteger(Protocols.size());
    for (auto *Protocol : Protocols) {
      AddDecl(Protocol);
    }

    Hash.AddBoolean(T->isKindOfType());

    VisitType(T);
  }

  void VisitObjCInterfaceType(const ObjCInterfaceType *T) {
    // This type is handled by the parent type ObjCObjectType.
    VisitObjCObjectType(T);
  }

  void VisitObjCTypeParamType(const ObjCTypeParamType *T) {
    AddDecl(T->getDecl());
    auto Protocols = T->getProtocols();
    ID.AddInteger(Protocols.size());
    for (auto *Protocol : Protocols) {
      AddDecl(Protocol);
    }

    VisitType(T);
  }

  void VisitPackExpansionType(const PackExpansionType *T) {
    AddQualType(T->getPattern());
    VisitType(T);
  }

  void VisitParenType(const ParenType *T) {
    AddQualType(T->getInnerType());
    VisitType(T);
  }

  void VisitPipeType(const PipeType *T) {
    AddQualType(T->getElementType());
    Hash.AddBoolean(T->isReadOnly());
    VisitType(T);
  }

  void VisitPointerType(const PointerType *T) {
    AddQualType(T->getPointeeType());
    VisitType(T);
  }

  void VisitReferenceType(const ReferenceType *T) {
    AddQualType(T->getPointeeTypeAsWritten());
    VisitType(T);
  }

  void VisitLValueReferenceType(const LValueReferenceType *T) {
    VisitReferenceType(T);
  }

  void VisitRValueReferenceType(const RValueReferenceType *T) {
    VisitReferenceType(T);
  }

  void
  VisitSubstTemplateTypeParmPackType(const SubstTemplateTypeParmPackType *T) {
    AddDecl(T->getAssociatedDecl());
    Hash.AddTemplateArgument(T->getArgumentPack());
    VisitType(T);
  }

  void VisitSubstTemplateTypeParmType(const SubstTemplateTypeParmType *T) {
    AddDecl(T->getAssociatedDecl());
    AddQualType(T->getReplacementType());
    VisitType(T);
  }

  void VisitTagType(const TagType *T,
                    const TypedefType *ElaboratedOverride = nullptr) {
    ID.AddInteger(llvm::to_underlying(
        ElaboratedOverride ? ElaboratedTypeKeyword::None : T->getKeyword()));
    AddNestedNameSpecifier(ElaboratedOverride
                               ? ElaboratedOverride->getQualifier()
                               : T->getQualifier());
    AddDecl(T->getDecl()->getDefinitionOrSelf());
    VisitType(T);
  }

  void VisitTemplateSpecializationType(const TemplateSpecializationType *T) {
    // The arguments of a specialization that is made of the same type twice
    // are the same type twice, and are hashed once (see ODRHash::AddDecl; for
    // any type where the bodies of lambda-expressions are hashed, see AddType).
    SpecializationMemoScope Scope(&Hash);
    if (!Hash.hashesLambdaBodies()) {
      auto [Pos, IsNew] = Scope.get().try_emplace(T, Scope.get().size());
      ID.AddInteger(IsNew ? 0 : Pos->second + 1);
      if (!IsNew)
        return;
    }
    ID.AddInteger(T->template_arguments().size());
    for (const auto &TA : T->template_arguments()) {
      Hash.AddTemplateArgument(TA);
    }
    Hash.AddTemplateName(T->getTemplateName());
    VisitType(T);
  }

  void VisitTemplateTypeParmType(const TemplateTypeParmType *T) {
    ID.AddInteger(T->getDepth());
    ID.AddInteger(T->getIndex());
    Hash.AddBoolean(T->isParameterPack());
    AddDecl(T->getDecl());
  }

  void VisitTypedefType(const TypedefType *T) {
    ID.AddInteger(llvm::to_underlying(T->getKeyword()));
    AddNestedNameSpecifier(T->getQualifier());
    AddDecl(T->getDecl());
    VisitType(T);
  }

  void VisitTypeOfExprType(const TypeOfExprType *T) {
    AddStmt(T->getUnderlyingExpr());
    Hash.AddBoolean(T->isSugared());

    VisitType(T);
  }
  void VisitTypeOfType(const TypeOfType *T) {
    AddQualType(T->getUnmodifiedType());
    VisitType(T);
  }

  void VisitTypeWithKeyword(const TypeWithKeyword *T) {
    ID.AddInteger(llvm::to_underlying(T->getKeyword()));
    VisitType(T);
  };

  void VisitDependentNameType(const DependentNameType *T) {
    AddNestedNameSpecifier(T->getQualifier());
    AddIdentifierInfo(T->getIdentifier());
    VisitTypeWithKeyword(T);
  }

  void VisitUnaryTransformType(const UnaryTransformType *T) {
    if (Hash.hashesLambdaBodies())
      ID.AddInteger(T->getUTTKind());
    AddQualType(T->getUnderlyingType());
    AddQualType(T->getBaseType());
    VisitType(T);
  }

  void VisitUnresolvedUsingType(const UnresolvedUsingType *T) {
    AddDecl(T->getDecl());
    VisitType(T);
  }

  void VisitVectorType(const VectorType *T) {
    AddQualType(T->getElementType());
    ID.AddInteger(T->getNumElements());
    ID.AddInteger(llvm::to_underlying(T->getVectorKind()));
    VisitType(T);
  }

  void VisitExtVectorType(const ExtVectorType * T) {
    VisitVectorType(T);
  }
};
} // namespace

/// Whether \p T is told by what is written where HashDeducedTypeAsWritten is
/// set: it is a canonical type in a template, and one with the type that it
/// stands for where nothing is dependent.
static bool isPlaceholderOrDecltype(const Type *T) {
  return T->getContainedDeducedType() || isa<DecltypeType>(T);
}

void ODRHash::AddType(const Type *T) {
  assert(T && "Expecting non-null pointer.");
  if (!HashLambdaBodies) {
    ODRTypeVisitor(ID, *this).Visit(T);
    return;
  }

  // A type that is part of another one twice is hashed once: each level of
  // 'T(T, T)' would double the time otherwise.
  llvm::SaveAndRestore<bool> InType(InCanonicalType, true);
  SpecializationMemoScope Scope(this);
  if (T->isCanonicalUnqualified() && !isa<BuiltinType>(T) &&
      !(HashDeducedTypeAsWritten && isPlaceholderOrDecltype(T))) {
    auto [Pos, IsNew] = Scope.get().try_emplace(T, Scope.get().size());
    ID.AddInteger(IsNew ? 0 : Pos->second + 1);
    if (!IsNew)
      return;
  }
  ODRTypeVisitor(ID, *this).Visit(T);
}

void ODRHash::AddQualType(QualType T) {
  AddBoolean(T.isNull());
  if (T.isNull())
    return;
  // The code is told by what its types are, not by how they are spelled: 'X'
  // can be a typedef of 'int' or the class 'A::X'. (Except for a placeholder,
  // see HashDeducedTypeAsWritten.)
  if (HashLambdaBodies &&
      !(HashDeducedTypeAsWritten && isPlaceholderOrDecltype(T.getTypePtr())))
    T = T.getCanonicalType();
  SplitQualType split = T.split();
  ID.AddInteger(split.Quals.getAsOpaqueValue());
  AddType(split.Ty);
}

void ODRHash::AddBoolean(bool Value) {
  Bools.push_back(Value);
}

void ODRHash::AddReflectionValue(const APValue &Value) {
  APValue V = Value;
  if (HashLambdaBodies)
    ID.AddInteger(V.getReflectionDepth());
  while (V.getReflectionDepth() > 0)
    V = V.Lower();
  ID.AddInteger(static_cast<int>(V.getReflectionKind()));
  switch (V.getReflectionKind()) {
  case ReflectionKind::Type:
    AddQualType(V.getReflectedType());
    break;
  case ReflectionKind::Declaration:
    AddDecl(V.getReflectedDecl());
    break;
  case ReflectionKind::Template:
    AddTemplateName(V.getReflectedTemplate());
    break;
  case ReflectionKind::Parameter:
    AddDecl(V.getReflectedParameter());
    break;
  case ReflectionKind::Namespace:
    AddDecl(V.getReflectedNamespace());
    break;
  case ReflectionKind::Object:
    if (HashLambdaBodies)
      AddValueOfTemplateArgument(V.getReflectedObject());
    break;
  case ReflectionKind::Value:
    if (HashLambdaBodies)
      AddValueOfTemplateArgument(V.getReflectedValue());
    break;
  case ReflectionKind::BaseSpecifier:
    if (HashLambdaBodies)
      AddQualType(V.getReflectedBaseSpecifier()->getType());
    break;
  default:
    // Nothing else that identifies the entity in every translation unit: the
    // kind alone (a weaker hash, never a different one).
    break;
  }
}

void ODRHash::AddValueOfTemplateArgument(const APValue &Value) {
  switch (Value.getKind()) {
  case APValue::LValue: {
    const APValue::LValueBase &Base = Value.getLValueBase();
    if (!Base || Base.is<const ValueDecl *>())
      break;
    ID.AddInteger(Value.getKind());
    if (const auto *E = Base.dyn_cast<const Expr *>())
      AddStmt(E);
    else if (Base.is<TypeInfoLValue>())
      AddType(Base.get<TypeInfoLValue>().getType());
    ID.AddInteger(Value.getLValueOffset().getQuantity());
    AddBoolean(Value.isLValueOnePastTheEnd());
    return;
  }
  case APValue::MemberPointer:
    if (Value.getMemberPointerDecl())
      break;
    ID.AddInteger(Value.getKind());
    return;
  case APValue::Struct:
    ID.AddInteger(Value.getKind());
    ID.AddInteger(Value.getStructNumBases());
    ID.AddInteger(Value.getStructNumFields());
    for (unsigned I = 0, N = Value.getStructNumBases(); I != N; ++I)
      AddValueOfTemplateArgument(Value.getStructBase(I));
    for (unsigned I = 0, N = Value.getStructNumFields(); I != N; ++I)
      AddValueOfTemplateArgument(Value.getStructField(I));
    return;
  case APValue::Union:
    ID.AddInteger(Value.getKind());
    AddBoolean(Value.getUnionField());
    if (const FieldDecl *Field = Value.getUnionField()) {
      ID.AddInteger(Field->getFieldIndex());
      AddValueOfTemplateArgument(Value.getUnionValue());
    }
    return;
  case APValue::Array: {
    ID.AddInteger(Value.getKind());
    ID.AddInteger(Value.getArraySize());
    if (Value.getArraySize() == 0)
      return;
    // '{1}' and '{1, 0}' are one value: which of the last elements are the
    // filler is how it was made.
    unsigned N = Value.getArrayInitializedElts();
    const APValue &Last = Value.hasArrayFiller()
                              ? Value.getArrayFiller()
                              : Value.getArrayInitializedElt(N - 1);
    llvm::FoldingSetNodeID LastID;
    Last.Profile(LastID);
    for (; N; --N) {
      llvm::FoldingSetNodeID ElementID;
      Value.getArrayInitializedElt(N - 1).Profile(ElementID);
      if (ElementID != LastID)
        break;
    }
    ID.AddInteger(N);
    for (unsigned I = 0; I != N; ++I)
      AddValueOfTemplateArgument(Value.getArrayInitializedElt(I));
    AddValueOfTemplateArgument(Last);
    return;
  }
  default:
    break;
  }
  AddStructuralValue(Value);
}

void ODRHash::AddStructuralValue(const APValue &Value) {
  ID.AddInteger(Value.getKind());

  // 'APValue::Profile' uses pointer values to make hash for LValue and
  // MemberPointer, but they differ from one compiler invocation to another.
  // So, handle them explicitly here.

  switch (Value.getKind()) {
  case APValue::LValue: {
    const APValue::LValueBase &Base = Value.getLValueBase();
    if (!Base) {
      ID.AddInteger(Value.getLValueOffset().getQuantity());
      ID.AddInteger(Value.getLValueTag());
      break;
    }

    assert(Base.is<const ValueDecl *>());
    AddDecl(Base.get<const ValueDecl *>());
    ID.AddInteger(Value.getLValueOffset().getQuantity());
    ID.AddInteger(Value.getLValueTag());

    bool OnePastTheEnd = Value.isLValueOnePastTheEnd();
    if (Value.hasLValuePath()) {
      QualType TypeSoFar = Base.getType();
      for (APValue::LValuePathEntry E : Value.getLValuePath()) {
        if (const auto *AT = TypeSoFar->getAsArrayTypeUnsafe()) {
          if (const auto *CAT = dyn_cast<ConstantArrayType>(AT))
            OnePastTheEnd |= CAT->getSize() == E.getAsArrayIndex();
          TypeSoFar = AT->getElementType();
        } else {
          const Decl *D = E.getAsBaseOrMember().getPointer();
          if (const auto *FD = dyn_cast<FieldDecl>(D)) {
            if (FD->getParent()->isUnion())
              ID.AddInteger(FD->getFieldIndex());
            TypeSoFar = FD->getType();
          } else {
            TypeSoFar =
                D->getASTContext().getCanonicalTagType(cast<CXXRecordDecl>(D));
          }
        }
      }
    }
    unsigned Val = 0;
    if (Value.isNullPointer())
      Val |= 1 << 0;
    if (OnePastTheEnd)
      Val |= 1 << 1;
    if (Value.hasLValuePath())
      Val |= 1 << 2;
    ID.AddInteger(Val);
    break;
  }
  case APValue::MemberPointer: {
    const ValueDecl *D = Value.getMemberPointerDecl();
    assert(D);
    AddDecl(D);
    ID.AddInteger(
        D->getASTContext().getMemberPointerPathAdjustment(Value).getQuantity());
    break;
  }
  case APValue::Reflection:
    AddReflectionValue(Value);
    break;
  default:
    Value.Profile(ID);
  }
}
