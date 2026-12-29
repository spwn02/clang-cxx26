//===-- ODRHash.h - Hashing to diagnose ODR failures ------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
///
/// \file
/// This file contains the declaration of the ODRHash class, which calculates
/// a hash based on AST nodes, which is stable across different runs.
///
//===----------------------------------------------------------------------===//

#ifndef LLVM_CLANG_AST_ODRHASH_H
#define LLVM_CLANG_AST_ODRHASH_H

#include "clang/AST/DeclarationName.h"
#include "clang/AST/TemplateBase.h"
#include "clang/AST/Type.h"
#include "clang/Basic/SourceLocation.h"
#include "llvm/ADT/ArrayRef.h"
#include "llvm/ADT/DenseMap.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/PointerUnion.h"
#include "llvm/ADT/STLFunctionalExtras.h"
#include "llvm/ADT/SmallVector.h"

namespace clang {

class APValue;
class Attr;
class Decl;
class IdentifierInfo;
class NestedNameSpecifier;
class SourceManager;
class Stmt;
class TemplateParameterList;

// ODRHash is used to calculate a hash based on AST node contents that
// does not rely on pointer addresses.  This allows the hash to not vary
// between runs and is usable to detect ODR problems in modules.  To use,
// construct an ODRHash object, then call Add* methods over the nodes that
// need to be hashed.  Then call CalculateHash to get the hash value.
// Typically, only one Add* call is needed.  clear can be called to reuse the
// object.
class ODRHash {
  // Use DenseMaps to convert from DeclarationName and Type pointers
  // to an index value.
  llvm::DenseMap<DeclarationName, unsigned> DeclNameMap;

  // Save space by processing bools at the end.
  llvm::SmallVector<bool, 128> Bools;

  llvm::FoldingSetNodeID ID;

  // Whether a statement that holds a lambda-expression has the body of it in
  // its hash (the code and what the captures are initialized with), not its
  // signature only. Not what an ODR check of a declaration that may be
  // deserialized can do (the body is read lazily from the call operator).
  bool HashLambdaBodies = false;

  // Whether what is added is a part of a type or a template argument (with the
  // bodies of lambda-expressions only): an expression in it is the one that
  // the canonical type was made with, maybe that of another declaration.
  bool InCanonicalType = false;

  // The code that is hashed, as it is written (see setWrittenRange).
  SourceRange WrittenRange;

public:
  ODRHash() {}

  /// Hash the body of the lambda-expressions of the statements that are added,
  /// by what the code is made of (no pointer is used): two lambda-expressions
  /// that are the same code have the same hash, in any translation unit. This
  /// is how the name of a function is made from an expression that holds
  /// lambda-expressions (see CXXNameMangler::mangleExpression), which is
  /// calculated once the declaration is complete.
  void setHashLambdaBodies(bool Value = true) { HashLambdaBodies = Value; }
  bool hashesLambdaBodies() const { return HashLambdaBodies; }
  bool isInCanonicalType() const { return InCanonicalType; }

  /// The source range of the code that is hashed (the first statement added
  /// sets it when the bodies of lambda-expressions are hashed). The attributes
  /// of a declaration in it that are not written in it are left out of the
  /// hash: the ones that a pragma applies (`#pragma clang attribute`) are the
  /// build's (the same lambda in a header is hashed the same wherever it is
  /// included), like the implicit ones.
  void setWrittenRange(SourceRange Range) { WrittenRange = Range; }
  SourceRange getWrittenRange() const { return WrittenRange; }

  /// Add where \p Loc is in the text. (A header that is part of a module can be
  /// included too, and has other locations then.)
  static void AddPlaceInText(llvm::FoldingSetNodeID &ID,
                             const SourceManager &SM, SourceLocation Loc);

  // Use this for ODR checking classes between modules.  This method compares
  // more information than the AddDecl class.
  void AddCXXRecordDecl(const CXXRecordDecl *Record);

  // Use this for ODR checking records in C/Objective-C between modules. This
  // method compares more information than the AddDecl class.
  void AddRecordDecl(const RecordDecl *Record);

  // Use this for ODR checking ObjC interfaces. This
  // method compares more information than the AddDecl class.
  void AddObjCInterfaceDecl(const ObjCInterfaceDecl *Record);

  // Use this for ODR checking functions between modules.  This method compares
  // more information than the AddDecl class.  SkipBody will process the
  // hash as if the function has no body.
  void AddFunctionDecl(const FunctionDecl *Function, bool SkipBody = false);

  // Use this for ODR checking enums between modules.  This method compares
  // more information than the AddDecl class.
  void AddEnumDecl(const EnumDecl *Enum);

  // Use this for ODR checking ObjC protocols. This
  // method compares more information than the AddDecl class.
  void AddObjCProtocolDecl(const ObjCProtocolDecl *P);

  // Process SubDecls of the main Decl.  This method calls the DeclVisitor
  // while AddDecl does not.
  void AddSubDecl(const Decl *D);

  /// The attributes that a declaration or a statement has been given in the
  /// source (not the implicit ones, which depend on how the code is built, nor
  /// the ones that a pragma applies to a declaration, see setWrittenRange), by
  /// kind and by how they are written, arguments included (the condition of an
  /// assumption, the alignment of a variable). The other methods do not hash
  /// attributes: for ODR checking they are not part of what makes two
  /// definitions the same, for the code of a lambda-expression they are (see
  /// setHashLambdaBodies). The source manager tells where the attributes are
  /// (without it, the written range is not looked at). The implicit attributes
  /// of a statement are written in the code too (a loop that '#pragma unroll'
  /// or '#pragma clang loop' is in front of has one), unlike those of a
  /// declaration: \p IncludeImplicit has them in.
  void AddAttributes(const Decl *D);

  /// The same for the attributes \p Attrs, into \p ID. The expressions and the
  /// types that are their arguments go to \p VisitStmt and \p VisitType: they
  /// name parameters, whose names are not part of the code.
  static void
  ProfileAttributes(llvm::FoldingSetNodeID &ID, ArrayRef<const Attr *> Attrs,
                    const SourceManager *SM, SourceRange WrittenRange,
                    bool IncludeImplicit,
                    llvm::function_ref<void(const Stmt *)> VisitStmt,
                    llvm::function_ref<void(QualType)> VisitType);

  /// What the hash of a function leaves out and the code of a
  /// lambda-expression is told apart by (see setHashLambdaBodies): the
  /// specifiers, the exception specification, the ellipsis of the parameters
  /// and the attributes.
  void AddFunctionSpecifiers(const FunctionDecl *Function);

  // Reset the object for reuse.
  void clear();

  // Add booleans to ID and uses it to calculate the hash.
  unsigned CalculateHash();

  // Add AST nodes that need to be processed.
  void AddDecl(const Decl *D);
  void AddType(const Type *T);
  void AddQualType(QualType T);
  void AddStmt(const Stmt *S);
  void AddIdentifierInfo(const IdentifierInfo *II);
  void AddNestedNameSpecifier(NestedNameSpecifier NNS);
  void AddDependentTemplateName(const DependentTemplateStorage &Name);
  void AddTemplateName(TemplateName Name);
  void AddDeclarationNameInfo(DeclarationNameInfo NameInfo,
                              bool TreatAsDecl = false);
  void AddDeclarationName(DeclarationName Name, bool TreatAsDecl = false) {
    AddDeclarationNameInfo(DeclarationNameInfo(Name, SourceLocation()),
                           TreatAsDecl);
  }

  void AddTemplateArgument(TemplateArgument TA);
  void AddTemplateParameterList(const TemplateParameterList *TPL);

  // Save booleans until the end to lower the size of data to process.
  void AddBoolean(bool value);

  void AddStructuralValue(const APValue &);

  /// The value of an object that is a template argument, without the pointers
  /// that AddStructuralValue has for the members of a class or an array (for
  /// the code of lambda-expressions, see setHashLambdaBodies).
  void AddValueOfTemplateArgument(const APValue &);

  /// Hash the value of a reflection (`^^int`) by what it reflects, not by the
  /// pointers of this translation unit (which APValue::Profile uses).
  void AddReflectionValue(const APValue &);

  /// Whether \p D is declared by the code that is hashed (what is declared
  /// outside of it is an entity of the program, told by its scope).
  bool isDeclaredByCode(const Decl *D) const;

  static bool isSubDeclToBeProcessed(const Decl *D, const DeclContext *Parent);

private:
  void AddDeclarationNameInfoImpl(DeclarationNameInfo NameInfo);

  // The parts of AddDecl that are used when the bodies of lambda-expressions
  // are hashed: they tell more than an ODR check needs.
  void AddEntity(const Decl *D);
  void AddScope(const NamedDecl *D);
  void AddUnnamedTag(const TagDecl *D);
};

}  // end namespace clang

#endif
