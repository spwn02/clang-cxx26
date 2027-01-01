//===-- ExprConstantMeta.cpp - Functions targeting reflections --*- C++ -*-===//
//
// Copyright 2025 Bloomberg Finance L.P.
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
//  This file implements all metafunctions from the <meta> header.
//
//===----------------------------------------------------------------------===//

#include "clang/AST/APValue.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/Attr.h"
#include "clang/AST/Attrs.inc"
#include "clang/AST/CXXInheritance.h"
#include "clang/AST/CharUnits.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclGroup.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/DynamicRecursiveASTVisitor.h"
#include "clang/AST/Expr.h"
#include "clang/AST/Metafunction.h"
#include "clang/AST/PrettyPrinter.h"
#include "clang/AST/RecordLayout.h"
#include "clang/AST/Reflection.h"
#include "clang/AST/ReflectionEvaluationContext.h"
#include "clang/AST/Type.h"
#include "clang/Basic/DiagnosticMetafn.h"
#include "clang/Basic/DiagnosticSema.h"
#include "clang/Basic/IdentifierTable.h"
#include "clang/Basic/SourceManager.h"
#include "clang/Lex/Lexer.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/ADT/SmallVector.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/raw_ostream.h"
#include <optional>


namespace clang {

using EvalFn = Metafunction::EvaluateFn;
using DiagFn = Metafunction::DiagnoseFn;

// -----------------------------------------------------------------------------
// CXX26 Metafunction declarations
// -----------------------------------------------------------------------------

static bool get_begin_enumerator_decl_of(APValue &Result, ASTContext &C,
                                         MetaActions &Meta, EvalFn Evaluator,
                                         DiagFn Diagnoser, bool AllowInjection,
                                         QualType ResultTy, SourceRange Range,
                                         ArrayRef<Expr *> Args,
                                         Decl *ContainingDecl);

static bool get_next_enumerator_decl_of(APValue &Result, ASTContext &C,
                                        MetaActions &Meta, EvalFn Evaluator,
                                        DiagFn Diagnoser, bool AllowInjection,
                                        QualType ResultTy, SourceRange Range,
                                        ArrayRef<Expr *> Args,
                                        Decl *ContainingDecl);

static bool get_ith_base_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl);

static bool get_ith_template_argument_of(APValue &Result, ASTContext &C,
                                         MetaActions &Meta, EvalFn Evaluator,
                                         DiagFn Diagnoser, bool AllowInjection,
                                         QualType ResultTy, SourceRange Range,
                                         ArrayRef<Expr *> Args,
                                         Decl *ContainingDecl);

static bool get_begin_member_decl_of(APValue &Result, ASTContext &C,
                                     MetaActions &Meta, EvalFn Evaluator,
                                     DiagFn Diagnoser, bool AllowInjection,
                                     QualType ResultTy, SourceRange Range,
                                     ArrayRef<Expr *> Args,
                                     Decl *ContainingDecl);

static bool get_next_member_decl_of(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl);

static bool is_structural_type(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool map_decl_to_entity(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool identifier_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool has_identifier(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool operator_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool source_location_of(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool type_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool parent_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_parent(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser,
                       bool AllowInjection, QualType ResultTy,
                       SourceRange Range, ArrayRef<Expr *> Args,
                       Decl *ContainingDecl);

static bool underlying_entity_of(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);


static bool constant_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool object_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool template_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool substitute(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool extract(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_public(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_protected(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl);

static bool is_private(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_virtual(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_pure_virtual(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl);

static bool is_override(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_deleted(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_defaulted(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl);

static bool is_explicit(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_noexcept(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_bit_field(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl);

static bool is_enumerator(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool is_final(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool is_const(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_volatile(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_mutable_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                              EvalFn Evaluator, DiagFn Diagnoser,
                              bool AllowInjection, QualType ResultTy,
                              SourceRange Range, ArrayRef<Expr *> Args,
                              Decl *ContainingDecl);

static bool is_lvalue_reference_qualified(APValue &Result, ASTContext &C,
                                          MetaActions &Meta, EvalFn Evaluator,
                                          DiagFn Diagnoser, bool AllowInjection,
                                          QualType ResultTy, SourceRange Range,
                                          ArrayRef<Expr *> Args,
                                          Decl *ContainingDecl);

static bool is_rvalue_reference_qualified(APValue &Result, ASTContext &C,
                                          MetaActions &Meta, EvalFn Evaluator,
                                          DiagFn Diagnoser, bool AllowInjection,
                                          QualType ResultTy, SourceRange Range,
                                          ArrayRef<Expr *> Args,
                                          Decl *ContainingDecl);

static bool has_static_storage_duration(APValue &Result, ASTContext &C,
                                        MetaActions &Meta, EvalFn Evaluator,
                                        DiagFn Diagnoser, bool AllowInjection,
                                        QualType ResultTy, SourceRange Range,
                                        ArrayRef<Expr *> Args,
                                        Decl *ContainingDecl);

static bool has_thread_storage_duration(APValue &Result, ASTContext &C,
                                        MetaActions &Meta, EvalFn Evaluator,
                                        DiagFn Diagnoser, bool AllowInjection,
                                        QualType ResultTy, SourceRange Range,
                                        ArrayRef<Expr *> Args,
                                        Decl *ContainingDecl);

static bool has_automatic_storage_duration(APValue &Result, ASTContext &C,
                                           MetaActions &Meta, EvalFn Evaluator,
                                           DiagFn Diagnoser,
                                           bool AllowInjection,
                                           QualType ResultTy, SourceRange Range,
                                           ArrayRef<Expr *> Args,
                                           Decl *ContainingDecl);

static bool has_internal_linkage(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_module_linkage(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_external_linkage(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_linkage(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_class_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl);

static bool is_namespace_member(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_nonstatic_data_member(APValue &Result, ASTContext &C,
                                     MetaActions &Meta, EvalFn Evaluator,
                                     DiagFn Diagnoser, bool AllowInjection,
                                     QualType ResultTy, SourceRange Range,
                                     ArrayRef<Expr *> Args,
                                     Decl *ContainingDecl);

static bool is_static_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool is_base(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_data_member_spec(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_namespace(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl);

static bool is_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_variable(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_alias(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl);


// An injected definition can exist in the AST without its synthesized point
// belonging to the active evaluation context ([expr.const.reflect]).
static bool isIncompleteInReflectionContext(ASTContext &C, QualType QT) {
  if (QT->isIncompleteType())
    return true;
  if (const auto *RD = C.getBaseElementType(QT)->getAsCXXRecordDecl())
    return !isReflectionDefinitionVisible(C, RD);
  return false;
}

static bool is_complete_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool is_closure_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl);

static bool has_complete_definition(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl);

static bool is_enumerable_type(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_function_template(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_variable_template(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_class_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                              EvalFn Evaluator, DiagFn Diagnoser,
                              bool AllowInjection, QualType ResultTy,
                              SourceRange Range, ArrayRef<Expr *> Args,
                              Decl *ContainingDecl);

static bool is_alias_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                              EvalFn Evaluator, DiagFn Diagnoser,
                              bool AllowInjection, QualType ResultTy,
                              SourceRange Range, ArrayRef<Expr *> Args,
                              Decl *ContainingDecl);

static bool is_conversion_function_template(APValue &Result, ASTContext &C,
                                            MetaActions &Meta, EvalFn Evaluator,
                                            DiagFn Diagnoser,
                                            bool AllowInjection,
                                            QualType ResultTy,
                                            SourceRange Range,
                                            ArrayRef<Expr *> Args,
                                            Decl *ContainingDecl);

static bool is_operator_function_template(APValue &Result, ASTContext &C,
                                          MetaActions &Meta, EvalFn Evaluator,
                                          DiagFn Diagnoser, bool AllowInjection,
                                          QualType ResultTy, SourceRange Range,
                                          ArrayRef<Expr *> Args,
                                          Decl *ContainingDecl);

static bool is_literal_operator_template(APValue &Result, ASTContext &C,
                                         MetaActions &Meta, EvalFn Evaluator,
                                         DiagFn Diagnoser, bool AllowInjection,
                                         QualType ResultTy, SourceRange Range,
                                         ArrayRef<Expr *> Args,
                                         Decl *ContainingDecl);

static bool is_constructor_template(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl);

static bool is_concept(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_structured_binding(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_value(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_object(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_template_arguments(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_default_member_initializer(APValue &Result, ASTContext &C,
                                           MetaActions &Meta, EvalFn Evaluator,
                                           DiagFn Diagnoser,
                                           bool AllowInjection,
                                           QualType ResultTy, SourceRange Range,
                                           ArrayRef<Expr *> Args,
                                           Decl *ContainingDecl);

static bool is_conversion_function(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_operator_function(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_literal_operator(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_constructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool is_default_constructor(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_copy_constructor(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_move_constructor(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_assignment(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool is_copy_assignment(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_move_assignment(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_destructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool is_special_member_function(APValue &Result, ASTContext &C,
                                       MetaActions &Meta, EvalFn Evaluator,
                                       DiagFn Diagnoser, bool AllowInjection,
                                       QualType ResultTy, SourceRange Range,
                                       ArrayRef<Expr *> Args,
                                       Decl *ContainingDecl);

static bool is_user_provided(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool is_user_declared(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool reflect_result(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool reflect_array_object(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool data_member_spec(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool define_aggregate(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool offset_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool size_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool bit_offset_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool bit_size_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser,
                        bool AllowInjection, QualType ResultTy,
                        SourceRange Range, ArrayRef<Expr *> Args,
                        Decl *ContainingDecl);

static bool alignment_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl);

static bool has_c_language_linkage(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args,
                                   Decl *ContainingDecl);

// -----------------------------------------------------------------------------
// P3096 Metafunction declarations
// -----------------------------------------------------------------------------

static bool get_ith_parameter_of(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_vararg_function(APValue &Result, ASTContext &C,
                              MetaActions &Meta, EvalFn Evaluator,
                              DiagFn Diagnoser, bool AllowInjection,
                              QualType ResultTy, SourceRange Range,
                              ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool has_default_argument(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_explicit_object_parameter(APValue &Result, ASTContext &C,
                                         MetaActions &Meta, EvalFn Evaluator,
                                         DiagFn Diagnoser, bool AllowInjection,
                                         QualType ResultTy, SourceRange Range,
                                         ArrayRef<Expr *> Args,
                                         Decl *ContainingDecl);

static bool is_function_parameter(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool return_type_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool variable_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool get_ith_annotation_of(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_annotation(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

// -----------------------------------------------------------------------------
// =========================
                          // Accessibility API (P3493)
                          // =========================

static bool current_access_context(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool current_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);
static bool current_class(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);
static bool current_namespace(APValue &Result, ASTContext &C,
                              MetaActions &Meta, EvalFn Evaluator,
                              DiagFn Diagnoser, bool AllowInjection,
                              QualType ResultTy, SourceRange Range,
                              ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_accessible(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);


             // ===================================================
             // Other bespoke functions (not proposed at this time)
             // ===================================================

static bool is_access_specified(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool reflect_invoke(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool is_string_literal(APValue &Result, ASTContext &C, MetaActions &Meta,
                              EvalFn Evaluator, DiagFn Diagnoser,
                              bool AllowInjection, QualType ResultTy,
                              SourceRange Range, ArrayRef<Expr *> Args,
                              Decl *ContainingDecl);

// -----------------------------------------------------------------------------
// Metafunction table
//
// Order of entries MUST be kept in sync with order of declarations in the
//   <meta>
// header file.
// -----------------------------------------------------------------------------

// Expression macros
static bool source_text_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool is_binary_operation(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool get_ith_operand_of(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool token_count(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool token_kind_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool operator_of_token(APValue &Result, ASTContext &C,
                              MetaActions &Meta, EvalFn Evaluator,
                              DiagFn Diagnoser, bool AllowInjection,
                              QualType ResultTy, SourceRange Range,
                              ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool identifier_of_token(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool is_constant_expression(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args,
                                   Decl *ContainingDecl);

static bool token_begin_location(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool token_end_location(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool test_expression(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl);

static bool as_lvalue(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool macro_expansion_context(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl);

// This tree has no entity-proxy reflections: nothing to unproxy.
static APValue MaybeUnproxy(ASTContext &, const APValue &RV, bool /*Dealias*/) {
  return RV;
}

static bool declaration_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool forwarding_call_for(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool argument_list_for(APValue &Result, ASTContext &C,
                              MetaActions &Meta, EvalFn Evaluator,
                              DiagFn Diagnoser, bool AllowInjection,
                              QualType ResultTy, SourceRange Range,
                              ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool expand_at_instantiation(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl);

static bool tokens_join(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);
static bool members_gather(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);

static bool tokens_append(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool tokens_subseq(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool tokens_equal(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl);

static bool token_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool tokens_fill(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl);
static bool tokens_materialize(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool punctuator_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool is_declaration_spec(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);

static bool make_override(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool make_noexcept(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool template_parameter_list_for(APValue &Result, ASTContext &C,
                                        MetaActions &Meta, EvalFn Evaluator,
                                        DiagFn Diagnoser, bool AllowInjection,
                                        QualType ResultTy, SourceRange Range,
                                        ArrayRef<Expr *> Args,
                                        Decl *ContainingDecl);

static bool template_argument_list_for(APValue &Result, ASTContext &C,
                                       MetaActions &Meta, EvalFn Evaluator,
                                       DiagFn Diagnoser, bool AllowInjection,
                                       QualType ResultTy, SourceRange Range,
                                       ArrayRef<Expr *> Args,
                                       Decl *ContainingDecl);

static bool get_ith_token(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);

static bool macro_located_error(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl);
static bool macro_located_warning(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl);
static bool macro_located_note(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);
static bool macro_token_role(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl);

static bool is_completion(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);
static bool macro_complete(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl);
static bool macro_recover(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl);
static bool lambda_may_capture(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl);
static bool macro_refers_to(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl);
static bool macro_hover(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser,
                        bool AllowInjection, QualType ResultTy,
                        SourceRange Range, ArrayRef<Expr *> Args,
                        Decl *ContainingDecl);
static bool macro_link(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser,
                       bool AllowInjection, QualType ResultTy,
                       SourceRange Range, ArrayRef<Expr *> Args,
                       Decl *ContainingDecl);
static bool readStringArguments(ASTContext &C, EvalFn Evaluator,
                                SourceRange Range, Expr *LenArg, Expr *DataArg,
                                std::string &Out,
                                size_t MaxLength = ~size_t(0),
                                bool *Exceeded = nullptr);

static constexpr Metafunction Metafunctions[] = {
  // Kind, MinArgs, MaxArgs, Impl

  // non-exposed metafunctions
  { Metafunction::MFRK_metaInfo, 2, 2, get_begin_enumerator_decl_of },
  { Metafunction::MFRK_metaInfo, 2, 2, get_next_enumerator_decl_of },
  { Metafunction::MFRK_metaInfo, 4, 4, get_ith_base_of, true },
  { Metafunction::MFRK_metaInfo, 3, 3, get_ith_template_argument_of },
  { Metafunction::MFRK_metaInfo, 3, 3, get_begin_member_decl_of, true },
  { Metafunction::MFRK_metaInfo, 3, 3, get_next_member_decl_of, true },
  { Metafunction::MFRK_bool, 1, 1, is_structural_type },
  { Metafunction::MFRK_metaInfo, 1, 1, map_decl_to_entity },

  // exposed metafunctions
  { Metafunction::MFRK_spliceFromArg, 5, 5, identifier_of, true },
  { Metafunction::MFRK_bool, 1, 1, has_identifier },
  { Metafunction::MFRK_sizeT, 1, 1, operator_of },
  { Metafunction::MFRK_sourceLoc, 1, 1, source_location_of },
  { Metafunction::MFRK_metaInfo, 2, 2, type_of, true },
  { Metafunction::MFRK_metaInfo, 2, 2, parent_of, true },
  { Metafunction::MFRK_bool, 1, 1, has_parent },
  { Metafunction::MFRK_metaInfo, 2, 2, underlying_entity_of, true },
  { Metafunction::MFRK_metaInfo, 2, 2, object_of, true },
  { Metafunction::MFRK_metaInfo, 2, 2, constant_of, true },
  { Metafunction::MFRK_metaInfo, 1, 1, template_of },
  { Metafunction::MFRK_metaInfo, 5, 5, substitute, true },
  { Metafunction::MFRK_spliceFromArg, 3, 3, extract, true },
  { Metafunction::MFRK_bool, 1, 1, is_public },
  { Metafunction::MFRK_bool, 1, 1, is_protected },
  { Metafunction::MFRK_bool, 1, 1, is_private },
  { Metafunction::MFRK_bool, 1, 1, is_virtual },
  { Metafunction::MFRK_bool, 1, 1, is_pure_virtual },
  { Metafunction::MFRK_bool, 1, 1, is_override },
  { Metafunction::MFRK_bool, 1, 1, is_deleted },
  { Metafunction::MFRK_bool, 1, 1, is_defaulted },
  { Metafunction::MFRK_bool, 1, 1, is_explicit },
  { Metafunction::MFRK_bool, 1, 1, is_noexcept },
  { Metafunction::MFRK_bool, 1, 1, is_bit_field },
  { Metafunction::MFRK_bool, 1, 1, is_enumerator },
  { Metafunction::MFRK_bool, 1, 1, is_final },
  { Metafunction::MFRK_bool, 1, 1, is_const },
  { Metafunction::MFRK_bool, 1, 1, is_volatile },
  { Metafunction::MFRK_bool, 1, 1, is_mutable_member },
  { Metafunction::MFRK_bool, 1, 1, is_lvalue_reference_qualified },
  { Metafunction::MFRK_bool, 1, 1, is_rvalue_reference_qualified },
  { Metafunction::MFRK_bool, 1, 1, has_static_storage_duration },
  { Metafunction::MFRK_bool, 1, 1, has_thread_storage_duration },
  { Metafunction::MFRK_bool, 1, 1, has_automatic_storage_duration },
  { Metafunction::MFRK_bool, 1, 1, has_internal_linkage },
  { Metafunction::MFRK_bool, 1, 1, has_module_linkage },
  { Metafunction::MFRK_bool, 1, 1, has_external_linkage },
  { Metafunction::MFRK_bool, 1, 1, has_linkage },
  { Metafunction::MFRK_bool, 1, 1, is_class_member },
  { Metafunction::MFRK_bool, 1, 1, is_namespace_member },
  { Metafunction::MFRK_bool, 1, 1, is_nonstatic_data_member },
  { Metafunction::MFRK_bool, 1, 1, is_static_member },
  { Metafunction::MFRK_bool, 1, 1, is_base },
  { Metafunction::MFRK_bool, 1, 1, is_data_member_spec },
  { Metafunction::MFRK_bool, 1, 1, is_namespace },
  { Metafunction::MFRK_bool, 1, 1, is_function },
  { Metafunction::MFRK_bool, 1, 1, is_variable },
  { Metafunction::MFRK_bool, 1, 1, is_type },
  { Metafunction::MFRK_bool, 1, 1, is_alias },
  { Metafunction::MFRK_bool, 1, 1, is_complete_type },
  { Metafunction::MFRK_bool, 1, 1, has_complete_definition },
  { Metafunction::MFRK_bool, 1, 1, is_enumerable_type },
  { Metafunction::MFRK_bool, 1, 1, is_template },
  { Metafunction::MFRK_bool, 1, 1, is_function_template },
  { Metafunction::MFRK_bool, 1, 1, is_variable_template },
  { Metafunction::MFRK_bool, 1, 1, is_class_template },
  { Metafunction::MFRK_bool, 1, 1, is_alias_template },
  { Metafunction::MFRK_bool, 1, 1, is_conversion_function_template },
  { Metafunction::MFRK_bool, 1, 1, is_operator_function_template },
  { Metafunction::MFRK_bool, 1, 1, is_literal_operator_template },
  { Metafunction::MFRK_bool, 1, 1, is_constructor_template },
  { Metafunction::MFRK_bool, 1, 1, is_concept },
  { Metafunction::MFRK_bool, 1, 1, is_structured_binding },
  { Metafunction::MFRK_bool, 1, 1, is_value },
  { Metafunction::MFRK_bool, 1, 1, is_object },
  { Metafunction::MFRK_bool, 1, 1, has_template_arguments },
  { Metafunction::MFRK_bool, 1, 1, has_default_member_initializer },
  { Metafunction::MFRK_bool, 1, 1, is_conversion_function },
  { Metafunction::MFRK_bool, 1, 1, is_operator_function },
  { Metafunction::MFRK_bool, 1, 1, is_literal_operator },
  { Metafunction::MFRK_bool, 1, 1, is_constructor },
  { Metafunction::MFRK_bool, 1, 1, is_default_constructor },
  { Metafunction::MFRK_bool, 1, 1, is_copy_constructor },
  { Metafunction::MFRK_bool, 1, 1, is_move_constructor },
  { Metafunction::MFRK_bool, 1, 1, is_assignment },
  { Metafunction::MFRK_bool, 1, 1, is_copy_assignment },
  { Metafunction::MFRK_bool, 1, 1, is_move_assignment },
  { Metafunction::MFRK_bool, 1, 1, is_destructor },
  { Metafunction::MFRK_bool, 1, 1, is_special_member_function },
  { Metafunction::MFRK_bool, 1, 1, is_user_provided },
  { Metafunction::MFRK_bool, 1, 1, is_user_declared },
  { Metafunction::MFRK_metaInfo, 3, 3, reflect_result, true },
  { Metafunction::MFRK_metaInfo, 13, 13, data_member_spec, true },
  { Metafunction::MFRK_metaInfo, 3, 3, define_aggregate },
  { Metafunction::MFRK_spliceFromArg, 2, 2, offset_of },
  { Metafunction::MFRK_sizeT, 1, 1, size_of },
  { Metafunction::MFRK_spliceFromArg, 2, 2, bit_offset_of },
  { Metafunction::MFRK_sizeT, 1, 1, bit_size_of },
  { Metafunction::MFRK_sizeT, 1, 1, alignment_of },
  { Metafunction::MFRK_bool, 1, 1, has_c_language_linkage },

  // P3096 metafunction extensions
  { Metafunction::MFRK_metaInfo, 4, 4, get_ith_parameter_of, true },
  { Metafunction::MFRK_bool, 1, 1, is_vararg_function },
  { Metafunction::MFRK_bool, 1, 1, has_default_argument },
  { Metafunction::MFRK_bool, 1, 1, is_explicit_object_parameter },
  { Metafunction::MFRK_bool, 1, 1, is_function_parameter },
  { Metafunction::MFRK_metaInfo, 2, 2, return_type_of, true },
  { Metafunction::MFRK_metaInfo, 2, 2, variable_of, true },

  // P3394 annotation metafunctions
  { Metafunction::MFRK_metaInfo, 4, 4, get_ith_annotation_of, true },
  { Metafunction::MFRK_bool, 1, 1, is_annotation },


  // P3493 accessibility extensions
  { Metafunction::MFRK_metaInfo, 0, 0, current_access_context },
  // Inside a macro body these describe the invocation point, which is
  // delivered as the macro expansion context.
  { Metafunction::MFRK_metaInfo, 0, 0, current_function,
    /*Throws=*/false, /*WantsMacroExpansionContext=*/true },
  { Metafunction::MFRK_metaInfo, 0, 0, current_class,
    /*Throws=*/false, /*WantsMacroExpansionContext=*/true },
  { Metafunction::MFRK_metaInfo, 0, 0, current_namespace,
    /*Throws=*/false, /*WantsMacroExpansionContext=*/true },
  { Metafunction::MFRK_bool, 4, 4, is_accessible, true },

  // Other bespoke functions (not proposed at this time)
  { Metafunction::MFRK_bool, 1, 1, is_access_specified },
  { Metafunction::MFRK_metaInfo, 5, 5, reflect_invoke },


  { Metafunction::MFRK_bool, 1, 1, is_closure_type },
  { Metafunction::MFRK_bool, 1, 1, is_string_literal },
  { Metafunction::MFRK_metaInfo, 6, 6, reflect_array_object, true },

  // Expression macros
  { Metafunction::MFRK_spliceFromArg, 2, 2, source_text_of },
  { Metafunction::MFRK_bool, 1, 1, is_binary_operation },
  { Metafunction::MFRK_metaInfo, 2, 2, get_ith_operand_of },
  { Metafunction::MFRK_sizeT, 1, 1, token_count },
  { Metafunction::MFRK_token, 2, 2, get_ith_token },
  { Metafunction::MFRK_sizeT, 1, 1, token_kind_of },
  { Metafunction::MFRK_sizeT, 1, 1, operator_of_token },
  { Metafunction::MFRK_spliceFromArg, 3, 3, identifier_of_token },
  { Metafunction::MFRK_bool, 1, 1, is_constant_expression },
  { Metafunction::MFRK_metaInfo, 1, 1, test_expression },
  { Metafunction::MFRK_metaInfo, 1, 1, as_lvalue },
  { Metafunction::MFRK_metaInfo, 0, 0, macro_expansion_context,
    /*Throws=*/false, /*WantsMacroExpansionContext=*/true },
  { Metafunction::MFRK_metaInfo, 6, 6, declaration_of },
  { Metafunction::MFRK_tokenSequence, 3, 3, forwarding_call_for },
  { Metafunction::MFRK_bool, 1, 1, is_declaration_spec },
  { Metafunction::MFRK_metaInfo, 1, 1, make_override },
  { Metafunction::MFRK_metaInfo, 1, 1, make_noexcept },
  { Metafunction::MFRK_tokenSequence, 2, 2, template_parameter_list_for },
  { Metafunction::MFRK_tokenSequence, 1, 1, template_argument_list_for },
  { Metafunction::MFRK_tokenSequence, 2, 2, argument_list_for },
  { Metafunction::MFRK_bool, 0, 0, expand_at_instantiation,
    /*Throws=*/false, /*WantsMacroExpansionContext=*/true },
  { Metafunction::MFRK_sizeT, 1, 1, punctuator_of },
  { Metafunction::MFRK_tokenSequence, 2, 2, tokens_join },
  { Metafunction::MFRK_sizeT, 2, 2, tokens_fill },
  { Metafunction::MFRK_tokenPtr, 1, 1, tokens_materialize },
  { Metafunction::MFRK_sizeT, 6, 6, members_gather },
  { Metafunction::MFRK_tokenSequence, 2, 2, tokens_append },
  { Metafunction::MFRK_tokenSequence, 3, 3, tokens_subseq },
  { Metafunction::MFRK_token, 0, 0, token_type },
  { Metafunction::MFRK_bool, 2, 2, tokens_equal },
  { Metafunction::MFRK_sourceLoc, 1, 1, token_begin_location },
  { Metafunction::MFRK_sourceLoc, 1, 1, token_end_location },
  { Metafunction::MFRK_bool, 8, 9, macro_located_error },
  { Metafunction::MFRK_bool, 8, 9, macro_located_warning },
  { Metafunction::MFRK_bool, 8, 9, macro_located_note },
  { Metafunction::MFRK_bool, 3, 4, macro_token_role },
  { Metafunction::MFRK_bool, 1, 1, is_completion },
  { Metafunction::MFRK_bool, 11, 11, macro_complete },
  { Metafunction::MFRK_bool, 1, 1, macro_recover },
  { Metafunction::MFRK_bool, 0, 0, lambda_may_capture },
  { Metafunction::MFRK_bool, 3, 4, macro_refers_to },
  { Metafunction::MFRK_bool, 3, 4, macro_hover },
  { Metafunction::MFRK_bool, 2, 2, macro_link },
};
constexpr const unsigned NumMetafunctions = sizeof(Metafunctions) /
                                            sizeof(Metafunction);


// -----------------------------------------------------------------------------
// class Metafunction implementation
// -----------------------------------------------------------------------------

bool Metafunction::evaluate(APValue &Result, ASTContext &C,
                            MetaActions &Meta, EvalFn Evaluator,
                            DiagFn Diagnoser, ThrowFn Thrower,
                            bool AllowInjection,
                            QualType ResultTy, SourceRange Range,
                            ArrayRef<Expr *> Args, Decl *ContainingDecl) const {
  Meta.SetThrowCallback(std::move(Thrower));
  bool OwnedFailure = false;
  bool WaitsForInstantiation = false;
  DiagFn OwnedDiagnoser = [&](SourceLocation Loc,
                              unsigned DiagID) -> PartialDiagnostic & {
    // An operand that is only known once the template around it is
    // instantiated is not an invalid one: the call waits for the
    // instantiation, which only the diagnostic itself can tell the caller. It
    // must not become a std::meta::exception, which the caller cannot tell
    // apart from a real failure.
    if (DiagID == diag::metafn_expand_at_instantiation)
      WaitsForInstantiation = true;
    else
      OwnedFailure = true;
    return Diagnoser(Loc, DiagID);
  };
  bool Failed = ImplFn(Result, C, Meta, Evaluator, OwnedDiagnoser,
                       AllowInjection, ResultTy, Range, Args, ContainingDecl);
  if (Failed && Throws && OwnedFailure && !WaitsForInstantiation)
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  return Failed;
}

bool Metafunction::isSafeOnValueDependentExpressions() const {
  return ImplFn == source_text_of || ImplFn == source_location_of ||
         ImplFn == type_of || ImplFn == is_binary_operation ||
         ImplFn == operator_of || ImplFn == get_ith_operand_of;
}

Metafunction::TokenArrayOp Metafunction::getTokenArrayOp() const {
  if (ImplFn == tokens_join)
    return TokenArrayOp::Join;
  if (ImplFn == tokens_fill)
    return TokenArrayOp::Fill;
  return TokenArrayOp::None;
}

bool Metafunction::isMemberGather() const { return ImplFn == members_gather; }

bool Metafunction::isMacroRecover() const { return ImplFn == macro_recover; }

bool Metafunction::Lookup(unsigned ID, const Metafunction *&result) {
  if (ID >= NumMetafunctions)
    return true;

  result = &Metafunctions[ID];
  return false;
}

MacroRecordKind getMacroRecordKind(unsigned DiagID) {
  switch (DiagID) {
  case diag::remark_macro_role:
    return MacroRecordKind::Role;
  case diag::remark_macro_completion:
    return MacroRecordKind::Completion;
  case diag::remark_macro_invocation:
    return MacroRecordKind::Invocation;
  case diag::remark_macro_reference:
    return MacroRecordKind::Reference;
  case diag::remark_macro_hover:
    return MacroRecordKind::Hover;
  case diag::remark_macro_link:
    return MacroRecordKind::Link;
  default:
    return MacroRecordKind::None;
  }
}

bool isExpressionMacroRecordDiag(unsigned DiagID) {
  return getMacroRecordKind(DiagID) != MacroRecordKind::None;
}

std::optional<CharSourceRange> mapRecordRange(const SourceManager &SM,
                                              const LangOptions &LangOpts,
                                              SourceLocation First,
                                              SourceLocation Last) {
  if (First.isInvalid() || Last.isInvalid())
    return std::nullopt;
  // Peel both ends through macro-argument expansions together, one level at
  // a time. At each level both must come from one use of one parameter (the
  // same immediate expansion location). The FileIDs of the argument entries
  // are not compared: one argument's tokens can span several entries.
  while (true) {
    SourceLocation FirstUse, LastUse;
    bool FirstIsArg =
        First.isMacroID() && SM.isMacroArgExpansion(First, &FirstUse);
    bool LastIsArg =
        Last.isMacroID() && SM.isMacroArgExpansion(Last, &LastUse);
    if (FirstIsArg != LastIsArg)
      return std::nullopt;
    if (!FirstIsArg)
      break;
    if (FirstUse != LastUse)
      return std::nullopt;
    First = SM.getImmediateSpellingLoc(First);
    Last = SM.getImmediateSpellingLoc(Last);
  }
  // What is left must be written in a file: not in a macro body, not in
  // scratch space.
  if (!First.isFileID() || !Last.isFileID() ||
      SM.isWrittenInScratchSpace(First) || SM.isWrittenInScratchSpace(Last))
    return std::nullopt;
  FileID FID = SM.getFileID(First);
  if (FID != SM.getFileID(Last) ||
      SM.getFileOffset(Last) < SM.getFileOffset(First))
    return std::nullopt;
  SourceLocation End = Lexer::getLocForEndOfToken(Last, 0, SM, LangOpts);
  if (End.isInvalid())
    return std::nullopt;
  return CharSourceRange::getCharRange(First, End);
}


// -----------------------------------------------------------------------------
// Metafunction helper functions
// -----------------------------------------------------------------------------

static APValue makeBool(ASTContext &C, bool B) {
  return APValue(C.MakeIntValue(B, C.BoolTy));
}

static APValue makeReflection(std::nullptr_t) {
  return APValue(ReflectionKind::Null, nullptr);
}

static APValue makeReflection(QualType QT) {
  return APValue(ReflectionKind::Type, QT.getAsOpaquePtr());
}

static APValue makeReflection(Decl *D) {
  if (isa<NamespaceDecl>(D) || isa<NamespaceAliasDecl>(D) ||
      isa<TranslationUnitDecl>(D))
    return APValue(ReflectionKind::Namespace, D);
  else if (isa<TemplateDecl>(D))
    return APValue(ReflectionKind::Template, D);
  else if (isa<ParmVarDecl>(D))
    return APValue(ReflectionKind::Parameter, D);

  return APValue(ReflectionKind::Declaration, D);
}

static APValue makeReflection(TemplateName TName) {
  return APValue(ReflectionKind::Template, TName.getAsVoidPointer());
}

static APValue makeReflection(CXXBaseSpecifier *Base) {
  return APValue(ReflectionKind::BaseSpecifier, Base);
}

static APValue makeReflection(TagDataMemberSpec *TDMS) {
  return APValue(ReflectionKind::DataMemberSpec, TDMS);
}

static APValue makeReflection(FunctionDeclSpec *FDS) {
  return APValue(ReflectionKind::DeclarationSpec, FDS);
}

static APValue makeReflection(CXX26AnnotationAttr *A) {
  return APValue(ReflectionKind::Annotation, A);
}

static Expr *makeStrLiteral(StringRef Str, ASTContext &C, bool Utf8) {
  QualType ConstCharTy = (Utf8 ? C.Char8Ty : C.CharTy).withConst();

  // Get the type for 'const char[Str.size()]'.
  QualType StrLitTy =
        C.getConstantArrayType(ConstCharTy, llvm::APInt(32, Str.size() + 1),
                               nullptr, ArraySizeModifier::Normal, 0);

  // Create a string literal having type 'const char [Str.size()]'.
  StringLiteralKind SLK = Utf8 ? StringLiteralKind::UTF8 :
                                 StringLiteralKind::Ordinary;
  return StringLiteral::Create(C, Str, SLK, false, StrLitTy, SourceLocation{});
}

static bool SetAndSucceed(APValue &Out, const APValue &Result) {
  Out = Result;
  return false;
}

static TemplateName findTemplateOfDecl(const Decl *D) {
  TemplateDecl *TDecl = nullptr;
  if (const auto *FD = dyn_cast<FunctionDecl>(D)) {
    if (FunctionTemplateSpecializationInfo *Info =
        FD->getTemplateSpecializationInfo())
      TDecl = Info->getTemplate();
  } else if (const auto *VD = dyn_cast<VarDecl>(D)) {
    if (const auto *P = VD->getTemplateInstantiationPattern())
      VD = P;
    TDecl = VD->getDescribedVarTemplate();
  }
  assert(!isa<ClassTemplateSpecializationDecl>(D) &&
         "use findTemplateOfType instead");
  return TDecl ? TemplateName(TDecl) : TemplateName();
}

static TemplateName findTemplateOfType(QualType QT) {
  if (auto *TST = dyn_cast<TemplateSpecializationType>(QT)) {
    TemplateName TName = TST->getTemplateName();
    if (TName.getKind() == TemplateName::QualifiedTemplate)
      TName = TName.getAsQualifiedTemplateName()->getUnderlyingTemplate();
    return TName;
  }

  if (auto *CXXRD = QT->getAsCXXRecordDecl())
    if (auto *CTSD = dyn_cast<ClassTemplateSpecializationDecl>(CXXRD))
      return TemplateName(CTSD->getSpecializedTemplate());

  return TemplateName();
}

static void getTemplateName(std::string &Result, ASTContext &C,
                            TemplateName TName) {
  PrintingPolicy PP = C.getPrintingPolicy();
  {
    llvm::raw_string_ostream NameOut(Result);
    TName.print(NameOut, PP, TemplateName::Qualified::None);
  }
}

static void getDeclName(std::string &Result, ASTContext &C, Decl *D) {
  if (TemplateName TName = findTemplateOfDecl(D); !TName.isNull())
    return getTemplateName(Result, C, TName);

  PrintingPolicy PP = C.getPrintingPolicy();
  {
    llvm::raw_string_ostream NameOut(Result);
    if (auto *ND = dyn_cast<NamedDecl>(D);
        ND && !isa<TemplateParamObjectDecl>(D))
      ND->printName(NameOut, PP);
  }
}

static bool getParameterName(ParmVarDecl *PVD, std::string &Out) {
  // Parameters instantiated from function parameter packs are not considered
  // to have identifiers.
  if (auto STTPT = dyn_cast<SubstTemplateTypeParmType>(PVD->getType());
      STTPT && STTPT->getPackIndex())
    return true;

  unsigned ParamIdx = PVD->getFunctionScopeIndex();

  // The DeclContext of a parameter named in a trailing requires-clause is the
  // translation unit while the clause is parsed, but only a templated function
  // has one and its constraint is evaluated at the satisfaction check, when
  // the parameter belongs to the function (identifier_of, has_identifier and
  // has_default_argument of ^^p were probed there with assertions on).
  FunctionDecl *FD = cast<FunctionDecl>(PVD->getDeclContext());

  // For an instantiated member, instantiating the out-of-line definition
  // REPLACES the parameters on the same FunctionDecl (no redeclaration is
  // added), so walking the instantiation's chain reads whichever
  // redeclaration happened to be instantiated last -- the answer would
  // depend on instantiation state and could differ between translation
  // units reflecting the same entity. The template pattern carries the
  // full declaration chain regardless of instantiation state, so walk
  // that instead. (Skipped when the pattern contains a parameter pack:
  // its parameter list does not line up index-for-index with the
  // instantiation's, and pack-substituted parameters were already
  // filtered above.)
  if (FunctionDecl *Pattern = FD->getTemplateInstantiationPattern();
      Pattern && llvm::none_of(Pattern->parameters(), [&](const ParmVarDecl *P) {
        return P->isParameterPack() && P->getFunctionScopeIndex() <= ParamIdx;
      }))
    FD = Pattern;

  FD = FD->getMostRecentDecl();
  PVD = FD->getParamDecl(ParamIdx);

  bool Consistent = true;
  StringRef FirstNameSeen = PVD->getName();

  while (PVD) {
    FD = cast<FunctionDecl>(PVD->getDeclContext());
    FD = FD->getPreviousDecl();
    if (!FD) {
      Out = FirstNameSeen;
      return true;
    }

    PVD = FD->getParamDecl(ParamIdx);
    assert(PVD);
    if (IdentifierInfo *II = PVD->getIdentifier()) {
      if (FirstNameSeen.empty()) {
        FirstNameSeen = II->getName();
      } else if (II->getName() != FirstNameSeen) {
        Consistent = false;
        break;
      }
    }
  }
  Out = FirstNameSeen;
  return Consistent;
}

static ParmVarDecl *getMostRecentParmVarDecl(ParmVarDecl *PVD) {
  // The DeclContext of a parameter named in a trailing requires-clause is the
  // translation unit while the clause is parsed, but only a templated function
  // has one and its constraint is evaluated at the satisfaction check, when
  // the parameter belongs to the function (identifier_of, has_identifier and
  // has_default_argument of ^^p were probed there with assertions on).
  FunctionDecl *FD = cast<FunctionDecl>(PVD->getDeclContext());
  FD = FD->getMostRecentDecl();
  return FD->getParamDecl(PVD->getFunctionScopeIndex());
}

static NamedDecl *findTypeDecl(QualType QT) {
  // Get the type's declaration.
  NamedDecl *D = nullptr;
  if (auto *TDT = dyn_cast<TypedefType>(QT))
    D = TDT->getDecl();
  else if (auto *UT = dyn_cast<UsingType>(QT))
    D = UT->getDecl();
  else if (auto *TD = QT->getAsTagDecl())
    return TD;
  else if (auto *TT = dyn_cast<TagType>(QT))
    D = TT->getDecl();
  else if (auto *UUTD = dyn_cast<UnresolvedUsingType>(QT))
    D = UUTD->getDecl();
  else if (auto *TS = dyn_cast<TemplateSpecializationType>(QT)) {
    if (auto *CTD = dyn_cast<ClassTemplateDecl>(
          TS->getTemplateName().getAsTemplateDecl())) {
      void *InsertPos;
      D = CTD->findSpecialization(TS->template_arguments(), InsertPos);
    }
  } else if (auto *STTP = dyn_cast<SubstTemplateTypeParmType>(QT))
    D = findTypeDecl(STTP->getReplacementType());
  else if (auto *ICNT = dyn_cast<InjectedClassNameType>(QT))
    D = ICNT->getDecl();
  else if (auto *DTT = dyn_cast<DecltypeType>(QT))
    D = findTypeDecl(DTT->getUnderlyingType());

  return D;
}

/// The NamedDecl a reflection designates, following source_location_of's
/// switch: a declaration, a template, a namespace (not the global one), a
/// parameter, a type with a declaration (findTypeDecl). nullptr otherwise.
static const NamedDecl *getReflectedNamedDecl(const APValue &R) {
  if (!R.isReflection())
    return nullptr;
  switch (R.getReflectionKind()) {
  case ReflectionKind::Type:
    return findTypeDecl(R.getReflectedType());
  case ReflectionKind::Declaration:
    return R.getReflectedDecl();
  case ReflectionKind::Template:
    return R.getReflectedTemplate().getAsTemplateDecl();
  case ReflectionKind::Namespace:
    return dyn_cast_or_null<NamedDecl>(R.getReflectedNamespace());
  case ReflectionKind::Parameter:
    return R.getReflectedParameter();
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Annotation:
  case ReflectionKind::Expression:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Null:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
    return nullptr;
  }
  llvm_unreachable("unknown reflection kind");
}

static bool findTypeDeclLoc(APValue &Result, ASTContext &C, EvalFn Evaluator,
                            QualType ResultTy, QualType QT) {
  // Get the type's declaration.
  NamedDecl *D = const_cast<NamedDecl *>(findTypeDecl(QT));

  SourceLocExpr *SLE =
          new (C) SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct,
                                ResultTy,
                                D ? D->getLocation() : SourceLocation(),
                                SourceLocation(),
                                D ? D->getDeclContext() : nullptr);

  return !Evaluator(Result, SLE, true);
}

static bool findDeclLoc(APValue &Result, ASTContext &C, EvalFn Evaluator,
                        QualType ResultTy, Decl *D) {
  SourceLocExpr *SLE =
          new (C) SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct,
                                ResultTy,
                                D ? D->getLocation() : SourceLocation(),
                                SourceLocation(),
                                D ? D->getDeclContext() : nullptr);
  return !Evaluator(Result, SLE, true);
}

static bool findBaseSpecLoc(APValue &Result, ASTContext &C, EvalFn Evaluator,
                            QualType ResultTy, CXXBaseSpecifier *B) {
  SourceLocExpr *SLE =
          new (C) SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct,
                                ResultTy, B->getBeginLoc(), SourceLocation(),
                                B->getDerived());
  return !Evaluator(Result, SLE, true);
}

static bool findAnnotLoc(APValue &Result, ASTContext &C, EvalFn Evaluator,
                         QualType ResultTy, CXX26AnnotationAttr *A) {
  SourceLocExpr *SLE =
          new (C) SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct,
                                ResultTy, A->getEqLoc(), SourceLocation(),
                                nullptr);
  return !Evaluator(Result, SLE, true);
}

static QualType desugarType(QualType QT, bool UnwrapAliases, bool DropCV,
                            bool DropRefs) {
  bool IsConst = QT.isConstQualified();
  bool IsVolatile = QT.isVolatileQualified();

  while (true) {
    QT = QualType(QT.getTypePtr(), 0);
    if (auto *TDT = dyn_cast<TypedefType>(QT); TDT && UnwrapAliases)
      QT = TDT->desugar();
    else if (auto *UT = dyn_cast<UsingType>(QT); UT && UnwrapAliases)
      QT = UT->desugar();
    else if (auto *TST = dyn_cast<TemplateSpecializationType>(QT);
             TST && UnwrapAliases && TST->isTypeAlias())
      QT = TST->getAliasedType();
    else if (auto *AT = dyn_cast<AutoType>(QT); AT && AT->isDeduced())
      // An undeduced placeholder desugars to itself: stripping it would loop.
      QT = AT->desugar();
    else if (auto *DT = dyn_cast<DecltypeType>(QT))
      // Like AutoType/SubstTemplateTypeParmType below, a 'decltype(expr)'
      // node is structural sugar produced while resolving an alias
      // template's underlying type (e.g. 'iterator_t<R>''s
      // 'decltype(ranges::begin(declval<R&>()))') rather than a named alias
      // the user wrote -- so it's always stripped, not gated behind
      // UnwrapAliases. Left alone, a reflection that dealiases down to an
      // unresolved DecltypeType (whose *canonical* type is perfectly
      // ordinary) can feed back into itself when its own template arguments
      // are queried, since nothing downstream re-desugars it: observed as a
      // genuine non-terminating recursion (issue #188) in the printer
      // walking template_arguments_of() on such a value.
      QT = DT->desugar();
    else if (auto *RT = dyn_cast<ReferenceType>(QT); RT && DropRefs)
      QT = RT->getPointeeType();
    else if (auto *STTP = dyn_cast<SubstTemplateTypeParmType>(QT))
      QT = STTP->getReplacementType();
    else if (auto *RST = dyn_cast<ReflectionSpliceType>(QT))
      QT = RST->desugar();
    else
      break;
  }

  if (!DropCV) {
    if (IsConst)
      QT = QT.withConst();
    if (IsVolatile)
      QT = QT.withVolatile();
  }
  return QT;
}

static bool isTypeAlias(QualType QT) {
  // If it's a TypedefType, it's an alias.
  return QT->isTypedefNameType();
}

static void expandTemplateArgPacks(ArrayRef<TemplateArgument> Args,
                                   SmallVectorImpl<TemplateArgument> &Out) {
  for (const TemplateArgument &Arg : Args)
    if (Arg.getKind() == TemplateArgument::Pack)
      for (const TemplateArgument &TA : Arg.getPackAsArray())
        Out.push_back(TA);
    else
      Out.push_back(Arg);
}

bool getTemplateArgumentsFromType(QualType QT,
                                  SmallVectorImpl<TemplateArgument> &Out) {
  // Obtain the template arguments from the Type* representation
  if (auto asTmplSpecialization = QT->getAs<TemplateSpecializationType>())
    expandTemplateArgPacks(asTmplSpecialization->template_arguments(), Out);
  else if (auto *CTSD = dyn_cast_or_null<ClassTemplateSpecializationDecl>(
        QT->getAsRecordDecl()))
    expandTemplateArgPacks(CTSD->getTemplateArgs().asArray(), Out);
  else
    return true;

  return false;
}

bool getTemplateArgumentsFromDecl(Decl* D,
                                  SmallVectorImpl<TemplateArgument> &Out) {
  if (auto FD = dyn_cast<FunctionDecl>(D)) {
    if (auto templArgs = FD->getTemplateSpecializationArgs()) {
      expandTemplateArgPacks(templArgs->asArray(), Out);
      return false;
    }
  } else if (auto VTSD = dyn_cast<VarTemplateSpecializationDecl>(D)) {
    expandTemplateArgPacks(VTSD->getTemplateArgs().asArray(), Out);
    return false;
  }
  return true;
}

static APValue getNthTemplateArgument(ASTContext &C,
                                      ArrayRef<TemplateArgument> templateArgs,
                                      EvalFn Evaluator, APValue Sentinel,
                                      size_t Idx) {
  if (Idx >= templateArgs.size())
    return Sentinel;

  const auto& templArgument = templateArgs[Idx];
  switch (templArgument.getKind()) {
    case TemplateArgument::Type:
      return makeReflection(templArgument.getAsType());
    case TemplateArgument::Expression: {
      Expr *TExpr = templArgument.getAsExpr();

      APValue ArgResult;
      bool success = Evaluator(ArgResult, TExpr, !TExpr->isLValue());
      assert(success);

      return ArgResult.Lift(TExpr->getType());
    }
    case TemplateArgument::Template: {
      TemplateName TName = templArgument.getAsTemplate();
      if (TName.getKind() == TemplateName::QualifiedTemplate)
        TName = TName.getAsQualifiedTemplateName()->getUnderlyingTemplate();
      return makeReflection(TName);
    } case TemplateArgument::Declaration:
      return makeReflection(templArgument.getAsDecl());
    case TemplateArgument::NullPtr: {
      APValue NullPtrValue((ValueDecl *)nullptr,
                           CharUnits::fromQuantity(C.getTargetNullPointerValue(
                                   templArgument.getNullPtrType())),
                           APValue::NoLValuePath(),
                           /*IsNullPtr=*/true);
      return NullPtrValue.Lift(templArgument.getNullPtrType());
    }
    case TemplateArgument::StructuralValue: {
      APValue SV = templArgument.getAsStructuralValue();
      return SV.Lift(templArgument.getStructuralValueType());
    }
    case TemplateArgument::Integral: {
      APValue IV(templArgument.getAsIntegral());
      return IV.Lift(templArgument.getIntegralType());
    }
    case TemplateArgument::Pack:
      llvm_unreachable("Packs should be expanded before calling this");

    // Could not get a test case to hit one of the below
    case TemplateArgument::Null:
      llvm_unreachable("TemplateArgument::Null not supported");
    case TemplateArgument::TemplateExpansion:
      llvm_unreachable("TemplateArgument::TemplateExpansion not supported");
  }
  llvm_unreachable("Unknown template argument type");
}

static bool isTemplateSpecialization(QualType QT) {
  if (isa<UsingType>(QT) || isa<TypedefType>(QT))
    return false;

  return isa<TemplateSpecializationType>(QT) ||
      isa_and_nonnull<ClassTemplateSpecializationDecl>(
          QT->getAsCXXRecordDecl());
}

static size_t getBitOffsetOfField(ASTContext &C, const FieldDecl *FD) {
  const RecordDecl *Parent = FD->getParent();
  assert(Parent && "no parent for field!");

  const ASTRecordLayout &Layout = C.getASTRecordLayout(Parent);
  return Layout.getFieldOffset(FD->getFieldIndex());
}

static size_t getOffsetOfBase(ASTContext &C, const CXXBaseSpecifier *Base) {
  const CXXRecordDecl *Derived = Base->getDerived();
  assert(Derived && "no parent for field!");

  const ASTRecordLayout &Layout = C.getASTRecordLayout(Derived);

  QualType BaseQT = Base->getType();
  BaseQT = desugarType(BaseQT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                       /*DropRefs=*/false);
  CXXRecordDecl *RD = BaseQT->getAsCXXRecordDecl();
  assert(RD && "base isn't a record type?");

  if (Base->isVirtual())
    return Layout.getVBaseClassOffset(RD).getQuantity();
  else
    return Layout.getBaseClassOffset(RD).getQuantity();
}

static bool ensureDeclared(ASTContext &C, QualType QT, SourceLocation SpecLoc) {
  // Get the type's declaration.
  if (auto *TS = dyn_cast<TemplateSpecializationType>(QT)) {
    if (auto *CTD = dyn_cast<ClassTemplateDecl>(
          TS->getTemplateName().getAsTemplateDecl())) {
      void *InsertPos;
      if (!CTD->findSpecialization(TS->template_arguments(), InsertPos)) {
        ClassTemplateSpecializationDecl *D =
            ClassTemplateSpecializationDecl::Create(
                C, CTD->getTemplatedDecl()->getTagKind(),
                CTD->getDeclContext(), SpecLoc, SpecLoc,  CTD,
                TS->template_arguments(), false, nullptr);
        if (!D)
          return false;

        CTD->AddSpecialization(D, InsertPos);
      }
    }
  }
  return true;
}

/// The declaration through which an entity is a member ([meta.reflection.member.queries]:
/// a friend declaration is not members-of-eligible): the canonical declaration, or
/// the earliest declaration that is not a friend declaration when the first
/// declaration of the entity is a friend declaration ('friend class thread;').
static const Decl *membersOfDeclaration(const Decl *D) {
  const Decl *Canonical = D->getCanonicalDecl();
  if (Canonical->getFriendObjectKind() == Decl::FOK_None)
    return Canonical;
  const Decl *Earliest = nullptr;
  for (const Decl *I = D->getMostRecentDecl(); I; I = I->getPreviousDecl())
    if (I->getFriendObjectKind() == Decl::FOK_None)
      Earliest = I;
  return Earliest ? Earliest : Canonical;
}

static bool isReflectableDecl(MetaActions &Meta, ASTContext &C, Decl *D) {
  assert(D && "null declaration");

  if (D->getDeclContext() != D->getLexicalDeclContext() &&
      isa<CXXRecordDecl>(D->getDeclContext()))
    return false;

  if (D != membersOfDeclaration(D)) {
    Decl *First = nullptr;
    for (Decl *I = D->getMostRecentDecl(); I; I = I->getPreviousDecl())
      if (I->getLexicalDeclContext() == D->getLexicalDeclContext())
        First = I;
    if (D != First)
      return false;
  }

  if (D->isLocalExternDecl())
    return false;

  // std::meta::token_sequence's storage is the compiler's, not a member a
  // program can see.
  if (auto *FD = dyn_cast<FieldDecl>(D); FD && FD->isImplicit() &&
                                         FD->getType()->isTokenSequenceType() &&
                                         C.getCanonicalTagType(FD->getParent())
                                             .getTypePtr()
                                             ->isStdMetaTokenSequenceType())
    return false;

  if (isa<NamespaceAliasDecl>(D))
    return true;

  // The alias and class templates that are synthesized to declare the deduction
  // guides inherited from a base class (C++23 [over.match.class.deduct]) are
  // implementation details, not declarations of the program.
  if (D->isImplicit() && isa<TypeAliasTemplateDecl, ClassTemplateDecl>(D)) {
    const IdentifierInfo *II = cast<NamedDecl>(D)->getIdentifier();
    if (II && II->getName().starts_with("__ctad_"))
      return false;
  }

  if (!isa<VarDecl, FunctionDecl, TypeDecl, FieldDecl, TemplateDecl,
           NamespaceDecl, NamespaceAliasDecl, TranslationUnitDecl,
           UsingShadowDecl>(D))
    return false;

  if (auto *Class = dyn_cast<CXXRecordDecl>(D))
    if (Class->isInjectedClassName() || Class->isLambda())
      return false;

  if (auto *FD = dyn_cast<FunctionDecl>(D)) {
    for (auto *R = FD->getMostRecentDecl(); R; R = R->getPreviousDecl()) {
      if (!R->getReturnType()->isUndeducedType() &&
          Meta.HasSatisfiedConstraints(R))
        return true;
    }
    return false;
  }

  if (isa<ClassTemplateSpecializationDecl, VarTemplateSpecializationDecl>(D))
    return false;

  return membersOfDeclaration(D) == D;
}

/// The first declaration lexically in a block of a namespace whose semantic
/// context is that block: a declaration written in the block that belongs to
/// another context (e.g., a specialization declared in 'std' for a template of
/// an inline namespace) is reached through the semantic context instead.
static Decl *firstDeclInOwnContext(DeclContext *DC) {
  Decl *D = DC->decls_empty() ? nullptr : *DC->decls_begin();
  while (D && D->getDeclContext() != DC)
    D = D->getNextDeclInContext();
  return D;
}

/// Filter non-reflectable members.
static Decl *findIterableMember(MetaActions &Meta, ASTContext &C, Decl *D,
                                bool Inclusive) {
  if (!D)
    return D;

  if (Inclusive) {
    if (isReflectableDecl(Meta, C, D))
      return D;

    // Handle the case where the first Decl is a LinkageSpecDecl.
    if (auto *LSDecl = dyn_cast_or_null<LinkageSpecDecl>(D)) {
      Decl *RecD = findIterableMember(Meta, C, *LSDecl->decls_begin(), true);
      if (RecD) return RecD;
    }
  }

  do {
    DeclContext *DC = D->getDeclContext();  // note: SemanticDC

    if (DC != D->getLexicalDeclContext() && isa<CXXRecordDecl>(DC) &&
        D->getLexicalDeclContext()->isFileContext())
      DC = D->getLexicalDeclContext();

    if (D->getLexicalDeclContext() == DC) {
      // Get the next declaration in the DeclContext.
      //
      // Explicit specializations of templates are created with the DeclContext
      // of the template from which they're instantiated, but they end up in the
      // DeclContext within which they're declared. We therefore skip over any
      // declarations whose DeclContext is different from the previous Decl;
      // otherwise, we may inadvertently break the chain of redeclarations in
      // difficult to predit ways.
      do {
        D = D->getNextDeclInContext();
      } while (D && D->getDeclContext() != DC);

      // In the case of namespaces, walk the redeclaration chain.
      if (auto *NSDecl = dyn_cast<NamespaceDecl>(DC)) {
        while (!D && NSDecl) {
          NSDecl = NSDecl->getPreviousDecl();
          D = NSDecl ? firstDeclInOwnContext(NSDecl) : nullptr;
        }

        if (!D) {
          auto *Canonical = cast<NamespaceDecl>(DC->getPrimaryContext());
          D = Canonical->getLastMultDCSemaDecl();
        }
      }
    } else {
      D = D->getPrevMultDCDeclInSemaContext();
    }

    // We need to recursively descend into LinkageSpecDecls to iterate over the
    // members declared therein (e.g., `extern "C"` blocks).
    if (auto *LSDecl = dyn_cast_or_null<LinkageSpecDecl>(D)) {
      Decl *RecD = findIterableMember(Meta, C, *LSDecl->decls_begin(), true);
      if (RecD) return RecD;
    }

    // Pop back out of a recursively entered LinkageSpecDecl.
    if (!D && isa<LinkageSpecDecl>(DC))
      return findIterableMember(Meta, C, cast<Decl>(DC), false);
  } while (D && !isReflectableDecl(Meta, C, D));

  return D;
}

unsigned parentOf(APValue &Result, Decl *D) {
  if (!D)
    return diag::metafn_parent_of_undeclared;

  if (auto *FD = dyn_cast<FunctionDecl>(D); FD && FD->isExternC())
    return diag::metafn_parent_of_extern_c;
  else if (auto *VD = dyn_cast<VarDecl>(D); VD && VD->isExternC())
    return diag::metafn_parent_of_extern_c;

  auto *DC = D->getDeclContext();
  while (DC && !isa<NamespaceDecl>(DC) && !isa<RecordDecl>(DC) &&
               !isa<FunctionDecl>(DC) && !isa<TranslationUnitDecl>(DC) &&
               !isa<EnumDecl>(DC))
    DC = DC->getParent();

  assert(DC);
  if (auto *RD = dyn_cast<TagDecl>(DC))
    return SetAndSucceed(Result,
                         makeReflection(RD->getASTContext().getCanonicalTagType(RD)));

  return SetAndSucceed(Result, makeReflection(cast<Decl>(DC)->getCanonicalDecl()));
}

bool isSpecialMember(FunctionDecl *FD) {
  bool IsSpecial = false;
  if (const auto *MD = dyn_cast<CXXMethodDecl>(FD)) {
    IsSpecial = (isa<CXXDestructorDecl>(MD) ||
                 MD->isCopyAssignmentOperator() ||
                 MD->isMoveAssignmentOperator());

    if (auto *CtorD = dyn_cast<CXXConstructorDecl>(MD))
      IsSpecial = IsSpecial || (CtorD->isDefaultConstructor() ||
                                CtorD->isCopyConstructor() ||
                                CtorD->isMoveConstructor());
  }
  return IsSpecial;
}

static bool isFunctionOrMethodNoexcept(const QualType QT) {
  const Type* T = QT.getTypePtr();

  if (T->isFunctionProtoType()) {
    // This covers (virtual) methods & functions
    const auto *FPT = T->getAs<FunctionProtoType>();
    switch (FPT->getExceptionSpecType()) {
      case EST_BasicNoexcept:
      case EST_NoexceptTrue:
        return true;
      default:
        return false;
    }
  }

  return false;
}

static bool isConstQualifiedType(QualType QT) {
  bool result = QT.isConstQualified();
  // getAs, not dyn_cast: attributes on a function declarator (e.g.
  // [[clang::lifetimebound]] on the implicit object parameter) wrap the
  // FunctionProtoType in AttributedType sugar that dyn_cast cannot see
  // through, silently dropping the method qualifiers.
  if (const auto *FPT = QT->getAs<FunctionProtoType>())
    result |= FPT->isConst();

  return result;
}

static bool isVolatileQualifiedType(QualType QT) {
  bool result = QT.isVolatileQualified();
  if (const auto *FPT = QT->getAs<FunctionProtoType>())
    result |= FPT->isVolatile();

  return result;
}

// Whether a value can be represented as a template argument (e.g. no pointers
// to string literals), as reflect_constant and reflect_constant_array require.
static bool isValidTemplateArgument(ASTContext &C, SourceRange Range,
                                    QualType Ty, const APValue &V) {
  Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(), Ty, VK_PRValue);
  Expr *CE = ConstantExpr::Create(C, OVE, V);
  OVE = new (C) OpaqueValueExpr(Range.getBegin(), Ty, VK_PRValue, OK_Ordinary,
                                CE);
  Expr::EvalResult Discarded;
  return OVE->EvaluateAsConstantExpr(
      Discarded, C, Ty->isRecordType()
                        ? ConstantExprKind::ClassTemplateArgument
                        : ConstantExprKind::NonClassTemplateArgument);
}

QualType ComputeResultType(QualType ExprTy, const APValue &V) {
  SplitQualType SQT;

  if (V.isLValue() && !ExprTy->isPointerType() &&
      !V.getLValueBase().isNull()) {
    SQT = V.getLValueBase().getType().split();

    for (auto p = V.getLValuePath().begin();
         p != V.getLValuePath().end(); ++p) {
      const Decl *D = p->getAsBaseOrMember().getPointer();
      if (D) {  // base or member case
        if (auto *VD = dyn_cast<FieldDecl>(D)) {
          QualType QT = VD->getType();
          SQT.Ty = QT.getTypePtr();

          if (QT.isConstQualified()) SQT.Quals.addConst();
          if (QT.isVolatileQualified()) SQT.Quals.addVolatile();

          continue;
        } else if (auto *TD = dyn_cast<CXXRecordDecl>(D)) {
          SQT.Ty = TD->getASTContext().getCanonicalTagType(TD).getTypePtr();
          continue;
        }

        llvm_unreachable("unknown lvalue path kind");
      } else { // array case
        QualType QT = SQT.Ty->getAsArrayTypeUnsafe()->getElementType();
        SQT.Ty = QT.getTypePtr();
        if (QT.isConstQualified()) SQT.Quals.addConst();
        if (QT.isVolatileQualified()) SQT.Quals.addVolatile();
      }
    }
    return QualType(SQT.Ty, SQT.Quals.getAsOpaqueValue());
  }
  return desugarType(ExprTy, /*UnwrapAliases=*/true,
                     /*DropCV=*/!ExprTy->isRecordType(),
                     /*DropRefs=*/true);
}

// -----------------------------------------------------------------------------
// Diagnostic helper function
// -----------------------------------------------------------------------------

StringRef DescriptionOf(APValue RV, bool Granular = true) {
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
    return "a null reflection";
  case ReflectionKind::Type:
    if (isTypeAlias(RV.getReflectedType())) return "type alias";
    else return "a type";
  case ReflectionKind::Object:
    return "an object";
  case ReflectionKind::Value:
    return "a value";
  case ReflectionKind::Declaration: {
    ValueDecl *D = RV.getReflectedDecl();

    switch (D->getDeclName().getNameKind()) {
    case DeclarationName::CXXConstructorName:
      return "a constructor";
    case DeclarationName::CXXDestructorName:
      return "a destructor";
    case DeclarationName::CXXConversionFunctionName:
      return "a conversion function";
    case DeclarationName::CXXOperatorName:
      return "an operator function";
    case DeclarationName::CXXLiteralOperatorName:
      return "a literal operator";
    default:
      break;
    }
    if (auto *FD = dyn_cast<FieldDecl>(D)) {
      if (FD->isUnnamedBitField()) return "an unnamed bit-field";
      else if (FD->isBitField()) return "a bit-field";
      return "a non-static data member";
    }
    else if (isa<ParmVarDecl>(D)) return "function parameter";
    else if (isa<VarDecl>(D)) return "a variable";
    else if (isa<BindingDecl>(D)) return "a structured binding";
    else if (isa<FunctionDecl>(D)) return "a function";
    else if (isa<EnumConstantDecl>(D)) return "a enumerator";
    llvm_unreachable("unhandled declaration kind");
  }
  case ReflectionKind::Template: {
    TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();

    switch (TD->getDeclName().getNameKind()) {
    case DeclarationName::CXXConstructorName:
      return "a constructor template";
    case DeclarationName::CXXDestructorName:
      return "a destructor template";
    case DeclarationName::CXXConversionFunctionName:
      return "a conversion function template";
    case DeclarationName::CXXOperatorName:
      return "an operator function template";
    case DeclarationName::CXXLiteralOperatorName:
      return "a literal operator template";
    default:
      break;
    }
    if (isa<FunctionTemplateDecl>(TD)) return "a function template";
    else if (isa<ClassTemplateDecl>(TD)) return "a class template";
    else if (isa<TypeAliasTemplateDecl>(TD)) return "an alias template";
    else if (isa<VarTemplateDecl>(TD)) return "a variable template";
    else if (isa<ConceptDecl>(TD)) return "a concept";
    else if (isa<BuiltinTemplateDecl>(TD)) return "a builtin template";
    else if (isa<TemplateTemplateParmDecl>(TD))
      return "a template template parameter";
    return "a template";
  }
  case ReflectionKind::Namespace: {
    Decl *D = RV.getReflectedNamespace();
    if (isa<TranslationUnitDecl>(D)) return "the global namespace";
    else if (isa<NamespaceAliasDecl>(D)) return "a namespace alias";
    else if (isa<NamespaceDecl>(D)) return "a namespace";
    llvm_unreachable("unhandled namespace kind");
  }
  case ReflectionKind::BaseSpecifier: {
    return "a base class specifier";
  }
  case ReflectionKind::Parameter: {
    return "a parameter";
  }
  case ReflectionKind::DataMemberSpec: {
    return "a description of a non-static data member";
  }
  case ReflectionKind::DeclarationSpec: {
    return "a declaration description";
  }
  case ReflectionKind::Annotation: {
    return "an annotation";
  }
  case ReflectionKind::Expression: {
    return "an expression";
  }
  }
  llvm_unreachable("unknown reflection kind");
}

bool DiagnoseReflectionKind(DiagFn Diagnoser, SourceRange Range,
                            StringRef Expected, StringRef Instead = "") {
  if (!Instead.empty())
    Diagnoser(Range.getBegin(),
              diag::metafn_expected_reflection_of_but_got)
        << Expected << Instead << Range;
  else
    Diagnoser(Range.getBegin(), diag::metafn_expected_reflection_of)
        << Expected << Range;

  return true;
}

// -----------------------------------------------------------------------------
// Metafunction implementations
// -----------------------------------------------------------------------------

bool get_begin_enumerator_decl_of(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    // The enumeration is the one that dealias(type_enum) represents.
    QualType QT = desugarType(RV.getReflectedType(), /*UnwrapAliases=*/true,
                              /*DropCV=*/true, /*DropRefs=*/false);
    Decl *D = findTypeDecl(QT);

    if (auto enumDecl = dyn_cast_or_null<EnumDecl>(D)) {
      if (auto itr = enumDecl->enumerator_begin();
          itr != enumDecl->enumerator_end()) {
        return SetAndSucceed(Result, makeReflection(*itr));
      }
      return SetAndSucceed(Result, Sentinel);
    }
    return DiagnoseReflectionKind(Diagnoser, Range, "an enum type");
  }
  case ReflectionKind::Null:
  case ReflectionKind::Declaration:
  case ReflectionKind::Template:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation: {
    return DiagnoseReflectionKind(Diagnoser, Range, "an enum type",
                                  DescriptionOf(RV));
  }
  }
  llvm_unreachable("unknown reflection kind");
}

bool get_next_enumerator_decl_of(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Declaration: {
    Decl *currEnumConstDecl = RV.getReflectedDecl();
    if(auto nextEnumConstDecl = currEnumConstDecl->getNextDeclInContext()) {
      return SetAndSucceed(Result, makeReflection(nextEnumConstDecl));
    }
    return SetAndSucceed(Result, Sentinel);
  }
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Template:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation: {
    llvm_unreachable("should have failed in 'get_begin_enumerator_decl_of'");
  }
  }
  llvm_unreachable("unknown reflection kind");
}

bool get_ith_base_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  APValue Idx;
  if (!Evaluator(Idx, Args[2], true))
    return true;
  size_t idx = Idx.getInt().getExtValue();

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();
    QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                     /*DropRefs=*/false);

    Decl *typeDecl = findTypeDecl(QT);

    if (auto cxxRecordDecl = dyn_cast_or_null<CXXRecordDecl>(typeDecl)) {
      // A class that is currently being defined is incomplete, but its bases
      // are already known (the base-clause precedes the member-specification),
      // so base introspection is allowed mid-definition in C++29 (token
      // sequence injection, P4380). Do not (re-)instantiate it in that case:
      // it is already being instantiated, and instantiating its member
      // definitions requires the complete type. A type incomplete for any
      // other reason cannot be introspected.
      bool BeingDefined =
          C.getLangOpts().CPlusPlus29 && cxxRecordDecl->isBeingDefined();
      if (!BeingDefined) {
        Meta.EnsureInstantiated(typeDecl, Range);
        if (isIncompleteInReflectionContext(C, RV.getReflectedType()))
          return Diagnoser(Range.getBegin(),
                           diag::metafn_cannot_introspect_type)
              << 0 << 0 << Range;
      }

      auto numBases = cxxRecordDecl->getNumBases();
      if (idx >= numBases)
        return SetAndSucceed(Result, Sentinel);

      // the unqualified base class
      CXXBaseSpecifier *baseClassItr = cxxRecordDecl->bases_begin() + idx;
      return SetAndSucceed(Result, makeReflection(baseClassItr));
    }
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  }
  case ReflectionKind::Null:
  case ReflectionKind::Declaration:
  case ReflectionKind::Template:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return DiagnoseReflectionKind(Diagnoser, Range, "a class type",
                                  DescriptionOf(RV));
  }
  llvm_unreachable("unknown reflection kind");
}

bool get_ith_template_argument_of(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  APValue Idx;
  if (!Evaluator(Idx, Args[2], true))
    return true;
  size_t idx = Idx.getInt().getExtValue();

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    SmallVector<TemplateArgument, 4> TArgs;
    if (getTemplateArgumentsFromType(RV.getReflectedType(), TArgs))
      return DiagnoseReflectionKind(Diagnoser, Range,
                                    "a template specialization");

    APValue R = getNthTemplateArgument(C, TArgs, Evaluator, Sentinel, idx);
    if (R.isReflectedDecl())
      R = APValue(APValue::LValueBase{R.getReflectedDecl()}, CharUnits::Zero(),
                  {}, false, false).Lift(QualType{});
    return SetAndSucceed(Result, R);
  }
  case ReflectionKind::Declaration: {
    SmallVector<TemplateArgument, 4> TArgs;
    if (getTemplateArgumentsFromDecl(RV.getReflectedDecl(), TArgs))
      return DiagnoseReflectionKind(Diagnoser, Range,
                                    "a template specialization");
    APValue R = getNthTemplateArgument(C, TArgs, Evaluator, Sentinel, idx);
    if (R.isReflectedDecl() && !isa<FunctionDecl>(R.getReflectedDecl()))
      R = APValue(APValue::LValueBase{R.getReflectedDecl()}, CharUnits::Zero(),
                  {}, false, false).Lift(QualType{});
    return SetAndSucceed(Result, R);
  }
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return DiagnoseReflectionKind(Diagnoser, Range, "a template specialization",
                                  DescriptionOf(RV));
  }
  llvm_unreachable("unknown reflection kind");
}

bool get_begin_member_decl_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                              EvalFn Evaluator, DiagFn Diagnoser,
                              bool AllowInjection, QualType ResultTy,
                              SourceRange Range, ArrayRef<Expr *> Args,
                              Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);

  assert(Args[0]->getType()->isReflectionType());
  APValue RV;
  if (!Evaluator(RV, Args[0], true)) {
    return true;
  }

  assert(Args[1]->getType()->isReflectionType());
  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
  {
    QualType QT = RV.getReflectedType();
    if (isTypeAlias(QT))
      QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                       /*DropRefs=*/false);

    if (isa<EnumType>(QT))
      return Meta.ThrowMetaException(Range.getBegin(),
                                     "invalid reflection operand");

    ensureDeclared(C, QT, Range.getBegin());
    Decl *typeDecl = findTypeDecl(QT);
    if (!typeDecl)
      return Meta.ThrowMetaException(Range.getBegin(),
                                     "invalid reflection operand");

    // A class that is currently being defined (e.g. when 'members_of' is called
    // from a consteval block within the class's member-specification) is
    // incomplete. In C++29 (token sequence injection, P4380) the members
    // declared so far can be introspected so that members can be injected
    // conditioned on the members already present; a type that is incomplete
    // for any other reason is ill-formed. Such a class is neither (re-)
    // instantiated -- it is already being instantiated, and instantiating its
    // member definitions requires the complete type -- nor given its implicit
    // special members, which depend on the complete member-specification.
    bool BeingDefined = false;
    if (C.getLangOpts().CPlusPlus29)
      if (auto *TD = dyn_cast<TagDecl>(typeDecl); TD && TD->isBeingDefined())
        BeingDefined = true;

    if (!BeingDefined) {
      if (!Meta.EnsureInstantiated(typeDecl, Range))
        return true;

      if (isIncompleteInReflectionContext(C, QT))
        return Meta.ThrowMetaException(Range.getBegin(),
                                       "invalid reflection operand");
      // NOTE(CXX26): Uncomment to allow 'members_of' within member
      // specification.

      if (auto *CXXRD = dyn_cast<CXXRecordDecl>(typeDecl))
        Meta.EnsureDeclarationOfImplicitMembers(CXXRD);
    }

    DeclContext *declContext = dyn_cast<DeclContext>(typeDecl);
    assert(declContext && "no DeclContext?");

    Decl* beginMember = findIterableMember(Meta, C, *declContext->decls_begin(),
                                           true);
    if (!beginMember)
      return SetAndSucceed(Result, Sentinel);
    return SetAndSucceed(Result,
                         APValue(ReflectionKind::Declaration, beginMember));
  }
  case ReflectionKind::Namespace: {
    Decl *NS = RV.getReflectedNamespace();
    if (auto *A = dyn_cast<NamespaceAliasDecl>(NS))
      NS = A->getNamespace();

    DeclContext *DC = cast<DeclContext>(NS->getMostRecentDecl());

    // The blocks of the namespace are walked backwards by findIterableMember;
    // start at the first member declared in the most recent block, or hop back.
    Decl *First = firstDeclInOwnContext(DC);
    if (!First)
      if (auto *NSDecl = dyn_cast<NamespaceDecl>(DC))
        while (!First && NSDecl->getPreviousDecl()) {
          NSDecl = NSDecl->getPreviousDecl();
          First  = firstDeclInOwnContext(NSDecl);
        }
    if (!First)
      First = cast<NamespaceDecl>(DC->getPrimaryContext())
                  ->getLastMultDCSemaDecl();
    Decl *beginMember = findIterableMember(Meta, C, First, true);
    if (!beginMember)
      return SetAndSucceed(Result, Sentinel);
    return SetAndSucceed(Result,
                         APValue(ReflectionKind::Declaration, beginMember));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Declaration:
  case ReflectionKind::Parameter:
  case ReflectionKind::Template:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  }
  llvm_unreachable("unknown reflection kind");
}

bool get_next_member_decl_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);

  assert(Args[0]->getType()->isReflectionType());
  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  assert(Args[1]->getType()->isReflectionType());

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  if (Decl *Next = findIterableMember(Meta, C, RV.getReflectedDecl(), false))
    return SetAndSucceed(Result, APValue(ReflectionKind::Declaration, Next));
  return SetAndSucceed(Result, Sentinel);
}

bool is_structural_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  auto result = false;
  if (RV.isReflectedType()) {
    // If this is a declared type with a reachable definition, ensure that the
    // type is instantiated.
    const QualType QT = RV.getReflectedType();
    // (An alias has no definition to instantiate, but its type has.)
    if (Decl *typeDecl = findTypeDecl(
            desugarType(C.getBaseElementType(QT), /*UnwrapAliases=*/true,
                        /*DropCV=*/true, /*DropRefs=*/false)))
      Meta.EnsureInstantiated(typeDecl, Range);

    const auto *RD = C.getBaseElementType(QT)->getAsCXXRecordDecl();
    result = (!RD || RD->hasDefinition()) && QT->isStructuralType();
  }

  return SetAndSucceed(Result, makeBool(C, result));
}

bool map_decl_to_entity(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  Decl *D = RV.getReflectedDecl();

  if (auto *TyDecl = dyn_cast<TypeDecl>(D)) {
    QualType QT = C.getTypeDeclType(TyDecl);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  return SetAndSucceed(Result, makeReflection(D));
}


// -----------------------------------------------------------------------------
// Expression macros
// -----------------------------------------------------------------------------

/// Strip the implicit conversions wrapped around an operand of a binary
/// operation, giving back the operand as written. Temporaries bound by a
/// CXXBindTemporaryExpr are kept: that node owns the destructor call.
static Expr *operandAsWritten(Expr *E) {
  while (true) {
    if (auto *ICE = dyn_cast<ImplicitCastExpr>(E))
      E = ICE->getSubExprAsWritten();
    else if (auto *MTE = dyn_cast<MaterializeTemporaryExpr>(E))
      E = MTE->getSubExpr();
    else if (auto *CE = dyn_cast<CXXConstructExpr>(E);
             CE && !isa<CXXTemporaryObjectExpr>(CE) && CE->getNumArgs() == 1 &&
             CE->getConstructor()->isCopyOrMoveConstructor())
      E = CE->getArg(0);
    else
      return E;
  }
}

/// If \p E applies a binary operator (built-in, overloaded, or rewritten),
/// report the operator and the operands as written.
static bool decomposeBinaryOperation(Expr *E, OverloadedOperatorKind &OO,
                                     Expr *&LHS, Expr *&RHS) {
  E = E->IgnoreParenImpCasts();
  if (auto *BO = dyn_cast<BinaryOperator>(E)) {
    OO = BinaryOperator::getOverloadedOperator(BO->getOpcode());
    LHS = BO->getLHS();
    RHS = BO->getRHS();
  } else if (auto *OC = dyn_cast<CXXOperatorCallExpr>(E)) {
    if (OC->getNumArgs() != 2 || !OC->isInfixBinaryOp())
      return false;
    OO = OC->getOperator();
    LHS = OC->getArg(0);
    RHS = OC->getArg(1);
  } else if (auto *RBO = dyn_cast<CXXRewrittenBinaryOperator>(E)) {
    CXXRewrittenBinaryOperator::DecomposedForm DF = RBO->getDecomposedForm();
    OO = BinaryOperator::getOverloadedOperator(DF.Opcode);
    LHS = const_cast<Expr *>(DF.LHS);
    RHS = const_cast<Expr *>(DF.RHS);
  } else {
    return false;
  }
  if (OO == OO_None)
    return false;
  LHS = operandAsWritten(LHS);
  RHS = operandAsWritten(RHS);
  return true;
}

bool source_text_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                    Decl *ContainingDecl) {
  assert(Args[1]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[1], true))
    return true;
  if (!RV.isReflectedExpression())
    return DiagnoseReflectionKind(Diagnoser, Range, "an expression",
                                  DescriptionOf(RV));

  const Expr *E = RV.getReflectedExpression();
  bool Invalid = false;
  StringRef Text = Lexer::getSourceText(
      CharSourceRange::getTokenRange(E->getSourceRange()),
      C.getSourceManager(), C.getLangOpts(), &Invalid);
  if (Invalid)
    Text = "";

  Expr *StrLit = makeStrLiteral(Text, C, /*Utf8=*/false);
  APValue::LValuePathEntry Path[1] = {APValue::LValuePathEntry::ArrayIndex(0)};
  return SetAndSucceed(Result,
                       APValue(StrLit, CharUnits::Zero(), Path, false));
}

bool is_binary_operation(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  OverloadedOperatorKind OO;
  Expr *LHS, *RHS;
  bool Is = RV.isReflectedExpression() &&
            decomposeBinaryOperation(RV.getReflectedExpression(), OO, LHS, RHS);
  return SetAndSucceed(Result, makeBool(C, Is));
}

bool get_ith_operand_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  APValue Idx;
  if (!Evaluator(Idx, Args[1], true))
    return true;

  OverloadedOperatorKind OO;
  Expr *LHS, *RHS;
  if (!RV.isReflectedExpression() ||
      !decomposeBinaryOperation(RV.getReflectedExpression(), OO, LHS, RHS))
    return DiagnoseReflectionKind(Diagnoser, Range, "a binary operation",
                                  DescriptionOf(RV));

  Expr *Operand = Idx.getInt().getZExtValue() == 0 ? LHS : RHS;
  return SetAndSucceed(Result, APValue(ReflectionKind::Expression, Operand));
}

bool token_count(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(ResultTy == C.getSizeType());

  APValue TS;
  if (!Evaluator(TS, Args[0], true))
    return true;
  if (!TS.isTokenSequence())
    return DiagnoseReflectionKind(Diagnoser, Range, "a token sequence");

  return SetAndSucceed(Result, APValue(C.MakeIntValue(
                                   TS.getTokenSequence().size(),
                                   C.getSizeType())));
}

// Evaluate Args[0] as a token sequence; if it is exactly one token, put it in
// Tok (annotation tokens included). Returns false on evaluation failure.
static bool getSingleToken(EvalFn Evaluator, Expr *Arg,
                           std::optional<Token> &Tok) {
  APValue TS;
  if (!Evaluator(TS, Arg, true))
    return false;
  if (TS.isTokenSequence() && TS.getTokenSequence().size() == 1)
    Tok = TS.getTokenSequence()[0];
  return true;
}

static SourceLocation getTokenSpellingEndLoc(const Token &Tok,
                                            const ASTContext &C) {
  SourceLocation Begin = Tok.getLocation();
  if (Tok.isAnnotation() || Begin.isInvalid())
    return Begin;

  unsigned Length = Tok.getLength();
  if (!Length) {
    // PropertiesBase.td deliberately serializes non-literal token lengths as
    // zero. Recover exact identifier, keyword, and punctuator spellings from
    // the source manager when possible (including UCNs and digraphs), then
    // fall back to their canonical spelling if the buffer is unavailable.
    bool HasRecoverableSpelling =
        Tok.is(tok::identifier) || tok::getKeywordSpelling(Tok.getKind()) ||
        tok::getPunctuatorSpelling(Tok.getKind());
    if (HasRecoverableSpelling) {
      bool Invalid = false;
      std::string Spelling =
          Lexer::getSpelling(Tok, C.getSourceManager(), C.getLangOpts(),
                             &Invalid);
      if (!Invalid)
        Length = Spelling.size();
    }
    if (!Length) {
      if (Tok.is(tok::identifier))
        Length = Tok.getIdentifierInfo()->getLength();
      else if (const char *Spelling = tok::getKeywordSpelling(Tok.getKind()))
        Length = StringRef(Spelling).size();
      else if (const char *Spelling = tok::getPunctuatorSpelling(Tok.getKind()))
        Length = StringRef(Spelling).size();
    }
  }
  return Length ? Begin.getLocWithOffset(Length) : Begin;
}

static bool token_location(APValue &Result, ASTContext &C,
                           EvalFn Evaluator, QualType ResultTy,
                           ArrayRef<Expr *> Args, bool End) {
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[0], Tok))
    return true;

  SourceLocation Loc;
  if (Tok)
    Loc = End ? getTokenSpellingEndLoc(*Tok, C) : Tok->getLocation();

  // SourceLocExpr's invalid-location path yields source_location{} (zero
  // line/column and an empty file name), which is the defined result for a
  // synthesized token or an operand that is not a single token.
  auto *SLE = new (C) SourceLocExpr(C, SourceLocIdentKind::SourceLocStruct,
                                   ResultTy, Loc, SourceLocation(), nullptr);
  return !Evaluator(Result, SLE, true);
}

static bool token_begin_location(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  return token_location(Result, C, Evaluator, ResultTy, Args, false);
}

static bool token_end_location(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  return token_location(Result, C, Evaluator, ResultTy, Args, true);
}

static std::optional<Token> tokenFromValue(const APValue &Value) {
  if (!Value.isTokenSequence() || Value.getTokenSequence().size() != 1)
    return std::nullopt;
  return Value.getTokenSequence()[0];
}

static bool isUsableFileLoc(SourceLocation Loc, const SourceManager &SM) {
  return Loc.isValid() && !Loc.isMacroID() &&
         !SM.isWrittenInScratchSpace(Loc);
}

static std::optional<FixItHint>
makeMacroDiagnosticFixIt(uint64_t Operation, const APValue &FirstValue,
                         const APValue &LastValue, StringRef Replacement,
                         ASTContext &C) {
  std::optional<Token> First = tokenFromValue(FirstValue);
  if (!First)
    return std::nullopt;

  const SourceManager &SM = C.getSourceManager();
  SourceLocation Begin = First->getLocation();
  if (!isUsableFileLoc(Begin, SM))
    return std::nullopt;

  if (Operation == 1) { // insert_after
    SourceLocation End = getTokenSpellingEndLoc(*First, C);
    if (!isUsableFileLoc(End, SM))
      return std::nullopt;
    CharSourceRange FileRange = Lexer::makeFileCharRange(
        CharSourceRange::getCharRange(Begin, End), SM, C.getLangOpts());
    if (FileRange.isInvalid())
      return std::nullopt;
    return FixItHint::CreateInsertion(End, Replacement);
  }

  std::optional<Token> Last = tokenFromValue(LastValue);
  if (!Last || !isUsableFileLoc(Last->getLocation(), SM))
    return std::nullopt;
  SourceLocation End = getTokenSpellingEndLoc(*Last, C);
  if (!isUsableFileLoc(End, SM) || SM.isBeforeInTranslationUnit(End, Begin))
    return std::nullopt;
  CharSourceRange FileRange = Lexer::makeFileCharRange(
      CharSourceRange::getCharRange(Begin, End), SM, C.getLangOpts());
  if (FileRange.isInvalid())
    return std::nullopt;

  if (Operation == 0)
    return FixItHint::CreateReplacement(FileRange, Replacement);
  if (Operation == 2)
    return FixItHint::CreateRemoval(FileRange);
  return std::nullopt;
}

static size_t utf8PrefixLength(StringRef Text, size_t Limit);

/// The most bytes of a located diagnostic's message or of a hover text.
constexpr size_t MaxMacroText = 4096;

/// Reads a located diagnostic's message or a hover text, given as a length
/// and a data pointer, into Text, cut on a UTF-8 boundary to at most
/// MaxMacroText bytes. A text that is not a constant string is a located
/// error, at Loc or, without one, at the length argument; it returns false.
static bool readMacroText(ASTContext &C, EvalFn Evaluator, DiagFn Diagnoser,
                          SourceRange Range, Expr *LenArg, Expr *DataArg,
                          SourceLocation Loc, const char *FailureMessage,
                          std::string &Text) {
  // One byte past the cap shows whether the cap splits a character.
  if (!readStringArguments(C, Evaluator, Range, LenArg, DataArg, Text,
                           MaxMacroText + 1)) {
    Diagnoser(Loc.isValid() ? Loc : LenArg->getExprLoc(),
              diag::err_macro_located_error)
        << FailureMessage;
    return false;
  }
  Text.resize(utf8PrefixLength(Text, MaxMacroText));
  return true;
}

/// The tokens a record metafunction called as (token, x, y) or
/// (token, token, x, y) applies to: First and Last (Last is First for one
/// token), and Next, the index of x.
struct TokenEnds {
  Token First, Last;
  unsigned Next;
};

/// Reads the tokens of a record metafunction (see TokenEnds). std::nullopt
/// is API misuse, which fails the evaluation: fewer than three arguments, or
/// a token argument that does not evaluate or is not exactly one token.
static std::optional<TokenEnds> readTokenEnds(EvalFn Evaluator,
                                              ArrayRef<Expr *> Args) {
  if (Args.size() < 3)
    return std::nullopt;
  const bool IsRange = Args.size() == 4;
  std::optional<Token> First, Last;
  if (!getSingleToken(Evaluator, Args[0], First) || !First)
    return std::nullopt;
  if (IsRange && (!getSingleToken(Evaluator, Args[1], Last) || !Last))
    return std::nullopt;
  return TokenEnds{*First, IsRange ? *Last : *First, IsRange ? 2u : 1u};
}

static bool macro_located_diagnostic(APValue &Result, ASTContext &C,
                                     EvalFn Evaluator, DiagFn Diagnoser,
                                     QualType ResultTy,
                                     SourceRange Range,
                                     ArrayRef<Expr *> Args, diag::kind DiagID) {
  assert(ResultTy->isBooleanType());

  // A note at a declaration (K8): the first argument is a reflection. Only
  // the note ID takes this form; the location is the declaration's name.
  if (Args[0]->getType()->isReflectionType()) {
    APValue Entity;
    if (!Evaluator(Entity, Args[0], true) || !Entity.isReflection())
      return true;
    std::string Message;
    if (!readMacroText(
            C, Evaluator, Diagnoser, Range, Args[1], Args[2], SourceLocation(),
            "macro diagnostic message argument is not a constant string",
            Message))
      return true;
    // A declaration without a source location (a builtin typedef, an
    // implicit declaration) has no place for the note either: it is not
    // moved to the invocation.
    const NamedDecl *ND = getReflectedNamedDecl(Entity);
    if (!ND || ND->getLocation().isInvalid())
      return SetAndSucceed(Result, makeBool(C, false));
    PartialDiagnostic &PD = Diagnoser(ND->getLocation(), DiagID);
    PD << StringRef(Message);
    return SetAndSucceed(Result, makeBool(C, true));
  }

  const bool IsRange = Args.size() >= 3 &&
                       Args[1]->getType()->isMetaTokenType();
  const unsigned MessageIndex = IsRange ? 2 : 1;

  std::optional<Token> TokenFirst, TokenLast;
  if (!getSingleToken(Evaluator, Args[0], TokenFirst))
    return true;
  if (IsRange && !getSingleToken(Evaluator, Args[1], TokenLast))
    return true;

  SourceLocation Loc = TokenFirst ? TokenFirst->getLocation() : SourceLocation();
  // A message longer than 4096 bytes is cut on a UTF-8 boundary; a fix-it
  // text longer than 4096 bytes is dropped (a cut edit would be wrong).
  std::string Message;
  if (!readMacroText(
          C, Evaluator, Diagnoser, Range, Args[MessageIndex],
          Args[MessageIndex + 1], Loc,
          "macro diagnostic message argument is not a constant string",
          Message))
    return true;
  constexpr size_t MaxReplacement = 4096;
  auto ReadString = [&](unsigned Index, const char *FailureMessage,
                        std::string &Storage, size_t Max, bool &Exceeded) {
    if (readStringArguments(C, Evaluator, Range, Args[Index], Args[Index + 1],
                            Storage, Max, &Exceeded))
      return true;
    Diagnoser(Loc.isValid() ? Loc : Args[Index]->getExprLoc(),
              diag::err_macro_located_error)
        << FailureMessage;
    return false;
  };

  PartialDiagnostic &PD = Diagnoser(Loc, DiagID);
  PD << StringRef(Message);
  // A (first, last) pair reports the range first through the end of last, as
  // long as both ends are plain locations in one file.
  if (TokenLast && TokenFirst) {
    const SourceManager &SM = C.getSourceManager();
    SourceLocation LastLoc = TokenLast->getLocation();
    if (isUsableFileLoc(Loc, SM) && isUsableFileLoc(LastLoc, SM) &&
        SM.isWrittenInSameFile(Loc, LastLoc) &&
        !SM.isBeforeInTranslationUnit(LastLoc, Loc))
      PD << CharSourceRange::getTokenRange(Loc, LastLoc);
  }

  const unsigned FixIndex = MessageIndex + 2;
  APValue Operation, FirstValue, LastValue;
  std::string Replacement;
  bool ReplacementExceeded = false;
  if (!Evaluator(Operation, Args[FixIndex], true) || !Operation.isInt() ||
      !Evaluator(FirstValue, Args[FixIndex + 1], true) ||
      !Evaluator(LastValue, Args[FixIndex + 2], true) ||
      !ReadString(FixIndex + 3,
                  "macro diagnostic replacement text argument is not a constant string",
                  Replacement, MaxReplacement, ReplacementExceeded))
    return true;
  if (ReplacementExceeded)
    Replacement.clear();
  if (std::optional<FixItHint> Hint = ReplacementExceeded ? std::nullopt :
      makeMacroDiagnosticFixIt(
          Operation.getInt().getZExtValue(), FirstValue, LastValue,
          Replacement, C))
    PD.AddFixItHint(*Hint);

  return SetAndSucceed(Result, makeBool(C, true));
}

static bool macro_located_error(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  return macro_located_diagnostic(Result, C, Evaluator, Diagnoser, ResultTy,
                                  Range, Args, diag::err_macro_located_error);
}

static bool macro_located_warning(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  return macro_located_diagnostic(Result, C, Evaluator, Diagnoser, ResultTy,
                                  Range, Args, diag::warn_macro_located_warning);
}

static bool macro_located_note(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  return macro_located_diagnostic(Result, C, Evaluator, Diagnoser, ResultTy,
                                  Range, Args, diag::note_macro_located_note);
}

static bool macro_token_role(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl) {
  assert(ResultTy->isBooleanType());
  std::optional<TokenEnds> Tokens = readTokenEnds(Evaluator, Args);
  if (!Tokens)
    return true;
  const unsigned KindIndex = Tokens->Next;
  const unsigned ModifiersIndex = Tokens->Next + 1;

  APValue KindValue, ModifiersValue;
  if (!Evaluator(KindValue, Args[KindIndex], true) ||
      !Evaluator(ModifiersValue, Args[ModifiersIndex], true) ||
      !KindValue.isInt() || !ModifiersValue.isInt())
    return true;

  const uint64_t Kind = KindValue.getInt().getZExtValue();
  const uint64_t Modifiers = ModifiersValue.getInt().getZExtValue();
  constexpr uint64_t ValidModifiers = (1u << 18) - 1;
  if (Kind > 28 || (Modifiers & ~ValidModifiers))
    return true;

  const SourceManager &SM = C.getSourceManager();
  // A token without a usable source position (no location, a macro body
  // expansion, scratch space, or endpoints that are not a usable range)
  // records nothing and reports false; only API misuse fails evaluation.
  auto NotRecorded = [&] { return SetAndSucceed(Result, makeBool(C, false)); };
  // A token written in the file inside a preprocessor macro argument, at any
  // depth, is recorded at its spelling. Peel one argument expansion at a time:
  // a token that reached the argument from a macro body (an object-like macro
  // used in the argument) is still in a macro afterwards and records nothing.
  auto MapLocation = [&](SourceLocation Loc) {
    while (Loc.isValid() && Loc.isMacroID() && SM.isMacroArgExpansion(Loc))
      Loc = SM.getImmediateSpellingLoc(Loc);
    if (!Loc.isValid() || Loc.isMacroID() || SM.isWrittenInScratchSpace(Loc))
      return SourceLocation();
    return Loc;
  };
  SourceLocation Begin = MapLocation(Tokens->First.getLocation());
  SourceLocation End = MapLocation(Tokens->Last.getLocation());
  if (Begin.isInvalid() || End.isInvalid() ||
      SM.getFileID(Begin) != SM.getFileID(End) ||
      SM.isBeforeInTranslationUnit(End, Begin))
    return NotRecorded();

  // Validate and collect the whole interval before recording anything. This
  // avoids partial roles when endpoints do not describe a usable token range.
  SmallVector<SourceLocation, 4> Locations;
  SourceLocation Loc = Begin;
  while (true) {
    Token Raw;
    if (Lexer::getRawToken(Loc, Raw, SM, C.getLangOpts(), true) ||
        Raw.getLocation() != Loc)
      return NotRecorded();
    Locations.push_back(Loc);
    if (Loc == End)
      break;
    SourceLocation Next = Lexer::getLocForEndOfToken(
        Raw.getLocation(), 0, SM, C.getLangOpts());
    if (!Next.isValid() || Next == Loc ||
        SM.isBeforeInTranslationUnit(End, Next))
      return NotRecorded();
    Token NextToken;
    if (Lexer::getRawToken(Next, NextToken, SM, C.getLangOpts(), true) ||
        SM.isBeforeInTranslationUnit(End, NextToken.getLocation()))
      return NotRecorded();
    Loc = NextToken.getLocation();
  }

  for (SourceLocation RoleLoc : Locations) {
    PartialDiagnostic &PD =
        Diagnoser(RoleLoc, diag::remark_macro_role);
    PD << static_cast<unsigned>(Kind) << static_cast<unsigned>(Modifiers);
  }
  return SetAndSucceed(Result, makeBool(C, true));
}

// std::meta::__x::__refers_to(token[, token], info, bool): records that the
// tokens mean the entity the reflection designates, as a macro reference
// record (remark_macro_reference) over the tokens' extent.
static bool macro_refers_to(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(ResultTy->isBooleanType());
  std::optional<TokenEnds> Tokens = readTokenEnds(Evaluator, Args);
  if (!Tokens)
    return true;
  const unsigned EntityIndex = Tokens->Next;

  APValue Entity, RenameValue;
  if (!Evaluator(Entity, Args[EntityIndex], true) || !Entity.isReflection() ||
      !Evaluator(RenameValue, Args[EntityIndex + 1], true) ||
      !RenameValue.isInt())
    return true;
  const bool RenameThrough = RenameValue.getInt().getBoolValue();

  // The tokens' extent in the file: a token in a preprocessor macro argument
  // is taken at its spelling, and both ends must come from one use of one
  // argument (mapRecordRange). No extent, or a reflection that designates no
  // declaration, records nothing and reports false; only API misuse fails
  // evaluation.
  std::optional<CharSourceRange> Extent =
      mapRecordRange(C.getSourceManager(), C.getLangOpts(),
                     Tokens->First.getLocation(), Tokens->Last.getLocation());
  const NamedDecl *ND = getReflectedNamedDecl(Entity);
  if (!Extent || !ND)
    return SetAndSucceed(Result, makeBool(C, false));

  PartialDiagnostic &PD =
      Diagnoser(Extent->getBegin(), diag::remark_macro_reference);
  PD << ND << unsigned(RenameThrough);
  PD << *Extent;
  return SetAndSucceed(Result, makeBool(C, true));
}

// std::meta::__x::__hover(token[, token], string_view): records hover text for
// the tokens, as a macro hover record (remark_macro_hover) over the tokens'
// extent.
static bool macro_hover(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser,
                        bool AllowInjection, QualType ResultTy,
                        SourceRange Range, ArrayRef<Expr *> Args,
                        Decl *ContainingDecl) {
  assert(ResultTy->isBooleanType());
  std::optional<TokenEnds> Tokens = readTokenEnds(Evaluator, Args);
  if (!Tokens)
    return true;
  std::string Text;
  if (!readMacroText(C, Evaluator, Diagnoser, Range, Args[Tokens->Next],
                     Args[Tokens->Next + 1], Tokens->First.getLocation(),
                     "macro hover text argument is not a constant string",
                     Text))
    return true;

  // The tokens' extent, as for a reference (mapRecordRange). An empty text,
  // or no extent, records nothing and reports false.
  std::optional<CharSourceRange> Extent =
      mapRecordRange(C.getSourceManager(), C.getLangOpts(),
                     Tokens->First.getLocation(), Tokens->Last.getLocation());
  if (Text.empty() || !Extent)
    return SetAndSucceed(Result, makeBool(C, false));

  // The text is a string argument (Sema's cap reads it as one); Sema adds the
  // expansion id.
  PartialDiagnostic &PD =
      Diagnoser(Extent->getBegin(), diag::remark_macro_hover);
  PD << StringRef(Text);
  PD << *Extent;
  return SetAndSucceed(Result, makeBool(C, true));
}

// std::meta::__x::__link(token use, token def): records that the token use is
// a use of the DSL-local name that the token def defines, as a macro link
// record (remark_macro_link) whose ranges are the use, then the definition.
static bool macro_link(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser,
                       bool AllowInjection, QualType ResultTy,
                       SourceRange Range, ArrayRef<Expr *> Args,
                       Decl *ContainingDecl) {
  assert(ResultTy->isBooleanType());
  // An argument that does not evaluate or is not exactly one token is API
  // misuse, which fails the evaluation.
  std::optional<Token> Use, Def;
  if (!getSingleToken(Evaluator, Args[0], Use) || !Use ||
      !getSingleToken(Evaluator, Args[1], Def) || !Def)
    return true;

  // Each token's extent in the file, as for a reference (mapRecordRange). A
  // token with no extent, or the same token at both ends, records nothing and
  // reports false. Neither the spelling nor the invocation is checked here.
  const SourceManager &SM = C.getSourceManager();
  std::optional<CharSourceRange> UseRange = mapRecordRange(
      SM, C.getLangOpts(), Use->getLocation(), Use->getLocation());
  std::optional<CharSourceRange> DefRange = mapRecordRange(
      SM, C.getLangOpts(), Def->getLocation(), Def->getLocation());
  if (!UseRange || !DefRange || UseRange->getBegin() == DefRange->getBegin())
    return SetAndSucceed(Result, makeBool(C, false));

  // Sema adds the expansion id.
  PartialDiagnostic &PD =
      Diagnoser(UseRange->getBegin(), diag::remark_macro_link);
  PD << *UseRange << *DefRange;
  return SetAndSucceed(Result, makeBool(C, true));
}

static bool is_completion(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  if (!C.getLangOpts().CPlusPlus29)
    return SetAndSucceed(Result, makeBool(C, false));
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[0], Tok))
    return true;
  return SetAndSucceed(Result,
                       makeBool(C, Tok && Tok->is(tok::code_completion)));
}

static size_t utf8PrefixLength(StringRef Text, size_t Limit) {
  size_t N = std::min(Text.size(), Limit);
  while (N && N < Text.size() &&
         (static_cast<unsigned char>(Text[N]) & 0xc0) == 0x80)
    --N;
  if (N < Text.size() && N) {
    unsigned char Lead = Text[N - 1];
    size_t Width = Lead < 0x80             ? 1
                   : (Lead & 0xe0) == 0xc0 ? 2
                   : (Lead & 0xf0) == 0xe0 ? 3
                   : (Lead & 0xf8) == 0xf0 ? 4
                                           : 1;
    if (N - 1 + Width > N)
      --N;
  }
  return N;
}

static void diagnoseMacroCompletionLimit(DiagFn Diagnoser, SourceLocation Loc) {
  PartialDiagnostic &PD = Diagnoser(Loc, diag::remark_macro_completion);
  PD << 255u << StringRef() << StringRef() << StringRef() << StringRef()
     << 0u;
}

std::optional<std::string> macroSnippetPlainText(StringRef Snippet) {
  auto IsDigit = [](char C) { return C >= '0' && C <= '9'; };
  std::string Plain;
  unsigned OpenPlaceholders = 0;
  size_t I = 0;
  while (I < Snippet.size()) {
    char C = Snippet[I];
    if (C == '\\') {
      if (I + 1 < Snippet.size() &&
          StringRef("$}\\").contains(Snippet[I + 1])) {
        Plain += Snippet[I + 1];
        I += 2;
      } else {
        Plain += C;
        ++I;
      }
      continue;
    }
    if (C == '}' && OpenPlaceholders) {
      --OpenPlaceholders;
      ++I;
      continue;
    }
    if (C != '$') {
      Plain += C;
      ++I;
      continue;
    }
    // A tab stop, a placeholder (its text follows) or a choice.
    ++I;
    const bool Braced = I < Snippet.size() && Snippet[I] == '{';
    if (Braced)
      ++I;
    const size_t Digits = I;
    while (I < Snippet.size() && IsDigit(Snippet[I]))
      ++I;
    if (I == Digits)
      return std::nullopt;
    if (!Braced)
      continue;
    if (I == Snippet.size())
      return std::nullopt;
    if (Snippet[I] == '}') {
      ++I;
      continue;
    }
    if (Snippet[I] == ':') {
      ++OpenPlaceholders;
      ++I;
      continue;
    }
    if (Snippet[I] != '|')
      return std::nullopt;
    // The options of a choice, up to its closing "|}"; the first one is kept.
    bool FirstOption = true;
    for (++I;;) {
      if (I == Snippet.size())
        return std::nullopt;
      char D = Snippet[I];
      if (D == '\\' && I + 1 < Snippet.size() &&
          StringRef("$}\\,|").contains(Snippet[I + 1])) {
        if (FirstOption)
          Plain += Snippet[I + 1];
        I += 2;
        continue;
      }
      if (D == '|') {
        if (I + 1 == Snippet.size() || Snippet[I + 1] != '}')
          return std::nullopt;
        I += 2;
        break;
      }
      if (D == ',')
        FirstOption = false;
      else if (FirstOption)
        Plain += D;
      ++I;
    }
  }
  if (OpenPlaceholders)
    return std::nullopt;
  return Plain;
}

static bool macro_complete(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl) {
  assert(ResultTy->isBooleanType());
  if (!C.getLangOpts().CPlusPlus29)
    return SetAndSucceed(Result, makeBool(C, false));
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[0], Tok))
    return true;
  if (!Tok || !Tok->is(tok::code_completion))
    return SetAndSucceed(Result, makeBool(C, false));

  APValue KindValue;
  std::string Label, Insert, Detail, Documentation;
  // Each string is read only up to its cap (the characters are fetched one
  // evaluation at a time): display strings are truncated at a UTF-8 boundary,
  // an over-long insert text drops the candidate.
  auto ReadString = [&](unsigned Index, const char *FailureMessage,
                        std::string &Storage, size_t Max, bool &Exceeded) {
    if (readStringArguments(C, Evaluator, Range, Args[Index], Args[Index + 1],
                            Storage, Max, &Exceeded))
      return true;
    Diagnoser(Tok->getLocation(), diag::err_macro_located_error)
        << FailureMessage;
    return false;
  };
  bool LabelExceeded = false, InsertExceeded = false, DetailExceeded = false,
       DocumentationExceeded = false;
  if (!ReadString(1, "macro completion label argument is not a constant string",
                  Label, 256, LabelExceeded) ||
      !ReadString(
          3,
          "macro completion insert text argument is not a constant string",
          Insert, 4096, InsertExceeded))
    return true;
  if (!Evaluator(KindValue, Args[5], true) || !KindValue.isInt())
    return true;
  uint64_t Kind = KindValue.getInt().getZExtValue();
  if (Kind > 7) {
    return SetAndSucceed(Result, makeBool(C, false));
  }
  if (InsertExceeded) {
    diagnoseMacroCompletionLimit(Diagnoser, Tok->getLocation());
    return SetAndSucceed(Result, makeBool(C, false));
  }
  APValue SnippetValue;
  if (!Evaluator(SnippetValue, Args[10], true) || !SnippetValue.isInt())
    return true;
  const bool Snippet = SnippetValue.getInt().getBoolValue();
  // An insert text marked as a snippet that is not one drops the candidate.
  if (Snippet && !macroSnippetPlainText(Insert))
    return SetAndSucceed(Result, makeBool(C, false));
  if (!ReadString(6, "macro completion detail argument is not a constant string",
                  Detail, 1024, DetailExceeded))
    return true;
  if (!ReadString(
          8,
          "macro completion documentation argument is not a constant string",
          Documentation, 4096, DocumentationExceeded))
    return true;

  bool Truncated = LabelExceeded || DetailExceeded || DocumentationExceeded;
  Label.resize(utf8PrefixLength(Label, 256));
  Detail.resize(utf8PrefixLength(Detail, 1024));
  Documentation.resize(utf8PrefixLength(Documentation, 4096));

  PartialDiagnostic &PD =
      Diagnoser(Tok->getLocation(), diag::remark_macro_completion);
  PD << static_cast<unsigned>(Kind) << StringRef(Label) << StringRef(Insert)
     << StringRef(Detail) << StringRef(Documentation)
     << static_cast<unsigned>(Snippet);
  if (Truncated)
    diagnoseMacroCompletionLimit(Diagnoser, Tok->getLocation());
  return SetAndSucceed(Result, makeBool(C, true));
}

// Implemented natively by the constant evaluator, which records the recovery
// expansion in its own state (see Metafunction::isMacroRecover); never reached.
static bool macro_recover(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  return true;
}

// std::meta::__x::__lambda_may_capture(): whether a lambda-expression written
// where the macro whose body is being evaluated is invoked may have a
// capture-default or a simple-capture. A macro expands at its invocation, and
// Sema is there while the body is evaluated; outside a macro body the answer
// is the same question for the point the evaluation is made from, as for
// current_function(). It is not answered from the scope current_function()
// reports: a consteval block's evaluation point inhabits the enclosing scope
// ([meta.reflection.scope]), but its body is a block scope.
static bool lambda_may_capture(APValue &Result, ASTContext &C,
                               MetaActions &Meta, EvalFn Evaluator,
                               DiagFn Diagnoser, bool AllowInjection,
                               QualType ResultTy, SourceRange Range,
                               ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(ResultTy == C.BoolTy);
  return SetAndSucceed(Result, makeBool(C, Meta.LambdaMayCaptureHere()));
}

/// identifier_of(token_sequence): the spelling of a single identifier token,
/// as a string literal of the requested character type (Args[0] is the
/// result type, Args[2] selects UTF-8), like identifier_of(info).
bool identifier_of_token(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                         QualType ResultTy, SourceRange Range,
                         ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[1], Tok))
    return true;

  bool IsUtf8;
  {
    APValue Scratch;
    if (!Evaluator(Scratch, Args[2], true))
      return true;
    IsUtf8 = Scratch.getInt().getBoolValue();
  }

  if (!Tok || !Tok->is(tok::identifier))
    return DiagnoseReflectionKind(Diagnoser, Range,
                                  "a single identifier token");

  Expr *StrLit =
      makeStrLiteral(Tok->getIdentifierInfo()->getName(), C, IsUtf8);
  APValue::LValuePathEntry Path[1] = {APValue::LValuePathEntry::ArrayIndex(0)};
  return SetAndSucceed(Result,
                       APValue(StrLit, CharUnits::Zero(), Path, false));
}

// Ordinals must match std::meta::token_kind in <meta>.
enum class MetaTokenKind : uint64_t {
  Identifier = 0,
  Keyword = 1,
  Literal = 2,
  Punctuator = 3,
  Annotation = 4,
  Unknown = 5,
};

bool token_kind_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  assert(ResultTy == C.getSizeType());
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[0], Tok))
    return true;
  MetaTokenKind K = MetaTokenKind::Unknown;
  if (Tok) {
    tok::TokenKind TK = Tok->getKind();
    if (Tok->isAnnotation())
      K = MetaTokenKind::Annotation;
    else if (TK == tok::identifier)
      K = MetaTokenKind::Identifier;
    else if (tok::getKeywordSpelling(TK))
      K = MetaTokenKind::Keyword;
    else if (tok::isLiteral(TK))
      K = MetaTokenKind::Literal;
    else if (tok::getPunctuatorSpelling(TK))
      K = MetaTokenKind::Punctuator;
  }
  return SetAndSucceed(
      Result, APValue(C.MakeIntValue(static_cast<uint64_t>(K),
                                     C.getSizeType())));
}

bool operator_of_token(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(ResultTy == C.getSizeType());
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[0], Tok))
    return true;
  OverloadedOperatorKind OO =
      Tok ? getOverloadedOperatorForTokenKind(Tok->getKind()) : OO_None;
  if (OO == OO_None)
    return DiagnoseReflectionKind(Diagnoser, Range, "a single operator token");
  return SetAndSucceed(
      Result, APValue(C.MakeIntValue(getMetaIndexForOverloadedOperator(OO),
                                     C.getSizeType())));
}

// EXPERIMENTAL (benchmarking a vector<token> model): concatenate the
// token_sequence elements of an array, given as (pointer, count), in one
// step -- standing in for the compiler consuming a vector<token> directly
// (interpolating it, or taking it as a macro's result).
bool tokens_join(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  APValue Count;
  if (!Evaluator(Count, Args[1], true))
    return true;
  uint64_t N = Count.getInt().getZExtValue();
  QualType ElemTy = Args[0]->getType()->getPointeeType().getUnqualifiedType();
  SmallVector<Token, 64> Toks;
  for (uint64_t K = 0; K < N; ++K) {
    llvm::APInt Idx(C.getTypeSize(C.getSizeType()), K, false);
    Expr *Elem = new (C) ArraySubscriptExpr(
        Args[0],
        IntegerLiteral::Create(C, Idx, C.getSizeType(), Args[1]->getExprLoc()),
        ElemTy, VK_LValue, OK_Ordinary, Range.getBegin());
    APValue V;
    if (!Evaluator(V, Elem, true) || !V.isTokenSequence())
      return true;
    TokenSequenceData TSD = V.getTokenSequence();
    Toks.append(TSD.begin(), TSD.end());
  }
  return SetAndSucceed(Result, APValue(CreateTokenSequenceData(C, Toks)));
}

// The tokens of a token array as an array of std::meta::token in static
// storage (an unnamed global constant of its own: tokens that compare equal
// may still differ, e.g. interpolated constants of different types, so it is
// not shared): a pointer to its first element, or null for an empty array.
// This is the storage a std::meta::token_sequence iterates over.
bool tokens_materialize(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  APValue TS;
  if (!Evaluator(TS, Args[0], true) || !TS.isTokenSequence())
    return true;
  return SetAndSucceed(Result,
                       MaterializeTokens(C, TS.getTokenSequence(), ResultTy));
}

// EXPERIMENTAL: implemented natively by the constant evaluator (see
// Metafunction::getTokenArrayOp); never reached.
bool tokens_fill(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  return true;
}

// members_gather(info* dst, info r, size_t kind, info scope,
//                info designating_class, size_t capacity)
//
// The reflections that members_of (kind 0), bases_of (1),
// static_data_members_of (2), nonstatic_data_members_of (3), or subobjects_of
// (4: the bases, then the non-static data members) give for 'r' in the access
// context (scope, designating_class), as an array. The constant evaluator
// writes them to 'dst' (see Metafunction::isMemberGather); 'dst' and
// 'capacity' are not read here.
//
// Each step is the metafunction the library would call, called directly:
// the same walk (get_begin_member_decl_of / get_next_member_decl_of /
// map_decl_to_entity, or get_ith_base_of), the same access check (only class
// members, bases and enumerators are checked, by is_accessible), and the same
// kind predicates -- without the interpreted iterator, the intermediate
// vectors, and the call through the constant evaluator for each.
bool members_gather(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                    Decl *ContainingDecl) {
  APValue R, KindV, Scope, Designating;
  if (!Evaluator(R, Args[1], true) || !Evaluator(KindV, Args[2], true) ||
      !Evaluator(Scope, Args[3], true) ||
      !Evaluator(Designating, Args[4], true))
    return true;
  uint64_t Kind = KindV.getInt().getZExtValue();

  // A metafunction's arguments are expressions: wrap each value in one.
  auto ArgOf = [&](const APValue &V, QualType T) -> Expr * {
    auto *OVE = new (C) OpaqueValueExpr(Range.getBegin(), T, VK_PRValue);
    return ConstantExpr::Create(C, OVE, V);
  };
  auto Call = [&](decltype(&members_gather) Fn, QualType RT,
                  ArrayRef<Expr *> As, APValue &Out) {
    return Fn(Out, C, Meta, Evaluator, Diagnoser, AllowInjection, RT, Range, As,
              ContainingDecl);
  };
  auto IsTrue = [](const APValue &B) { return B.getInt().getBoolValue(); };

  APValue Sentinel = makeReflection(C.VoidTy);
  auto IsSentinel = [&](const APValue &V) {
    return V.isReflectedType() && C.hasSameType(V.getReflectedType(), C.VoidTy);
  };
  Expr *RE = ArgOf(R, C.MetaInfoTy);
  Expr *SentinelE = ArgOf(Sentinel, C.MetaInfoTy);
  Expr *ScopeE = ArgOf(Scope, C.MetaInfoTy);
  Expr *DesignatingE = ArgOf(Designating, C.MetaInfoTy);

  // is_accessible(m, ctx), as the library has it.
  auto Accessible = [&](const APValue &M, bool &Acc) {
    Expr *ME = ArgOf(M, C.MetaInfoTy);
    APValue B;
    bool Checked = false;
    for (auto *Pred : {&is_class_member, &is_base, &is_enumerator}) {
      if (Call(Pred, C.BoolTy, {ME}, B))
        return true;
      if (IsTrue(B)) {
        Checked = true;
        break;
      }
    }
    if (!Checked) {
      Acc = true;
      return false;
    }
    if (Call(is_accessible, C.BoolTy, {ME, ScopeE, DesignatingE}, B))
      return true;
    Acc = IsTrue(B);
    return false;
  };

  SmallVector<APValue, 16> Out;
  auto Bases = [&]() {
    for (uint64_t I = 0;; ++I) {
      APValue B;
      Expr *IdxE =
          ArgOf(APValue(C.MakeIntValue(I, C.getSizeType())), C.getSizeType());
      if (Call(get_ith_base_of, C.MetaInfoTy, {RE, SentinelE, IdxE}, B))
        return true;
      if (IsSentinel(B))
        return false;
      bool Acc;
      if (Accessible(B, Acc))
        return true;
      if (Acc)
        Out.push_back(B);
    }
  };
  // Members, kept if accessible and (when given) the predicate holds.
  auto Members = [&](decltype(&members_gather) Pred) {
    APValue Cur;
    if (Call(get_begin_member_decl_of, C.MetaInfoTy, {RE, SentinelE}, Cur))
      return true;
    while (!IsSentinel(Cur)) {
      Expr *CurE = ArgOf(Cur, C.MetaInfoTy);
      APValue M;
      if (Call(map_decl_to_entity, C.MetaInfoTy, {CurE}, M))
        return true;
      bool Acc;
      if (Accessible(M, Acc))
        return true;
      if (Acc && Pred) {
        APValue B;
        if (Call(Pred, C.BoolTy, {ArgOf(M, C.MetaInfoTy)}, B))
          return true;
        Acc = IsTrue(B);
      }
      if (Acc)
        Out.push_back(M);
      APValue Next;
      if (Call(get_next_member_decl_of, C.MetaInfoTy, {CurE, SentinelE}, Next))
        return true;
      Cur = Next;
    }
    return false;
  };

  bool Failed = false;
  switch (Kind) {
  case 0:
    Failed = Members(nullptr);
    break;
  case 1:
    Failed = Bases();
    break;
  case 2:
    Failed = Members(&is_variable);
    break;
  case 3:
    Failed = Members(&is_nonstatic_data_member);
    break;
  case 4:
    Failed = Bases() || Members(&is_nonstatic_data_member);
    break;
  default:
    llvm_unreachable("unknown member query");
  }
  if (Failed)
    return true;

  APValue Arr(APValue::UninitArray(), Out.size(), Out.size());
  for (unsigned I = 0; I != Out.size(); ++I)
    Arr.getArrayInitializedElt(I) = Out[I];
  return SetAndSucceed(Result, Arr);
}

// tokens_append(token array, token array or token): the first followed by
// the second (see AppendTokenSequenceData).
bool tokens_append(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  APValue L, R;
  if (!Evaluator(L, Args[0], true) || !Evaluator(R, Args[1], true))
    return true;
  if (!L.isTokenSequence() || !R.isTokenSequence())
    return DiagnoseReflectionKind(Diagnoser, Range, "a token sequence");
  return SetAndSucceed(Result,
                       APValue(AppendTokenSequenceData(C, L.getTokenSequence(),
                                                       R.getTokenSequence())));
}

// tokens_subseq(token array, pos, n): the 'n' tokens (or as many as there
// are) starting at 'pos', viewing the same storage.
bool tokens_subseq(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  APValue TS, PosV, NV;
  if (!Evaluator(TS, Args[0], true) || !Evaluator(PosV, Args[1], true) ||
      !Evaluator(NV, Args[2], true))
    return true;
  if (!TS.isTokenSequence())
    return DiagnoseReflectionKind(Diagnoser, Range, "a token sequence");
  TokenSequenceData TSD = TS.getTokenSequence();
  uint64_t Pos = PosV.getInt().getZExtValue();
  if (Pos > TSD.size())
    return DiagnoseReflectionKind(Diagnoser, Range,
                                  "a position within the token sequence");
  uint64_t N = std::min<uint64_t>(NV.getInt().getZExtValue(), TSD.size() - Pos);
  return SetAndSucceed(
      Result, APValue(TokenSequenceData(N ? TSD.data() + Pos : nullptr, N)));
}

// tokens_equal(tokens, tokens): token by token (a token is one token).
bool tokens_equal(APValue &Result, ASTContext &C, MetaActions &Meta,
                  EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                  QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                  Decl *ContainingDecl) {
  APValue A, B;
  if (!Evaluator(A, Args[0], true) || !Evaluator(B, Args[1], true))
    return true;
  if (!A.isTokenSequence() || !B.isTokenSequence())
    return DiagnoseReflectionKind(Diagnoser, Range, "a token sequence");
  llvm::FoldingSetNodeID AID, BID;
  A.Profile(AID);
  B.Profile(BID);
  return SetAndSucceed(Result, makeBool(C, AID == BID));
}

// token_type(): only its type matters (<meta> defines std::meta::token as
// decltype of it); there is no value.
bool token_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  return DiagnoseReflectionKind(Diagnoser, Range, "an unevaluated operand");
}

bool punctuator_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  assert(ResultTy == C.getSizeType());
  std::optional<Token> Tok;
  if (!getSingleToken(Evaluator, Args[0], Tok))
    return true;
  unsigned Index = Tok ? getMetaIndexForPunctuator(Tok->getKind()) : ~0u;
  if (Index == ~0u)
    return DiagnoseReflectionKind(Diagnoser, Range, "a single punctuator token");
  return SetAndSucceed(Result,
                       APValue(C.MakeIntValue(Index, C.getSizeType())));
}

bool get_ith_token(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  APValue TS;
  if (!Evaluator(TS, Args[0], true))
    return true;
  APValue Idx;
  if (!Evaluator(Idx, Args[1], true))
    return true;
  if (!TS.isTokenSequence())
    return DiagnoseReflectionKind(Diagnoser, Range, "a token sequence");

  TokenSequenceData TSD = TS.getTokenSequence();
  uint64_t I = Idx.getInt().getZExtValue();
  if (I >= TSD.size())
    return DiagnoseReflectionKind(Diagnoser, Range, "a valid token index");

  Token Toks[] = {*(TSD.begin() + I)};
  return SetAndSucceed(Result, APValue(CreateTokenSequenceData(C, Toks)));
}

bool identifier_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[1], true))
    return true;

  bool IsUtf8;
  {
    APValue Scratch;
    if (!Evaluator(Scratch, Args[2], true))
      return true;
    IsUtf8 = Scratch.getInt().getBoolValue();
  }

  bool EnforceConsistent;
  {
    APValue Scratch;
    if (!Evaluator(Scratch, Args[3], true))
      return true;
    EnforceConsistent = Scratch.getInt().getBoolValue();
  }


  std::string Name;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();
    if (isTemplateSpecialization(QT) ||
        (!isTypeAlias(QT) && QT.hasQualifiers()))
      return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
          << 0 << Range;

    if (auto *D = findTypeDecl(QT))
      if (auto *ND = dyn_cast<NamedDecl>(D); ND && ND->getIdentifier())
        Name = ND->getIdentifier()->getName();

    break;
  }
  case ReflectionKind::Declaration: {
    if (auto *ND = dyn_cast<NamedDecl>(RV.getReflectedDecl())) {
      if (!findTemplateOfDecl(ND).isNull())
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 0 << Range;
      else if (isa<CXXConstructorDecl>(ND))
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 1 << Range;
      else if (isa<CXXDestructorDecl>(ND))
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 2 << Range;
      else if (ND->getDeclName().getNameKind() ==
               DeclarationName::CXXOperatorName)
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 3 << Range;
      else if (ND->getDeclName().getNameKind() ==
               DeclarationName::CXXConversionFunctionName)
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 4 << Range;

      if (auto *II = ND->getIdentifier())
        Name = II->getName();
      else if (auto *II = ND->getDeclName().getCXXLiteralIdentifier())
        Name = II->getName();
    }

    break;
  }
  case ReflectionKind::Parameter: {
    bool ConsistentName = getParameterName(RV.getReflectedParameter(), Name);
    if (EnforceConsistent && !ConsistentName) {
      return Diagnoser(Range.getBegin(), diag::metafn_inconsistent_name)
          << DescriptionOf(RV) << Range;
    }
    break;
  }
  case ReflectionKind::Template: {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD)) {
      if (isa<CXXConstructorDecl>(FTD->getTemplatedDecl()))
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 5 << Range;
      else if (FTD->getDeclName().getNameKind() ==
               DeclarationName::CXXOperatorName)
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 6 << Range;
      else if (FTD->getDeclName().getNameKind() ==
               DeclarationName::CXXConversionFunctionName)
        return Diagnoser(Range.getBegin(), diag::metafn_name_is_not_identifier)
            << 7 << Range;
    }


    if (auto *II = TD->getIdentifier())
      Name = II->getName();
    else if (auto *II = TD->getDeclName().getCXXLiteralIdentifier())
      Name = II->getName();

    break;
  }
  case ReflectionKind::Namespace: {
    if (isa<TranslationUnitDecl>(RV.getReflectedNamespace()))
      return Diagnoser(Range.getBegin(),
                       diag::metafn_name_of_unnamed_singleton) << 1 << Range;
    getDeclName(Name, C, RV.getReflectedNamespace());
    break;
  }
  case ReflectionKind::DataMemberSpec: {
    TagDataMemberSpec *TDMS = RV.getReflectedDataMemberSpec();
    if (TDMS->Name)
      Name = *TDMS->Name;
    break;
  }
  case ReflectionKind::DeclarationSpec: {
    FunctionDeclSpec *FDS = RV.getReflectedFunctionDeclSpec();
    if (FDS->Name)
      Name = *FDS->Name;
    else if (IdentifierInfo *II = FDS->Source->getIdentifier())
      Name = II->getName();
    break;
  }
  case ReflectionKind::BaseSpecifier: {
    CXXBaseSpecifier *Base = RV.getReflectedBaseSpecifier();
    QualType QT = Base->getType();
    if (!QT.isNull() && QT.getBaseTypeIdentifier()) {
      Name = QT.getBaseTypeIdentifier()->getName();
    }
    break;
  }
  case ReflectionKind::Null:
    return Diagnoser(Range.getBegin(),
                     diag::metafn_name_of_unnamed_singleton) << 0 << Range;
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Annotation:
  case ReflectionKind::Expression:
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_have_name)
        << DescriptionOf(RV) << Range;
    llvm_unreachable("proxies should already have been unwrapped");
  }
  if (Name.empty())
    return Diagnoser(Range.getBegin(), diag::metafn_anonymous_entity)
        << DescriptionOf(RV) << Range;

  Expr *StrLit = makeStrLiteral(Name, C, IsUtf8);

  APValue::LValuePathEntry Path[1] = {APValue::LValuePathEntry::ArrayIndex(0)};
  return SetAndSucceed(Result,
                       APValue(StrLit, CharUnits::Zero(), Path, false));
}

bool has_identifier(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;


  bool HasIdentifier = false;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();
    if (isTemplateSpecialization(QT) ||
        (!isTypeAlias(QT) && QT.hasQualifiers()))
      break;

    if (auto *D = findTypeDecl(QT))
      if (auto *ND = dyn_cast<NamedDecl>(D); ND && ND->getIdentifier())
        HasIdentifier = (ND->getIdentifier() != nullptr);

    break;
  }
  case ReflectionKind::Parameter: {
    auto *PVD = RV.getReflectedParameter();

    std::string Name;
    bool Consistent = getParameterName(PVD, Name);

    HasIdentifier = Consistent && !Name.empty();
    break;
  }
  case ReflectionKind::Declaration: {
    auto *D = RV.getReflectedDecl();

    if (auto *FD = dyn_cast<FunctionDecl>(D);
               FD && FD->getTemplateSpecializationArgs())
      break;
    else if (isa<VarTemplateSpecializationDecl>(D))
      break;
    else if (auto *PVD = dyn_cast<ParmVarDecl>(D)) {
      // The variable's own name is independent of other declarations of F.
      // Variables instantiated from parameter packs have no identifier.
      auto *STTPT = dyn_cast<SubstTemplateTypeParmType>(PVD->getType());
      HasIdentifier = PVD->getIdentifier() &&
                      !(STTPT && STTPT->getPackIndex());
    }
    else if (auto *ND = dyn_cast<NamedDecl>(D))
      HasIdentifier = ND->getIdentifier() ||
                      ND->getDeclName().getCXXLiteralIdentifier();

    break;
  }
  case ReflectionKind::Template: {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
      if (isa<CXXConstructorDecl>(FTD->getTemplatedDecl()))
        break;

    HasIdentifier = (TD->getIdentifier() != nullptr);
    break;
  }
  case ReflectionKind::Namespace: {
    if (auto *ND = dyn_cast<NamedDecl>(RV.getReflectedNamespace()))
      HasIdentifier = (ND->getIdentifier() != nullptr);
    break;
  }
  case ReflectionKind::DataMemberSpec: {
    TagDataMemberSpec *TDMS = RV.getReflectedDataMemberSpec();
    HasIdentifier = TDMS->Name && !TDMS->Name->empty();
    break;
  }
  case ReflectionKind::DeclarationSpec: {
    FunctionDeclSpec *FDS = RV.getReflectedFunctionDeclSpec();
    HasIdentifier = FDS->Name ? !FDS->Name->empty()
                              : FDS->Source->getIdentifier() != nullptr;
    break;
  }
  case ReflectionKind::Null:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Annotation:
    break;
    llvm_unreachable("proxies should already have been unwrapped");
  }

  return SetAndSucceed(Result, makeBool(C, HasIdentifier));
}

bool operator_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.getSizeType());

  auto findOperatorOf = [](FunctionDecl *FD) -> size_t {
    return getMetaIndexForOverloadedOperator(FD->getOverloadedOperator());
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;


  size_t OperatorId = 0;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
      OperatorId = findOperatorOf(FTD->getTemplatedDecl());
  } else if (RV.isReflectedDecl()) {
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      OperatorId = findOperatorOf(FD);
  } else if (RV.isReflectedExpression()) {
    OverloadedOperatorKind OO;
    Expr *LHS, *RHS;
    if (decomposeBinaryOperation(RV.getReflectedExpression(), OO, LHS, RHS))
      OperatorId = getMetaIndexForOverloadedOperator(OO);
  }

  if (OperatorId == 0)
    return Diagnoser(Range.getBegin(), diag::metafn_not_an_operator)
        << DescriptionOf(RV) << Range;

  return SetAndSucceed(Result,
                       APValue(C.MakeIntValue(OperatorId, C.getSizeType())));
}

bool source_location_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
    return findTypeDeclLoc(Result, C, Evaluator, ResultTy,
                           RV.getReflectedType());
  case ReflectionKind::Declaration:
    return findDeclLoc(Result, C, Evaluator, ResultTy, RV.getReflectedDecl());
  case ReflectionKind::Template: {
    TemplateName TName = RV.getReflectedTemplate();
    return findDeclLoc(Result, C, Evaluator, ResultTy,
                       TName.getAsTemplateDecl());
  }
  case ReflectionKind::Namespace:
    return findDeclLoc(Result, C, Evaluator, ResultTy,
                       RV.getReflectedNamespace());
  case ReflectionKind::Parameter:
    return findDeclLoc(Result, C, Evaluator, ResultTy,
                       RV.getReflectedParameter());
  case ReflectionKind::BaseSpecifier:
    return findBaseSpecLoc(Result, C, Evaluator, ResultTy,
                           RV.getReflectedBaseSpecifier());
  case ReflectionKind::Annotation:
    return findAnnotLoc(Result, C, Evaluator, ResultTy,
                        RV.getReflectedAnnotation());

  case ReflectionKind::Expression: {
    SourceLocExpr *SLE = new (C) SourceLocExpr(
        C, SourceLocIdentKind::SourceLocStruct, ResultTy,
        RV.getReflectedExpression()->getBeginLoc(), SourceLocation(),
        /*ParentContext=*/nullptr);
    return !Evaluator(Result, SLE, true);
  }
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Null:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
    return findDeclLoc(Result, C, Evaluator, ResultTy, nullptr);
  }
  llvm_unreachable("unknown reflection kind");
}

bool type_of(APValue &Result, ASTContext &C, MetaActions &Meta,
             EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
             QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
             Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:

  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::DeclarationSpec:
    return Diagnoser(Range.getBegin(), diag::metafn_no_associated_property)
        << DescriptionOf(RV) << 0 << Range;
  case ReflectionKind::Object:
  case ReflectionKind::Value: {
    QualType QT = desugarType(RV.getTypeOfReflectedResult(C),
                              /*UnwrapAliases=*/true, /*DropCV=*/false,
                              /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::Expression: {
    // The type of a reflected expression follows decltype: the declared type
    // of an unparenthesized id-expression or member access, otherwise the
    // expression's type adjusted for its value category.
    Expr *E = RV.getReflectedExpression();
    QualType QT;
    if (const auto *DRE = dyn_cast<DeclRefExpr>(E))
      QT = DRE->getDecl()->getType();
    else if (const auto *ME = dyn_cast<MemberExpr>(E);
             ME && isa<FieldDecl, VarDecl>(ME->getMemberDecl()))
      QT = ME->getMemberDecl()->getType();
    else
      QT = C.getReferenceQualifiedType(E);
    // A variable declared with 'auto' has its declared type in terms of the
    // placeholder; report the type it was deduced to.
    QT = stripDeducedTypeSugar(C, QT);
    QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                     /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::Declaration: {
    ValueDecl *VD = cast<ValueDecl>(RV.getReflectedDecl());
    if (isa<CXXConstructorDecl, CXXDestructorDecl, BindingDecl>(VD))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 0 << DescriptionOf(RV) << Range;

    if (auto *FD = dyn_cast<FunctionDecl>(VD)) {
      Meta.EnsureInstantiationOfExceptionSpec(Range.getBegin(), FD);

      // [meta.reflection.queries]p2's has-type condition excludes a
      // function whose type contains an undeduced placeholder (e.g. a
      // not-yet-defined 'auto f();'). Reject here rather than reflecting
      // a type containing the placeholder: letting it through causes the
      // printer's function-type rendering to recursively re-query the
      // same undeduced return type via return_type_of, which otherwise
      // recurses indefinitely instead of producing the required failure.
      if (FD->getType()->isUndeducedType())
        return Diagnoser(Range.getBegin(), diag::metafn_undeduced_placeholder)
            << FD << FD->getType() << Range;
    }

    QualType QT = desugarType(VD->getType(),
                              /*UnwrapAliases=*/ true, /*DropCV=*/false,
                              /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::Parameter: {
    ParmVarDecl *PVD = RV.getReflectedParameter();
    QualType QT = desugarType(PVD->getType(),
                              /*UnwrapAliases=*/ true, /*DropCV=*/true,
                              /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::BaseSpecifier: {
    QualType QT = RV.getReflectedBaseSpecifier()->getType();
    QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                     /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::DataMemberSpec:
  {
    QualType QT = RV.getReflectedDataMemberSpec()->Ty;
    QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                     /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::Annotation: {
    QualType QT = RV.getReflectedAnnotation()->getArg()->getType();
    QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/true,
                     /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  }
  llvm_unreachable("unknown reflection kind");
}

bool parent_of(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  auto DiagWrapper = [&](unsigned DiagId) {
    if (DiagId && Diagnoser)
      return bool(Diagnoser(Range.getBegin(), DiagId)
          << DescriptionOf(RV) << Range);

    return DiagId > 0;
  };

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    if (Diagnoser)
      return Diagnoser(Range.getBegin(), diag::metafn_no_associated_property)
          << DescriptionOf(RV) << 1 << Range;
    return true;
  case ReflectionKind::Type: {
    if (TemplateName TName = findTemplateOfType(RV.getReflectedType());
        !TName.isNull())
      return DiagWrapper(parentOf(Result, TName.getAsTemplateDecl()));

    return DiagWrapper(parentOf(Result, findTypeDecl(RV.getReflectedType())));
  }
  case ReflectionKind::Declaration: {
    if (TemplateName TName = findTemplateOfDecl(RV.getReflectedDecl());
        !TName.isNull())
      return DiagWrapper(parentOf(Result, TName.getAsTemplateDecl()));

    return DiagWrapper(parentOf(Result, RV.getReflectedDecl()));
  }
  case ReflectionKind::Template: {
    return DiagWrapper(parentOf(Result,
                                RV.getReflectedTemplate().getAsTemplateDecl()));
  }
  case ReflectionKind::Parameter: {
    return DiagWrapper(parentOf(Result, RV.getReflectedParameter()));
  }
  case ReflectionKind::Namespace:
    if (isa<TranslationUnitDecl>(RV.getReflectedNamespace())) {
      if (Diagnoser)
        return Diagnoser(Range.getBegin(), diag::metafn_no_associated_property)
            << DescriptionOf(RV) << 1 << Range;
      return true;
    }
    return DiagWrapper(parentOf(Result, RV.getReflectedNamespace()));
  case ReflectionKind::BaseSpecifier: {
    CXXRecordDecl *RD = RV.getReflectedBaseSpecifier()->getDerived();
    QualType QT = desugarType(RD->getASTContext().getCanonicalTagType(RD),
                              /*UnwrapAliases=*/true, /*DropCV=*/false,
                              /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  }
  llvm_unreachable("unknown reflection kind");
}

bool has_parent(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Parent;
  unsigned Error = 0;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    TemplateName TName = findTemplateOfType(RV.getReflectedType());
    Error = parentOf(Parent, TName.isNull()
                               ? findTypeDecl(RV.getReflectedType())
                               : TName.getAsTemplateDecl());
    break;
  }
  case ReflectionKind::Declaration: {
    TemplateName TName = findTemplateOfDecl(RV.getReflectedDecl());
    Decl *D = TName.isNull() ? cast<Decl>(RV.getReflectedDecl())
                             : cast<Decl>(TName.getAsTemplateDecl());
    Error = parentOf(Parent, D);
    break;
  }
  case ReflectionKind::Template:
    Error = parentOf(Parent, RV.getReflectedTemplate().getAsTemplateDecl());
    break;
  case ReflectionKind::Parameter:
    Error = parentOf(Parent, RV.getReflectedParameter());
    break;
  case ReflectionKind::Namespace:
    if (!isa<TranslationUnitDecl>(RV.getReflectedNamespace()))
      Error = parentOf(Parent, RV.getReflectedNamespace());
    else
      Error = diag::metafn_parent_of_undeclared;
    break;
  case ReflectionKind::BaseSpecifier:
    return SetAndSucceed(Result, makeBool(C, true));
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::Annotation:

    Error = diag::metafn_parent_of_undeclared;
    break;
  }
  return SetAndSucceed(Result, makeBool(C, Error == 0));
}

bool underlying_entity_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Declaration:
  case ReflectionKind::Template:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, RV);
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();
    QT = desugarType(QT, /*UnwrapAliases=*/true, /*DropCV=*/false,
                     /*DropRefs=*/false);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  case ReflectionKind::Namespace: {
    Decl *NS = RV.getReflectedNamespace();
    if (auto *A = dyn_cast<NamespaceAliasDecl>(NS))
      NS = A->getNamespace();
    return SetAndSucceed(Result, makeReflection(NS));
  }
    return SetAndSucceed(Result, RV);
  }
  llvm_unreachable("unknown reflection kind");
}

bool object_of(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Object:
    return SetAndSucceed(Result, RV);
  case ReflectionKind::Declaration: {
    VarDecl *VD = dyn_cast<VarDecl>(RV.getReflectedDecl());
    if (!VD)
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 1 << DescriptionOf(RV) << Range;

    Meta.EnsureInstantiated(VD, Args[0]->getSourceRange());

    QualType QT = VD->getType();
    bool IsReference = false;
    if (auto *LVRT = dyn_cast<LValueReferenceType>(QT)) {
      QT = LVRT->getPointeeType();
      IsReference = true;
    }

    // [meta.reflection.queries]: if the variable is a reference R, then either
    // R is usable in constant expressions or the lifetime of R began within the
    // core constant expression under evaluation.
    APValue Value;
    bool FromLiveFrame = false;
    if (IsReference && !VD->isUsableInConstantExpressions(C)) {
      if (VD->hasLocalStorage() && !VD->isStaticLocal()) {
        Expr *FrameLookup = ExtractLValueExpr::Create(C, Range, QT, VD);
        if (!Evaluator(Value, FrameLookup, false))
          return true;
        FromLiveFrame = Value.isLValue() &&
                        !(Value.getLValueBase().dyn_cast<const ValueDecl *>() ==
                              VD &&
                          !Value.getLValueCallIndex());
      }
      if (!FromLiveFrame)
        return Meta.ThrowMetaException(
            Range.getBegin(),
            "reference variable is not usable in constant expressions");
    }

    if (!FromLiveFrame) {
      Expr *Synthesized = DeclRefExpr::Create(C,
                                              NestedNameSpecifierLoc(),
                                              SourceLocation(), VD, false,
                                              Range.getBegin(), QT,
                                              VK_LValue, VD, nullptr);
      if (!Evaluator(Value, Synthesized, false))
        return true;
    }
    if (!Value.isLValue())
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 1 << DescriptionOf(RV) << Range;

    if (const auto *Object = Value.getLValueBase().dyn_cast<const ValueDecl *>()) {
      if (const auto *ObjectVD = dyn_cast<VarDecl>(Object);
          ObjectVD && ObjectVD->getStorageDuration() != SD_Static)
        return Meta.ThrowMetaException(Range.getBegin(),
                                       "object does not have static storage duration");
    } else if (Value.getLValueCallIndex()) {
      return Meta.ThrowMetaException(Range.getBegin(),
                                     "object does not have static storage duration");
    }
    APValue OV = Value.Lift(QualType{});
    return SetAndSucceed(Result, OV);
  }
  case ReflectionKind::Null:
  case ReflectionKind::Value:
  case ReflectionKind::Type:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::Template:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 1 << DescriptionOf(RV) << Range;
  }
  llvm_unreachable("unknown reflection kind");
}

/// The value of a macro's argument as a constant expression. It is evaluated
/// as a template argument would be: manifestly constant-evaluated. That
/// matters for a converted argument (a string literal bound to a
/// std::string_view parameter), whose conversion may take a different path
/// when constant-evaluated. A glvalue argument's value is read from the
/// object it names.
static bool evaluateMacroArgument(const Expr *E, ASTContext &C, APValue *Out) {
  if (E->isValueDependent())
    return false;
  if (!E->isPRValue()) {
    APValue Scratch;
    return E->isCXX11ConstantExpr(C, Out ? Out : &Scratch);
  }
  Expr::EvalResult ER;
  SmallVector<PartialDiagnosticAt, 4> Notes;
  ER.Diag = &Notes;
  if (!E->EvaluateAsConstantExpr(ER, C) || ER.HasSideEffects || !Notes.empty())
    return false;
  if (Out)
    *Out = std::move(ER.Val);
  return true;
}

bool constant_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Value:
    return SetAndSucceed(Result, RV);
  case ReflectionKind::Object: {
    if (!C.getBaseElementType(RV.getTypeOfReflectedResult(C))
             ->isStructuralType())
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 2 << "an object of non-structural type" << Range;

    QualType ObjectTy = RV.getTypeOfReflectedResult(C);
    Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(), ObjectTy, VK_LValue);
    Expr *CE = ConstantExpr::Create(C, OVE, RV.getReflectedObject());

    Expr::EvalResult ER;
    if (!CE->EvaluateAsRValue(ER, C, true))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 2 << "an object not usable in constant expressions" << Range;

    APValue Constant = ER.Val;
    QualType ConstantTy = ComputeResultType(RV.getTypeOfReflectedResult(C),
                                            Constant);
    // Records and arrays reflect valid template parameter objects, like
    // reflect_constant and reflect_constant_array respectively.
    if ((ConstantTy->isRecordType() || ConstantTy->isConstantArrayType()) &&
        !isValidTemplateArgument(C, Range, ConstantTy, Constant))
      return Diagnoser(Range.getBegin(), diag::metafn_result_not_representable)
          << 0 << Range;
    if (ConstantTy->isRecordType() || ConstantTy->isConstantArrayType()) {
      auto *TPO = C.getTemplateParamObjectDecl(ConstantTy, Constant);
      Constant = APValue(APValue::LValueBase{TPO}, CharUnits::Zero(), {}, false,
                    false);
      ConstantTy = QualType{};
    }
    return SetAndSucceed(Result, Constant.Lift(ConstantTy));
  }
  case ReflectionKind::Declaration: {
    ValueDecl *Decl = RV.getReflectedDecl();
    if (auto *FD = dyn_cast<FunctionDecl>(Decl)) {
      // A function splice must be a valid expression, rather than a
      // reference to a deleted function or an unbound member function.
      auto *MD = dyn_cast<CXXMethodDecl>(FD);
      if (FD->isDeleted() || (MD && MD->isImplicitObjectMemberFunction()) ||
          !Meta.HasSatisfiedConstraints(FD))
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
            << 2 << DescriptionOf(RV) << Range;
      return SetAndSucceed(Result, RV);
    }

    APValue Constant;
    QualType QT;
    if (auto *VD = dyn_cast<VarDecl>(Decl)) {
      if (!VD->isUsableInConstantExpressions(C))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 2 << "a variable not usable in constant expressions" << Range;

      QT = VD->getType();
      if (auto *LVRT = dyn_cast<LValueReferenceType>(QT))
        QT = LVRT->getPointeeType();

      Expr *Synthesized = DeclRefExpr::Create(C, NestedNameSpecifierLoc(),
                                              SourceLocation(), VD, false,
                                              Range.getBegin(), QT,
                                              VK_LValue, Decl, nullptr);
      if (!Evaluator(Constant, Synthesized, true))
        llvm_unreachable("failed to evaluate variable usable in constant "
                         "expressions");
    } else if (isa<EnumConstantDecl>(Decl)) {
      Expr *Synthesized = DeclRefExpr::Create(C, NestedNameSpecifierLoc(),
                                              SourceLocation(), Decl, false,
                                              Range.getBegin(), Decl->getType(),
                                              VK_PRValue, Decl, nullptr);
      QT = Synthesized->getType();

      Expr::EvalResult ER;
      if (!Synthesized->EvaluateAsConstantExpr(ER, C))
        llvm_unreachable("failed to evaluate enumerator constant");
      Constant = ER.Val;
    } else if (auto *TPOD = dyn_cast<TemplateParamObjectDecl>(Decl)) {
      Constant = TPOD->getValue();
      QT = TPOD->getType();
    } else {
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 2 << DescriptionOf(RV) << Range;
    }

    QualType ConstantTy = ComputeResultType(QT, Constant);
    if ((ConstantTy->isRecordType() || ConstantTy->isConstantArrayType()) &&
        !isValidTemplateArgument(C, Range, ConstantTy, Constant))
      return Diagnoser(Range.getBegin(), diag::metafn_result_not_representable)
          << 0 << Range;
    if (ConstantTy->isRecordType() || ConstantTy->isConstantArrayType()) {
      auto *TPO = C.getTemplateParamObjectDecl(ConstantTy, Constant);
      Constant = APValue(APValue::LValueBase{TPO}, CharUnits::Zero(), {}, false,
                    false);
      ConstantTy = QualType{};
    }

    return SetAndSucceed(Result, Constant.Lift(ConstantTy));
  }
  case ReflectionKind::Annotation: {
    CXX26AnnotationAttr *A = RV.getReflectedAnnotation();
    APValue Constant = RV.getReflectedAnnotation()->getValue();

    QualType ConstantTy = desugarType(A->getArg()->getType(),
                                      /*UnwrapAliases=*/true, /*DropCV=*/true,
                                      /*DropRefs=*/false);
    if (ConstantTy->isRecordType()) {
      auto *TPO = C.getTemplateParamObjectDecl(ConstantTy, Constant);
      Constant = APValue(APValue::LValueBase{TPO}, CharUnits::Zero(), {}, false,
                    false);
      ConstantTy = QualType{};
    }
    return SetAndSucceed(Result, Constant.Lift(ConstantTy));
  }
  case ReflectionKind::Expression: {
    // The argument of an expression macro: the value it has as a constant
    // expression, which is how a macro turns an operand into a template
    // argument (e.g. 'elems[0]' expanding to 'get<0>(elems)').
    const Expr *E = RV.getReflectedExpression();
    APValue Constant;
    if (!evaluateMacroArgument(E, C, &Constant))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
          << 2 << "an expression that is not a constant expression" << Range;

    QualType ConstantTy = ComputeResultType(E->getType(), Constant);
    if (ConstantTy->isRecordType()) {
      auto *TPO = C.getTemplateParamObjectDecl(ConstantTy, Constant);
      Constant = APValue(APValue::LValueBase{TPO}, CharUnits::Zero(), {}, false,
                    false);
      ConstantTy = QualType{};
    }
    return SetAndSucceed(Result, Constant.Lift(ConstantTy));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 2 << DescriptionOf(RV) << Range;
  }
  llvm_unreachable("unknown reflection kind");
}

// Whether the reflected macro argument is a constant expression, i.e. whether
// constant_of would succeed on it. Any other reflection kind is 'false'.
bool is_constant_expression(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsConstant = false;
  if (RV.getReflectionKind() == ReflectionKind::Expression) {
    const Expr *E = RV.getReflectedExpression();
    IsConstant = evaluateMacroArgument(E, C, nullptr);
  }
  return SetAndSucceed(Result, makeBool(C, IsConstant));
}

// Speculatively parse a token sequence as a single expression at the
// expansion site (diagnostics suppressed). Returns a reflection of the
// parsed expression, or the null reflection if the tokens do not form a
// valid expression there. This is what lets a macro implement a
// ranges::begin-style ladder: probe "auto(\(e).begin())", inspect the
// result's type, and interpolate the already-parsed expression on success.
bool test_expression(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);

  APValue TS;
  if (!Evaluator(TS, Args[0], true))
    return true;
  if (!TS.isTokenSequence())
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 2 << "a value that is not a token sequence" << Range;

  Expr *E = Meta.TestExpression(TS.getTokenSequence(), Range.getBegin());
  if (!E)
    return SetAndSucceed(Result, makeReflection(nullptr));
  return SetAndSucceed(Result, APValue(ReflectionKind::Expression, E));
}

// View a reflected expression as an lvalue, as if it had been bound to
// 'auto&& tmp' and then named: identity for an lvalue, an lvalue view for an
// xvalue, and a materialized temporary (living until the end of the
// enclosing full-expression) for a prvalue. This is how a macro reproduces
// the semantics of a function's named parameter -- e.g. the 't' of
// [range.access.begin] -- for an operand it received unevaluated.
bool as_lvalue(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  if (RV.getReflectionKind() != ReflectionKind::Expression)
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 2 << DescriptionOf(RV) << Range;

  Expr *E = RV.getReflectedExpression();
  if (E->isLValue())
    return SetAndSucceed(Result, RV);

  Expr *View;
  if (E->isXValue()) {
    // The object already exists; only the view changes. A unique opaque
    // value keeps the source-expression chain intact for the evaluate-once
    // analysis and is emitted in place.
    auto *OVE = new (C) OpaqueValueExpr(E->getExprLoc(), E->getType(),
                                        VK_LValue, OK_Ordinary, E);
    OVE->setIsUnique(true);
    View = OVE;
  } else {
    View = new (C) MaterializeTemporaryExpr(E->getType(), E,
                                            /*BoundToLvalueReference=*/true);
  }
  return SetAndSucceed(Result, APValue(ReflectionKind::Expression, View));
}

bool macro_expansion_context(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);

  // ContainingDecl is threaded from the macro invocation's enclosing context,
  // so this reflects where the expansion lands rather than where the macro was
  // defined. Every expansion position has one: a function (expression
  // position, or declaration position inside a function), a class (a member
  // declaration), or a namespace.
  if (!ContainingDecl)
    return Diagnoser(Range.getBegin(), diag::metafn_no_macro_expansion_context)
        << Range;

  if (auto *RD = dyn_cast<CXXRecordDecl>(ContainingDecl)) {
    // The members of the pattern of a class are not those of the class: what a
    // macro that is invoked among them asks about it is known when the class
    // is instantiated.
    if (RD->isDependentContext())
      return Diagnoser(Range.getBegin(), diag::metafn_expand_at_instantiation)
             << Range;
    return SetAndSucceed(Result, makeReflection(C.getCanonicalTagType(RD)));
  }

  return SetAndSucceed(Result, makeReflection(ContainingDecl));
}

// In a templated invocation context, ends the macro's evaluation so that the
// expansion waits for instantiation, where the macro is evaluated again (and
// this is a no-op). The caller recognizes the note; it is not an error.
bool expand_at_instantiation(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl) {
  assert(ResultTy == C.BoolTy);

  if (!ContainingDecl)
    return Diagnoser(Range.getBegin(),
                     diag::metafn_no_expand_at_instantiation_context)
           << Range;

  if (cast<DeclContext>(ContainingDecl)->isDependentContext())
    return Diagnoser(Range.getBegin(), diag::metafn_expand_at_instantiation)
           << Range;

  return SetAndSucceed(Result, makeBool(C, true));
}

// Reads a (length, const char *) argument pair produced by flattening a
// string_view in the library wrapper. Mirrors the technique used by
// data_member_spec.
static bool readStringArguments(ASTContext &C, EvalFn Evaluator,
                                SourceRange Range, Expr *LenArg, Expr *DataArg,
                                std::string &Out, size_t MaxLength,
                                bool *Exceeded) {
  APValue Scratch;
  if (!Evaluator(Scratch, LenArg, true))
    return false;
  size_t Len = Scratch.getInt().getExtValue();
  // Never read more than the caller can use: the characters are fetched one
  // evaluation at a time, so an unbounded length would be unbounded work.
  if (Len > MaxLength) {
    if (Exceeded)
      *Exceeded = true;
    Len = MaxLength;
  }
  Out.assign(Len, '\0');
  if (!Len)
    return true;

  // One index literal and one subscript expression are reused for every
  // character: nodes are allocated in the ASTContext and never freed.
  unsigned IdxBits = C.getTypeSize(C.getSizeType());
  auto *Index = IntegerLiteral::Create(C, llvm::APInt(IdxBits, 0, false),
                                       C.getSizeType(), DataArg->getExprLoc());
  Expr *Synthesized = new (C) ArraySubscriptExpr(
      DataArg, Index, C.getConstType(C.CharTy), VK_LValue, OK_Ordinary,
      Range.getBegin());
  if (Synthesized->isValueDependent() || Synthesized->isTypeDependent())
    return false;
  for (uint64_t K = 0; K < Len; ++K) {
    Index->setValue(C, llvm::APInt(IdxBits, K, false));
    if (!Evaluator(Scratch, Synthesized, true))
      return false;
    Out[K] = static_cast<char>(Scratch.getInt().getExtValue());
  }
  return true;
}

// Lexes 'Text' as C++ source and appends the resulting tokens, following the
// approach of the 'tokenize' builtin.
static void appendLexedTokens(ASTContext &C, StringRef Text,
                              SourceLocation ExpansionLoc,
                              SmallVectorImpl<Token> &Tokens) {
  SmallString<64> Content(Text);
  Content.push_back('\0');

  SourceManager &SM = C.getSourceManager();
  std::unique_ptr<llvm::MemoryBuffer> Buffer =
      llvm::MemoryBuffer::getMemBufferCopy(Content, "<forwarding-call>");
  FileID FID = SM.createFileID(std::move(Buffer));
  SourceLocation BufStartLoc = SM.getLocForStartOfFile(FID);

  const char *BufStart = SM.getCharacterData(BufStartLoc);
  const char *BufEnd = BufStart + Content.size() - 1;

  Lexer RawLex(BufStartLoc, C.getLangOpts(), BufStart, BufStart, BufEnd);

  Token Tok;
  while (true) {
    RawLex.LexFromRawLexer(Tok);
    if (Tok.is(tok::eof))
      break;

    if (Tok.is(tok::raw_identifier)) {
      IdentifierInfo &II = C.Idents.get(StringRef(Tok.getRawIdentifier()));
      Tok.setKind(II.getTokenID());
      Tok.setIdentifierInfo(&II);
    }

    SourceLocation SpellingLoc = Tok.getLocation();
    SourceLocation TokExpLoc = SM.createExpansionLoc(
        SpellingLoc, ExpansionLoc, ExpansionLoc, Tok.getLength());
    Tok.setLocation(TokExpLoc);

    Tokens.push_back(Tok);
  }
}

// Resolves a reflection to the method (and enclosing template, if any) it
// designates for cloning purposes. Returns null on unsupported input, with
// *WhyNot set to a diagnosable reason.
static CXXMethodDecl *resolveCloneSource(APValue &RV, NamedDecl *&Source,
                                         const char *&WhyNot) {
  FunctionDecl *FD = nullptr;
  if (RV.isReflectedDecl()) {
    Source = dyn_cast<NamedDecl>(RV.getReflectedDecl());
    FD = dyn_cast_or_null<FunctionDecl>(RV.getReflectedDecl());
  } else if (RV.getReflectionKind() == ReflectionKind::Template) {
    auto *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    Source = TD;
    if (auto *FTD = dyn_cast_or_null<FunctionTemplateDecl>(TD))
      FD = FTD->getTemplatedDecl();
  }
  if (!FD) {
    WhyNot = "operand does not designate a function or function template";
    return nullptr;
  }

  auto *MD = dyn_cast<CXXMethodDecl>(FD);
  if (!MD || MD->isStatic()) {
    WhyNot = "only non-static member functions are supported";
    return nullptr;
  }
  if (isa<CXXConstructorDecl, CXXDestructorDecl, CXXConversionDecl>(MD)) {
    WhyNot = "constructors, destructors, and conversion functions are not "
             "supported";
    return nullptr;
  }
  // Note that a *pure virtual* source is fine: the clone is a fresh
  // declaration in another class, not a redeclaration, so it can have a
  // body -- that is exactly how a mock implements an abstract interface.
  if (MD->isDeleted() || MD->isDefaulted()) {
    WhyNot = "deleted and defaulted functions cannot be cloned";
    return nullptr;
  }
  if (MD->getParent()->isDependentContext()) {
    WhyNot = "the enclosing class must be a concrete type (members of "
             "templates are cloned from a specialization)";
    return nullptr;
  }
  if (MD->getDescribedFunctionTemplate() &&
      !isa<FunctionTemplateDecl>(Source)) {
    WhyNot = "a member function template must be designated by its template "
             "(reflect the template, not a specialization)";
    return nullptr;
  }
  return MD;
}

bool declaration_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                    Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  auto Refuse = [&](const char *Why) {
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_clone_declaration)
        << Why << Range;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  RV = MaybeUnproxy(C, RV, /*Dealias=*/false);

  // A class template: the description describes only its *template head*
  // (there is no whole-declaration meaning); it is consumed by
  // template_parameter_list_for / template_argument_list_for rather than
  // interpolated directly.
  NamedDecl *Source = nullptr;
  CXXMethodDecl *MD = nullptr;
  if (RV.getReflectionKind() == ReflectionKind::Template) {
    if (auto *CTD = dyn_cast_or_null<ClassTemplateDecl>(
            RV.getReflectedTemplate().getAsTemplateDecl())) {
      if (CTD->getDeclContext()->isDependentContext())
        return Refuse("the enclosing context of the template must be "
                      "concrete");
      Source = CTD;
    }
  }
  if (!Source) {
    const char *WhyNot = nullptr;
    MD = resolveCloneSource(RV, Source, WhyNot);
    if (!MD)
      return Refuse(WhyNot);
  }

  // The replacement name: an empty token sequence keeps the source's name;
  // otherwise a single identifier token.
  APValue NameTS;
  if (!Evaluator(NameTS, Args[1], true) || !NameTS.isTokenSequence())
    return true;
  std::optional<std::string> Name;
  TokenSequenceData NameTSD = NameTS.getTokenSequence();
  if (!NameTSD.empty()) {
    if (!MD)
      return Refuse("a class template head description cannot be renamed");
    if (NameTSD.size() != 1 || !NameTSD.front().is(tok::identifier))
      return Refuse("the replacement name must be a single identifier token");
    Name = NameTSD.front().getIdentifierInfo()->getName().str();
  }

  std::string TemplateParamPrefix, ParamPrefix;
  if (!readStringArguments(C, Evaluator, Range, Args[2], Args[3],
                           TemplateParamPrefix) ||
      !readStringArguments(C, Evaluator, Range, Args[4], Args[5], ParamPrefix))
    return true;

  for (const std::string &Prefix : {TemplateParamPrefix, ParamPrefix}) {
    Lexer Lex(Range.getBegin(), C.getLangOpts(), Prefix.data(), Prefix.data(),
              Prefix.data() + Prefix.size(), false);
    std::string Copy = Prefix;
    if (!Lex.validateIdentifier(Copy))
      return Refuse("naming prefixes must be valid identifiers");
  }

  FunctionDeclSpec *FDS = new (C) FunctionDeclSpec{
      Source, std::move(Name), std::move(TemplateParamPrefix),
      std::move(ParamPrefix)};
  return SetAndSucceed(Result, makeReflection(FDS));
}

bool is_declaration_spec(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  return SetAndSucceed(
      Result, makeBool(C, RV.isReflectedFunctionDeclSpec()));
}

// Shared helper for the declaration transformations: evaluate a description
// operand and produce a modified copy.
static bool transformDeclSpec(APValue &Result, ASTContext &C, EvalFn Evaluator,
                              DiagFn Diagnoser, SourceRange Range, Expr *Arg,
                              llvm::function_ref<bool(FunctionDeclSpec &,
                                                      const char *&)> Apply) {
  APValue RV;
  if (!Evaluator(RV, Arg, true))
    return true;
  if (!RV.isReflectedFunctionDeclSpec())
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_clone_declaration)
        << "a declaration transformation requires a declaration description"
        << Range;

  FunctionDeclSpec *NewFDS =
      new (C) FunctionDeclSpec(*RV.getReflectedFunctionDeclSpec());
  const char *WhyNot = nullptr;
  if (!Apply(*NewFDS, WhyNot))
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_clone_declaration)
        << WhyNot << Range;
  return SetAndSucceed(Result, makeReflection(NewFDS));
}

bool make_override(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  return transformDeclSpec(
      Result, C, Evaluator, Diagnoser, Range, Args[0],
      [](FunctionDeclSpec &FDS, const char *&WhyNot) {
        if (isa<FunctionTemplateDecl>(FDS.Source)) {
          WhyNot = "a member function template cannot be declared override";
          return false;
        }
        if (isa<ClassTemplateDecl>(FDS.Source)) {
          WhyNot = "a class template head description cannot be declared "
                   "override";
          return false;
        }
        FDS.MarkOverride = true;
        return true;
      });
}

bool make_noexcept(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                   Decl *ContainingDecl) {
  return transformDeclSpec(
      Result, C, Evaluator, Diagnoser, Range, Args[0],
      [](FunctionDeclSpec &FDS, const char *&WhyNot) {
        if (isa<ClassTemplateDecl>(FDS.Source)) {
          WhyNot = "a class template head description cannot be declared "
                   "noexcept";
          return false;
        }
        FDS.MarkNoexcept = true;
        return true;
      });
}

// Resolve the template parameter list a description's source carries, for
// the fragment accessors. Null with a reason if the source is not a
// template.
static TemplateParameterList *headParamsOf(FunctionDeclSpec *FDS,
                                           const char *&WhyNot) {
  if (auto *CTD = dyn_cast<ClassTemplateDecl>(FDS->Source))
    return CTD->getTemplateParameters();
  if (auto *FTD = dyn_cast<FunctionTemplateDecl>(FDS->Source))
    return FTD->getTemplateParameters();
  WhyNot = "the description's source is not a template";
  return nullptr;
}

bool template_parameter_list_for(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  auto Refuse = [&](const char *Why) {
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_clone_declaration)
        << Why << Range;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  if (!RV.isReflectedFunctionDeclSpec())
    return Refuse("operand is not a declaration description");
  FunctionDeclSpec *FDS = RV.getReflectedFunctionDeclSpec();

  APValue KeepDefaults;
  if (!Evaluator(KeepDefaults, Args[1], true))
    return true;

  const char *WhyNot = nullptr;
  if (!headParamsOf(FDS, WhyNot))
    return Refuse(WhyNot);

  // One annotation token; the parser materializes the cloned parameters
  // when it reaches it inside a written template<...> list, so constrained
  // parameters keep their semantic bindings.
  auto *TPS = new (C) TemplateParamListSpec{
      FDS, KeepDefaults.getInt().getBoolValue()};
  Token Tok;
  Tok.startToken();
  Tok.setKind(tok::annot_template_param_spec);
  Tok.setLocation(Range.getBegin());
  Tok.setAnnotationEndLoc(Range.getBegin());
  Tok.setAnnotationValue(static_cast<void *>(TPS));
  Token Toks[] = {Tok};
  return SetAndSucceed(Result, APValue(CreateTokenSequenceData(C, Toks)));
}

bool template_argument_list_for(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  auto Refuse = [&](const char *Why) {
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_forward_declaration)
        << Why << Range;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  if (!RV.isReflectedFunctionDeclSpec())
    return Refuse("operand is not a declaration description");
  FunctionDeclSpec *FDS = RV.getReflectedFunctionDeclSpec();

  const char *WhyNot = nullptr;
  TemplateParameterList *TPL = headParamsOf(FDS, WhyNot);
  if (!TPL)
    return Refuse(WhyNot);

  // 'T0, T1...': the cloned parameters spelled by name, packs expanded. A
  // pack anywhere but last makes the resulting template argument list a
  // non-deduced context ([temp.deduct.type]), so a specialization written
  // with it could never be matched; refuse, exactly as forwarding_call_for
  // refuses the analogous explicit-argument list.
  std::string List;
  for (unsigned I = 0, N = TPL->size(); I != N; ++I) {
    bool IsPack = TPL->getParam(I)->isTemplateParameterPack();
    if (IsPack && I + 1 != N)
      return Refuse("a template parameter pack followed by more template "
                    "parameters cannot be forwarded as a deducible "
                    "argument list");
    if (I != 0)
      List += ", ";
    List += FDS->TemplateParameterPrefix + std::to_string(I);
    if (IsPack)
      List += "...";
  }

  SmallVector<Token, 16> Toks;
  appendLexedTokens(C, List, Range.getBegin(), Toks);
  return SetAndSucceed(Result, APValue(CreateTokenSequenceData(C, Toks)));
}

// The spelling of the description's parameters as call arguments:
// 'static_cast<decltype(p0)&&>(p0), p1...' when forwarding, 'p0, p1...' as
// lvalues. Packs expand positionally, so (unlike a template argument list)
// a nonterminal pack is fine here.
static std::string buildArgumentList(const FunctionDeclSpec *FDS,
                                     const CXXMethodDecl *MD, bool Forward) {
  std::string List;
  for (unsigned I = 0, N = MD->getNumParams(); I != N; ++I) {
    if (I)
      List += ", ";
    std::string PName = FDS->ParameterPrefix + std::to_string(I);
    if (Forward)
      List += "static_cast<decltype(" + PName + ")&&>(" + PName + ")";
    else
      List += PName;
    if (MD->getParamDecl(I)->isParameterPack())
      List += "...";
  }
  return List;
}

bool argument_list_for(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  auto Refuse = [&](const char *Why) {
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_forward_declaration)
        << Why << Range;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  if (!RV.isReflectedFunctionDeclSpec())
    return Refuse("operand is not a declaration description");
  FunctionDeclSpec *FDS = RV.getReflectedFunctionDeclSpec();

  APValue Forward;
  if (!Evaluator(Forward, Args[1], true))
    return true;

  if (isa<ClassTemplateDecl>(FDS->Source))
    return Refuse("a class template head description has no function "
                  "parameters");
  auto *MD = cast<CXXMethodDecl>(FDS->Source->getAsFunction());

  if (MD->isExplicitObjectMemberFunction())
    return Refuse("explicit object member functions are not supported (the "
                  "cloned object parameter deduces to the wrapper, not the "
                  "wrapped object)");
  if (MD->getType()->castAs<FunctionProtoType>()->isVariadic())
    return Refuse("a C-style variadic parameter list cannot be forwarded");

  SmallVector<Token, 32> Toks;
  appendLexedTokens(C, buildArgumentList(FDS, MD, Forward.getInt().getBoolValue()),
                    Range.getBegin(), Toks);
  return SetAndSucceed(Result, APValue(CreateTokenSequenceData(C, Toks)));
}

bool forwarding_call_for(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  auto Refuse = [&](const char *Why) {
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_forward_declaration)
        << Why << Range;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;
  if (!RV.isReflectedFunctionDeclSpec())
    return Refuse("operand is not a declaration description");
  FunctionDeclSpec *FDS = RV.getReflectedFunctionDeclSpec();

  APValue RecvTS;
  if (!Evaluator(RecvTS, Args[1], true) || !RecvTS.isTokenSequence())
    return true;
  TokenSequenceData Recv = RecvTS.getTokenSequence();
  if (Recv.empty())
    return Refuse("the receiver must not be empty");

  if (isa<ClassTemplateDecl>(FDS->Source))
    return Refuse("a class template head description has no call to forward "
                  "(use template_argument_list_for)");

  auto *FTD = dyn_cast<FunctionTemplateDecl>(FDS->Source);
  auto *MD = cast<CXXMethodDecl>(FDS->Source->getAsFunction());
  const auto *Proto = MD->getType()->castAs<FunctionProtoType>();

  if (MD->isExplicitObjectMemberFunction())
    return Refuse("explicit object member functions are not supported (the "
                  "cloned object parameter deduces to the wrapper, not the "
                  "wrapped object)");
  if (Proto->isVariadic())
    return Refuse("a C-style variadic parameter list cannot be forwarded");
  if (FTD) {
    TemplateParameterList *TPL = FTD->getTemplateParameters();
    for (unsigned I = 0, N = TPL->size(); I != N; ++I)
      if (TPL->getParam(I)->isTemplateParameterPack() && I + 1 != N)
        return Refuse("a template parameter pack followed by more template "
                      "parameters cannot be forwarded with an explicit "
                      "template argument list");
  }

  // The member name on the receiver: always the *source* member's name --
  // a renamed clone still forwards to the member it was cloned from.
  std::string MemberName;
  if (IdentifierInfo *II = MD->getIdentifier())
    MemberName = II->getName().str();
  else if (MD->getDeclName().getNameKind() ==
           DeclarationName::CXXOperatorName)
    MemberName = std::string("operator") +
                 getOperatorSpelling(MD->getOverloadedOperator());
  else
    return Refuse("the member's name cannot be spelled in a call");

  SmallVector<Token, 32> Toks;
  SourceLocation Loc = Range.getBegin();

  // Receiver, adjusted for the member's cv- and ref-qualifiers so the call
  // dispatches to the *described* member: a const clone must call the const
  // overload even when the receiver expression is non-const there (mutable
  // member, pointer to mutable storage), and an rvalue-qualified clone must
  // move its receiver. The receiver is always parenthesized so its grouping
  // survives the member access (e.g. a '*ptr' receiver), and is evaluated
  // exactly once (the decltype operand is unevaluated).
  //
  // The cast spells ::std::remove_reference_t, so a translation unit
  // expanding a forwarding call with a qualified member needs <type_traits>
  // (which <meta> already provides).
  Qualifiers MethodQuals = Proto->getMethodQuals();
  RefQualifierKind RQ = Proto->getRefQualifier();
  bool NeedsCast =
      MethodQuals.hasConst() || MethodQuals.hasVolatile() || RQ != RQ_None;
  if (NeedsCast) {
    appendLexedTokens(C, "static_cast<::std::remove_reference_t<decltype((",
                      Loc, Toks);
    Toks.append(Recv.begin(), Recv.end());
    std::string Tail = "))>";
    if (MethodQuals.hasConst())
      Tail += " const";
    if (MethodQuals.hasVolatile())
      Tail += " volatile";
    Tail += (RQ == RQ_RValue) ? "&&" : "&";
    Tail += ">((";
    appendLexedTokens(C, Tail, Loc, Toks);
    Toks.append(Recv.begin(), Recv.end());
    appendLexedTokens(C, "))", Loc, Toks);
  } else {
    appendLexedTokens(C, "(", Loc, Toks);
    Toks.append(Recv.begin(), Recv.end());
    appendLexedTokens(C, ")", Loc, Toks);
  }

  std::string CallText = ".";
  if (FTD)
    CallText += "template ";
  CallText += MemberName;

  if (FTD) {
    CallText += "<";
    TemplateParameterList *TPL = FTD->getTemplateParameters();
    for (unsigned I = 0, N = TPL->size(); I != N; ++I) {
      if (I)
        CallText += ", ";
      CallText += FDS->TemplateParameterPrefix + std::to_string(I);
      if (TPL->getParam(I)->isTemplateParameterPack())
        CallText += "...";
    }
    CallText += ">";
  }

  APValue Forward;
  if (!Evaluator(Forward, Args[2], true))
    return true;

  CallText += "(";
  CallText += buildArgumentList(FDS, MD, Forward.getInt().getBoolValue());
  CallText += ")";

  appendLexedTokens(C, CallText, Loc, Toks);

  return SetAndSucceed(Result, APValue(CreateTokenSequenceData(C, Toks)));
}

bool template_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    TemplateName TName = findTemplateOfType(RV.getReflectedType());
    if (TName.isNull())
      return DiagnoseReflectionKind(Diagnoser, Range,
                                    "a template specialization");

    return SetAndSucceed(Result, makeReflection(TName));
  }
  case ReflectionKind::Declaration: {
    TemplateName TName = findTemplateOfDecl(RV.getReflectedDecl());
    if (TName.isNull())
      return DiagnoseReflectionKind(Diagnoser, Range,
                                    "a template specialization");

    return SetAndSucceed(Result, makeReflection(TName));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return DiagnoseReflectionKind(Diagnoser, Range, "a template specialization",
                                  DescriptionOf(RV));
    return true;
  }
  llvm_unreachable("unknown reflection kind");
}

// A reflection of something that is only known once the template around it is
// instantiated: a dependent type, or a declaration inside a template (the class
// around a macro invocation in a class template, say). A reflection can also
// travel as a value, as std::meta::reflect_constant() makes it.
static bool isDependentReflection(const APValue &RV) {
  if (!RV.isReflection())
    return false;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
    return RV.getReflectedType()->isDependentType();
  case ReflectionKind::Declaration: {
    const Decl *D = RV.getReflectedDecl();
    if (!D->isTemplated())
      return false;
    // A variable, field or function of a template is known to the evaluation
    // as long as its type is not dependent: what the metafunctions ask of it
    // (is_variable, type_of, name_of) does not need the instantiation, so
    // ordinary constant evaluation in the template must keep working. The
    // pattern of a class or an enumeration is the entity that has no
    // specialization to ask about.
    if (const auto *VD = dyn_cast<ValueDecl>(D))
      return VD->getType()->isDependentType();
    return true;
  }
  case ReflectionKind::Value:
    return isDependentReflection(RV.getReflectedValue());
  default:
    return false;
  }
}

bool refersToTemplatedEntity(const APValue &V) {
  auto IsTemplated = [](const Decl *D) {
    return D && (D->getDeclContext()->isDependentContext() ||
                 (isa<DeclContext>(D) &&
                  cast<DeclContext>(D)->isDependentContext()));
  };
  switch (V.getKind()) {
  case APValue::LValue: {
    APValue::LValueBase Base = V.getLValueBase();
    if (const auto *D = Base.dyn_cast<const ValueDecl *>()) {
      if (const auto *TPO = dyn_cast<TemplateParamObjectDecl>(D))
        return refersToTemplatedEntity(TPO->getValue());
      return IsTemplated(D);
    }
    return false;
  }
  case APValue::MemberPointer:
    return IsTemplated(V.getMemberPointerDecl());
  case APValue::Array: {
    for (unsigned I = 0, N = V.getArrayInitializedElts(); I != N; ++I)
      if (refersToTemplatedEntity(V.getArrayInitializedElt(I)))
        return true;
    return V.hasArrayFiller() && refersToTemplatedEntity(V.getArrayFiller());
  }
  case APValue::Struct: {
    for (unsigned I = 0, N = V.getStructNumBases(); I != N; ++I)
      if (refersToTemplatedEntity(V.getStructBase(I)))
        return true;
    for (unsigned I = 0, N = V.getStructNumFields(); I != N; ++I)
      if (refersToTemplatedEntity(V.getStructField(I)))
        return true;
    return false;
  }
  case APValue::Union:
    return V.getUnionField() && refersToTemplatedEntity(V.getUnionValue());
  case APValue::Reflection:
    break;
  default:
    return false;
  }

  switch (V.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType T = V.getReflectedType();
    return !T.isNull() && T->isInstantiationDependentType();
  }
  case ReflectionKind::Declaration: {
    // (What iterates over the members of a class or namespace gives all of
    // them as declarations, also those that are no values.)
    const Decl *D = V.getReflectedDecl();
    const auto *VD = dyn_cast_or_null<ValueDecl>(D);
    return IsTemplated(D) || (VD && !VD->getType().isNull() &&
                              VD->getType()->isInstantiationDependentType());
  }
  case ReflectionKind::Template: {
    TemplateName Name = V.getReflectedTemplate();
    return !Name.isNull() &&
           (Name.isDependent() || IsTemplated(Name.getAsTemplateDecl()));
  }
  case ReflectionKind::Parameter:
    return IsTemplated(V.getReflectedParameter());
  case ReflectionKind::BaseSpecifier:
    return V.getReflectedBaseSpecifier()->getType()->isDependentType();
  case ReflectionKind::Object:
    return refersToTemplatedEntity(V.getReflectedObject());
  case ReflectionKind::Value:
    return refersToTemplatedEntity(V.getReflectedValue());
  case ReflectionKind::Expression:
    return refersToTemplatedEntity(V.getReflectedExpression());
  default:
    return false;
  }
}

namespace {
/// Looks for what makes the value of an expression that does not depend on a
/// template known only once the template is instantiated, everywhere in the
/// expression: also in the arms of a match, in requirements, in default
/// arguments and in the template arguments and array bounds that it names.
struct TemplatedEntityFinder : ConstDynamicRecursiveASTVisitor {
  bool Found = false;
  llvm::SmallPtrSet<const OpaqueValueExpr *, 4> Visited;

  TemplatedEntityFinder() {
    ShouldVisitImplicitCode = true;
    ShouldVisitCaseConditionInstantiations = true;
  }

  bool stopIf(bool Condition) {
    Found |= Condition;
    return !Found;
  }
  bool visitEntity(const ValueDecl *D) {
    // (An enumerator has its value.) std::meta::current_class() and its like
    // have the attribute: a call is not dependent in the default argument of
    // something that is no template itself.
    return stopIf((D->getDeclContext()->isDependentContext() &&
                   !isa<EnumConstantDecl>(D)) ||
                  D->hasAttr<InstantiationDependentAttr>());
  }

  bool VisitExpr(const Expr *E) override {
    return stopIf(E->isInstantiationDependent());
  }
  bool TraverseCXXReflectExpr(const CXXReflectExpr *E) override {
    return stopIf(E->isInstantiationDependent() ||
                  refersToTemplatedEntity(E->getReflection()));
  }
  bool VisitDeclRefExpr(const DeclRefExpr *E) override {
    return visitEntity(E->getDecl());
  }
  bool VisitMemberExpr(const MemberExpr *E) override {
    return visitEntity(E->getMemberDecl());
  }
  bool VisitExplDependentCallExpr(const ExplDependentCallExpr *) override {
    return stopIf(true);
  }
  bool VisitOpaqueValueExpr(const OpaqueValueExpr *E) override {
    // (There is more than one reference to the same operand.)
    return !Visited.insert(E).second || TraverseStmt(E->getSourceExpr());
  }
};
} // namespace

bool refersToTemplatedEntity(const Expr *E) {
  if (!E)
    return false;
  TemplatedEntityFinder Finder;
  Finder.TraverseStmt(E);
  return Finder.Found;
}

static bool CanActAsTemplateArg(const APValue &RV) {
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
    return true;
  case ReflectionKind::Declaration:
    return (!isa<FieldDecl>(RV.getReflectedDecl()));
  case ReflectionKind::Template: {
    TemplateDecl *TDecl = RV.getReflectedTemplate().getAsTemplateDecl();
    return isa<ClassTemplateDecl, TypeAliasTemplateDecl>(TDecl);
  }
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

  case ReflectionKind::Null:
    return false;
    llvm_unreachable("expected proxies to have been unwrapped before calling");
  }
  llvm_unreachable("unknown reflection kind");
}

static TemplateArgument TArgFromReflection(ASTContext &C, MetaActions &Meta,
                                           EvalFn Evaluator, const APValue &RV,
                                           SourceLocation Loc) {
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
    return RV.getReflectedType().getCanonicalType();
  case ReflectionKind::Object: {
    QualType RefTy = C.getLValueReferenceType(RV.getTypeOfReflectedResult(C));
    return TemplateArgument(C, RefTy, RV.getReflectedObject(), false);
  }
  case ReflectionKind::Value: {
    APValue Lowered = RV.getReflectedValue();
    QualType ResultTy = RV.getTypeOfReflectedResult(C);
    if (Lowered.isInt()) {
      return TemplateArgument(C, Lowered.getInt(), ResultTy.getCanonicalType());
    }
    TemplateArgument TArg(C, ResultTy, Lowered, false);
    return TArg;
  }
  case ReflectionKind::Declaration: {
    ValueDecl *Decl = RV.getReflectedDecl();
    if (Decl->isInvalidDecl())
      break;

    if (!Meta.EnsureInstantiated(Decl, SourceRange(Loc, Loc)))
      return TemplateArgument();

    QualType QT = desugarType(Decl->getType(), /*UnwrapAliases=*/ false,
                              /*DropCV=*/false, /*DropRefs=*/true);

    // Don't worry about the cost of creating an expression here: The template
    // substitution machinery will otherwise create one from the argument
    // anyway, so we aren't really losing any efficiency here.
    Expr *Synthesized =
        DeclRefExpr::Create(C, NestedNameSpecifierLoc(), SourceLocation(), Decl,
                            false, Loc, QT, VK_LValue, Decl, nullptr);

    return TemplateArgument(Synthesized, true);
  }
  case ReflectionKind::Template:
    return TemplateArgument(RV.getReflectedTemplate());
    break;
    llvm_unreachable("expected proxies to have been unwrapped before calling");
  default:
    llvm_unreachable("unimplemented for template argument kind");
  }
  return TemplateArgument();
}

bool substitute(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(
      Args[1]->getType()->getPointeeOrArrayElementType()->isReflectionType());
  assert(Args[2]->getType()->isIntegerType());

  APValue Template;
  if (!Evaluator(Template, Args[0], true))
    return true;

  if (!Template.isReflectedTemplate())
    return DiagnoseReflectionKind(Diagnoser, Range, "a template",
                                  DescriptionOf(Template));

  TemplateDecl *TDecl = Template.getReflectedTemplate().getAsTemplateDecl();
  if (TDecl->isInvalidDecl())
    return true;

  APValue DiagnoseAPV;
  if (!Evaluator(DiagnoseAPV, Args[3], true))
    return true;
  bool NoDiagnose = !DiagnoseAPV.getInt().getBoolValue();
  auto ElideDiagnosis = [&] {
    return SetAndSucceed(Result, makeReflection(nullptr));
  };

  SmallVector<TemplateArgument, 4> TArgs;
  {
    // Evaluate how many template arguments were provided.
    APValue NumArgs;
    if (!Evaluator(NumArgs, Args[2], true))
      return true;
    size_t nArgs = NumArgs.getInt().getExtValue();
    TArgs.reserve(nArgs);

    for (uint64_t k = 0; k < nArgs; ++k) {
      llvm::APInt Idx(C.getTypeSize(C.getSizeType()), k, false);
      Expr *Synthesized = IntegerLiteral::Create(C, Idx, C.getSizeType(),
                                                 Args[1]->getExprLoc());

      Synthesized = new (C) ArraySubscriptExpr(Args[1], Synthesized,
                                               C.MetaInfoTy, VK_LValue,
                                               OK_Ordinary, Range.getBegin());
      if (Synthesized->isValueDependent() || Synthesized->isTypeDependent())
        return true;

      APValue Unwrapped;
      if (!Evaluator(Unwrapped, Synthesized, true) ||
          !Unwrapped.isReflection())
        return true;
      if (isDependentReflection(Unwrapped))
        return Diagnoser(Range.getBegin(),
                         diag::metafn_expand_at_instantiation)
               << Range;
      if (!CanActAsTemplateArg(Unwrapped))
        return Meta.ThrowMetaException(Range.getBegin(),
                                       "reflection cannot be a template argument");

      TemplateArgument TArg = TArgFromReflection(C, Meta, Evaluator, Unwrapped,
                                                 Range.getBegin());
      if (TArg.isNull())
        return true;
      TArgs.push_back(TArg);
    }
  }

  SmallVector<TemplateArgument, 4> ExpandedTArgs;
  expandTemplateArgPacks(TArgs, ExpandedTArgs);

  // A template argument that names something dependent (the class around a
  // macro invocation in a template, say) has no specialization to form yet:
  // the expansion waits for instantiation, as it does for a value-dependent
  // macro argument.
  if (llvm::any_of(ExpandedTArgs,
                   [](const TemplateArgument &A) { return A.isDependent(); }))
    return Diagnoser(Range.getBegin(), diag::metafn_expand_at_instantiation)
           << Range;

  // Lookup cached specialization; if found, return it.
  llvm::FoldingSetNodeID ID;
  {
    ID.AddPointer(TDecl);
    for (const TemplateArgument &TArg : ExpandedTArgs)
      TArg.Profile(ID, C);
  }
  unsigned SubstitutionHash = ID.ComputeHash();
  if (C.checkCachedSubstitution(SubstitutionHash, &Result))
    return false;

  // Keep Sema's nested diagnostics suppressed even for substitute().  The
  // metafunction owns the failure and must report it through the strategy-2
  // exception path; leaking Sema diagnostics here also masks a pending
  // exception from a nested evaluator call.
  if (!Meta.CheckTemplateArgumentList(TDecl, ExpandedTArgs, true,
                                      Args[0]->getExprLoc()))
    return NoDiagnose ? ElideDiagnosis() :
           Diagnoser(Range.getBegin(), diag::metafn_substitution_failed)
             << TDecl << Range;
  for (const auto &TArg : ExpandedTArgs)
    if (TArg.getKind() == TemplateArgument::Expression &&
        TArg.getAsExpr()->containsErrors())
      return true;

  if (auto *CTD = dyn_cast<ClassTemplateDecl>(TDecl)) {
    void *InsertPos;
    ClassTemplateSpecializationDecl *TSpecDecl =
          CTD->findSpecialization(ExpandedTArgs, InsertPos);

    if (!TSpecDecl) {
      TSpecDecl = ClassTemplateSpecializationDecl::Create(
            C, CTD->getTemplatedDecl()->getTagKind(),
            CTD->getDeclContext(), Range.getBegin(), Range.getBegin(),
            CTD, ExpandedTArgs, false, nullptr);
      CTD->AddSpecialization(TSpecDecl, InsertPos);
    }
    assert(TSpecDecl);

    APValue RV(ReflectionKind::Type,
               const_cast<Type *>(
                   C.getCanonicalTagType(TSpecDecl).getTypePtr()));
    //C.recordCachedSubstitution(SubstitutionHash, RV);
    return SetAndSucceed(Result, RV);
  }
  if (auto *TATD = dyn_cast<TypeAliasTemplateDecl>(TDecl)) {
    TArgs.clear();
    expandTemplateArgPacks(ExpandedTArgs, TArgs);

    QualType QT = Meta.Substitute(TATD, TArgs, true, Range.getBegin());
    if (QT.isNull())
      return NoDiagnose ? ElideDiagnosis() :
             Diagnoser(Range.getBegin(), diag::metafn_substitution_failed)
               << TDecl << Range;
    APValue RV = makeReflection(QT);
    //C.recordCachedSubstitution(SubstitutionHash, RV);
    return SetAndSucceed(Result, makeReflection(QT));
  }
  if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TDecl)) {
    FunctionDecl *Spec =
        Meta.Substitute(FTD, ExpandedTArgs, true, Range.getBegin());
    if (!Spec)
      return NoDiagnose ? ElideDiagnosis() :
             Diagnoser(Range.getBegin(), diag::metafn_substitution_failed)
               << TDecl << Range;

    if (Spec->getReturnType()->isUndeducedType())
      return NoDiagnose ? ElideDiagnosis() :
             Diagnoser(Range.getBegin(), diag::metafn_undeduced_placeholder)
               << Spec << Spec->getType() << Range;

    APValue RV = makeReflection(Spec);
    //C.recordCachedSubstitution(SubstitutionHash, RV);
    return SetAndSucceed(Result, RV);
  }
  if (auto *VTD = dyn_cast<VarTemplateDecl>(TDecl)) {
    TArgs.clear();
    expandTemplateArgPacks(ExpandedTArgs, TArgs);

    VarDecl *Spec =
        Meta.Substitute(VTD, TArgs, true, Range.getBegin());
    if (!Spec)
      return NoDiagnose ? ElideDiagnosis() :
             Diagnoser(Range.getBegin(), diag::metafn_substitution_failed)
               << TDecl << Range;

    APValue RV = makeReflection(Spec);
    //C.recordCachedSubstitution(SubstitutionHash, RV);
    return SetAndSucceed(Result, makeReflection(Spec));
  }
  if (auto *CD = dyn_cast<ConceptDecl>(TDecl)) {
    TArgs.clear();
    expandTemplateArgPacks(ExpandedTArgs, TArgs);

    Expr *Spec =
        Meta.Substitute(CD, TArgs, true, Range.getBegin());
    if (!Spec)
      return NoDiagnose ? ElideDiagnosis() :
             Diagnoser(Range.getBegin(), diag::metafn_substitution_failed)
               << TDecl << Range;

    APValue SatisfiesConcept;
    if (!Evaluator(SatisfiesConcept, Spec, true))
      llvm_unreachable("failed to evaluate substituted concept");

    APValue RV = SatisfiesConcept.Lift(C.BoolTy);
    //C.recordCachedSubstitution(SubstitutionHash, RV);
    return SetAndSucceed(Result, SatisfiesConcept.Lift(C.BoolTy));
  }
  llvm_unreachable("unimplemented for template kind");
}


/// Can \p From be converted to \p To by a qualification conversion
/// ([conv.qual]), where function types also match when \p From merely has a
/// stronger exception specification? With \p TopLevelMatters, the outermost
/// cv-qualifiers take part as well (the check for a reference result, which
/// is_convertible_v<U(*)[], T(*)[]> performs); otherwise they are ignored (a
/// prvalue result).
static bool isExtractCompatible(ASTContext &C, QualType From, QualType To,
                                bool TopLevelMatters) {
  From = From.getCanonicalType();
  To = To.getCanonicalType();
  bool First = !TopLevelMatters;
  bool AllConst = true;
  while (true) {
    unsigned F = From.getCVRQualifiers(), T = To.getCVRQualifiers();
    if (!First) {
      if (F & ~T)
        return false;
      if (F != T && !AllConst)
        return false;
      if (!(T & Qualifiers::Const))
        AllConst = false;
    }
    First = false;
    From = From.getUnqualifiedType();
    To = To.getUnqualifiedType();
    QualType F2 = From, T2 = To;
    if (!C.UnwrapSimilarTypes(F2, T2, /*AllowPiMismatch=*/false)) {
      if (From->isFunctionProtoType() && To->isFunctionProtoType() &&
          C.hasSameFunctionTypeIgnoringExceptionSpec(From, To))
        // Only the exception specification may be dropped, never added.
        return From == To || !To->castAs<FunctionProtoType>()->isNothrow();
      return From == To;
    }
    From = F2;
    To = T2;
  }
}

bool extract(APValue &Result, ASTContext &C, MetaActions &Meta,
             EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
             QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
             Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(Args[1]->getType()->isReflectionType());

  bool ReturnsLValue = false;
  QualType RawResultTy = ResultTy;
  // The result of extract<T&> and extract<T&&> designates the object itself
  // ([meta.reflection.extract], extract-ref); the expression's value category
  // (lvalue or xvalue) is set where the expression is built.
  if (auto *RT = dyn_cast<ReferenceType>(ResultTy)) {
    ReturnsLValue = true;
    ResultTy = RT->getPointeeType();
  }

  auto extractLambda = [&](APValue &Out, CXXRecordDecl *RD) -> bool {
    if (!RD->isCapturelessLambda())
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
          << 0 << "a captureful lambda" << Range;

    CXXMethodDecl *CallOp = RD->getLambdaStaticInvoker();
    QualType LambdaPtrTy = C.getPointerType(CallOp->getType());

    if (LambdaPtrTy.getCanonicalType().getTypePtr() !=
        ResultTy.getCanonicalType().getTypePtr())
      return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
          << 0 << C.getCanonicalTagType(RD) << 0 << ResultTy << Range;

    // If not already done, generate a fake body for the call-operator.
    // The real body is generated during CodeGen.
    if (!CallOp->hasBody()) {
      CallOp->markUsed(C);
      CallOp->setReferenced();
      CallOp->setBody(new (C) CompoundStmt(Range.getBegin()));
    }

    APValue CallOpLV(CallOp, CharUnits::Zero(), {}, false, false);
    return SetAndSucceed(Out, CallOpLV);
  };

  APValue RV;
  if (!Evaluator(RV, Args[1], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Object: {
    QualType ObjectTy = RV.getTypeOfReflectedResult(C);

    if (auto *RD = ObjectTy->getAsCXXRecordDecl();
        RD && RD->isLambda() && ResultTy->isPointerType())
      return extractLambda(Result, RD);

    if (!ReturnsLValue && ObjectTy->isArrayType() && ResultTy->isPointerType()) {
      QualType PointerTy = C.getArrayDecayedType(ObjectTy);
      if (!isExtractCompatible(C, PointerTy, ResultTy, true))
        return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
            << 1 << ObjectTy << ReturnsLValue << ResultTy << Range;
      Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(), ObjectTy, VK_LValue);
      Expr *CE = ConstantExpr::Create(C, OVE, RV.getReflectedObject());
      Expr *Decay = ImplicitCastExpr::Create(
          C, PointerTy, CK_ArrayToPointerDecay, CE, nullptr, VK_PRValue,
          FPOptionsOverride());
      return !Evaluator(Result, Decay, true);
    }

    if (!isExtractCompatible(C, ObjectTy, ResultTy, ReturnsLValue))
      return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
          << 1 << ObjectTy << ReturnsLValue << ResultTy << Range;

    Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(), ObjectTy, VK_LValue);
    Expr *CE = ConstantExpr::Create(C, OVE, RV.getReflectedObject());

    if (!Evaluator(RV, CE, !ReturnsLValue))
      return true;

    return SetAndSucceed(Result, RV);
  }
  case ReflectionKind::Value: {
    QualType ValueTy = RV.getTypeOfReflectedResult(C);
    if (ReturnsLValue)
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
          << 1 << DescriptionOf(RV) << Range;

    if (!isExtractCompatible(C, ValueTy, ResultTy, /*TopLevelMatters=*/false))
      return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
          << 0 << ValueTy << ReturnsLValue << ResultTy << Range;

    return SetAndSucceed(Result, RV.getReflectedValue());
  }
  case ReflectionKind::Annotation: {
    if (ReturnsLValue)
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
          << 1 << DescriptionOf(RV) << Range;

    CXX26AnnotationAttr *A = RV.getReflectedAnnotation();
    if (auto *RD = A->getArg()->getType()->getAsCXXRecordDecl();
        RD && RD->isLambda() && ResultTy->isPointerType())
      return extractLambda(Result, RD);

    if (!isExtractCompatible(C, A->getArg()->getType(), ResultTy,
                             /*TopLevelMatters=*/false))
      return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
          << 3 << A->getArg()->getType() << ReturnsLValue << ResultTy << Range;

    return SetAndSucceed(Result, A->getValue());
  }
  case ReflectionKind::Parameter: {
    ParmVarDecl *PVD = RV.getReflectedParameter();
    FunctionDecl *FD = cast<FunctionDecl>(PVD->getDeclContext());

    FunctionDecl *CurrentFD = nullptr;
    APValue Current;
    StackLocationExpr *SLE = StackLocationExpr::Create(C, SourceRange(), 1);
    if (Evaluator(Current, SLE, true) && Current.isReflectedDecl())
      CurrentFD = dyn_cast_or_null<FunctionDecl>(Current.getReflectedDecl());
    if (!CurrentFD)
      CurrentFD = dyn_cast<FunctionDecl>(Meta.CurrentCtx());

    if (!CurrentFD || CurrentFD->getCanonicalDecl() != FD->getCanonicalDecl())
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
          << (ReturnsLValue ? 1 : 0) << DescriptionOf(RV) << Range;
    assert(FD->getDefinition());
    PVD = FD->getDefinition()->getParamDecl(PVD->getFunctionScopeIndex());

    RV = APValue(ReflectionKind::Declaration, PVD);
    [[fallthrough]];
  }
  case ReflectionKind::Declaration: {
    ValueDecl *Decl = RV.getReflectedDecl();
    Meta.EnsureInstantiated(Decl, Args[1]->getSourceRange());

    if (auto *RD = Decl->getType()->getAsCXXRecordDecl();
        RD && RD->isLambda() && ResultTy->isPointerType())
      return extractLambda(Result, RD);

    if (isa<VarDecl, TemplateParamObjectDecl>(Decl)) {
      // This applies to reference variables too: their own lifetime and
      // constant-expression usability matter, independently of the referent.
      if (ReturnsLValue) {
        if (auto *VD = dyn_cast<VarDecl>(Decl);
            VD && !VD->isUsableInConstantExpressions(C)) {
          if (VD->hasGlobalStorage())
            return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
                << 1 << DescriptionOf(RV) << Range;

          // ExtractLValueExpr identifies locals in the active evaluator's
          // frames. A zero call index means the declaration was not found in
          // this evaluation, so its lifetime cannot have begun here.
          // A reference variable is checked below, from the lookup that
          // reaches the object it is bound to.
          APValue Lifetime;
          Expr *Probe = ExtractLValueExpr::Create(
              C, Range, VD->getType().getNonReferenceType(), VD);
          if (!VD->getType()->isReferenceType() &&
              !Evaluator(Lifetime, Probe, false))
            return true;
          if (!VD->getType()->isReferenceType() &&
              (!Lifetime.isLValue() || !Lifetime.getLValueCallIndex()))
            return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
                << 1 << DescriptionOf(RV) << Range;
        }
      }

      Expr *Synthesized;
      bool QualificationMayDiffer = false;
      if (isa<ReferenceType>(Decl->getType().getCanonicalType())) {
        // We have a reflection of an object with reference type.
        // Synthesize a 'DeclRefExpr' designating the object, such that constant
        // evaluation resolves the underlying referenced entity. The object
        // referred to is extracted, so only a qualification conversion from
        // the referenced type to the result type is allowed
        // ([meta.reflection.extract], extract-ref).
        ReturnsLValue = true;
        QualType Referee = Decl->getType().getNonReferenceType();
        if (!isExtractCompatible(C, Referee, ResultTy, ReturnsLValue))
          return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
              << 1 << Decl->getType() << 1 << ResultTy << Range;
        QualificationMayDiffer = true;

        NestedNameSpecifierLocBuilder NNSLocBuilder;
        if (auto *ParentClsDecl = dyn_cast_or_null<CXXRecordDecl>(
                Decl->getDeclContext())) {
          TypeSourceInfo *TSI = C.CreateTypeSourceInfo(
                  C.getCanonicalTagType(ParentClsDecl), 0);
          NNSLocBuilder.Make(C, TSI->getTypeLoc(), Range.getBegin());
        }
        auto *RefVD = dyn_cast<VarDecl>(Decl);
        bool InLiveFrame = false;
        if (RefVD && RefVD->hasLocalStorage() && !RefVD->isStaticLocal()) {
          // A local reference variable may live in an evaluation frame: reach
          // up the call stack for the object it is bound to. If the variable
          // is in no live frame the lookup falls back to the variable itself
          // (call index zero).
          Expr *FrameLookup = ExtractLValueExpr::Create(C, Range, Referee, Decl);
          APValue Bound;
          if (!Evaluator(Bound, FrameLookup, false))
            return true;
          InLiveFrame = Bound.isLValue() &&
                        !(Bound.getLValueBase().dyn_cast<const ValueDecl *>() ==
                              Decl &&
                          !Bound.getLValueCallIndex());
          if (InLiveFrame)
            Synthesized = FrameLookup;
          else if (!RefVD->isUsableInConstantExpressions(C) ||
                   // Usable only within its own function: the object it is
                   // bound to is an automatic one that no longer exists.
                   (RefVD->getEvaluatedValue() &&
                    RefVD->getEvaluatedValue()->containsAutomaticObject()))
            return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
                   << 1 << DescriptionOf(RV) << Range;
        }
        if (!InLiveFrame) {
          Synthesized = DeclRefExpr::Create(C, NNSLocBuilder.getTemporary(),
                                            SourceLocation(), Decl, false,
                                            Range.getBegin(), Referee,
                                            VK_LValue, Decl, nullptr);
        }
      } else if (auto *ArrTy = dyn_cast<ArrayType>(Decl->getType())) {
        QualType Elt = ArrTy->getElementType();
        if (auto *VD = dyn_cast<VarDecl>(Decl)) {
          if (VD->isConstexpr()) {
            Elt.addConst();
          }
        }

        ReturnsLValue = true;
        if (!RawResultTy->isPointerType() || !RawResultTy->getPointeeType().isAtLeastAsQualifiedAs(Elt, C))
          return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
              << 1 << C.getPointerType(Elt) << 1 << ResultTy << Range;

        NestedNameSpecifierLocBuilder NNSLocBuilder;
        if (auto *ParentClsDecl = dyn_cast_or_null<CXXRecordDecl>(
                Decl->getDeclContext())) {
          TypeSourceInfo *TSI = C.CreateTypeSourceInfo(
                  C.getCanonicalTagType(ParentClsDecl), 0);
          NNSLocBuilder.Make(C, TSI->getTypeLoc(), Range.getBegin());
        }

        APValue::LValuePathEntry Path[1] = {APValue::LValuePathEntry::ArrayIndex(0)};
        return SetAndSucceed(Result,
                             APValue(Decl, CharUnits::Zero(), Path, false));
      } else {
        // We have a reflection of a (possibly local) non-reference variable.
        // Synthesize an lvalue by reaching up the call stack.
        if (!isExtractCompatible(C, Decl->getType(), ResultTy, ReturnsLValue))
          return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
              << 0 << Decl->getType() << ReturnsLValue << ResultTy << Range;

        // The lvalue has the variable's own type; a qualification conversion to
        // the result type changes nothing about the value.
        Synthesized = ExtractLValueExpr::Create(C, Range, Decl->getType(), Decl);
      }

      if (!isa<ExtractLValueExpr>(Synthesized) && !QualificationMayDiffer &&
          Synthesized->getType().getCanonicalType().getTypePtr() !=
              ResultTy.getCanonicalType().getTypePtr())
        return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
            << 0 << Decl->getType() << ReturnsLValue << ResultTy << Range;
      return !Evaluator(Result, Synthesized, !ReturnsLValue);
    } else if (isa<BindingDecl>(Decl)) {
      return Diagnoser(Range.getBegin(),
                       diag::metafn_extract_structured_binding) << Range;

    } else if (ReturnsLValue) {
      // Only variables may be returned as LValues.
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
          << 1 << DescriptionOf(RV);
    } else if (isa<FieldDecl, CXXMethodDecl>(Decl)) { // Extracting a non-static member as a pointer.
      // Branching out for static member function
      // those would die in later code path otherwise...
      if (CXXMethodDecl* meth = dyn_cast<CXXMethodDecl>(Decl); meth && meth->isStatic()) {
        QualType funcPtrType = C.getPointerType(meth->getType());
        if (!isExtractCompatible(C, funcPtrType, ResultTy, false)) {
          return Diagnoser(Range.getBegin(), diag::metafn_extract_entity_type_mismatch) << ResultTy << DescriptionOf(RV) << funcPtrType << Range;
        }
        APValue StaticFuncPtrLV(Decl, CharUnits::Zero(), {}, false, false);
        return SetAndSucceed(Result, StaticFuncPtrLV);
      }

      if (auto *FD = dyn_cast<FieldDecl>(Decl); FD && FD->isBitField())
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract) << 2
            << DescriptionOf(RV) << Range;

      DeclContext *ObjDC = Decl->getDeclContext();
      while (ObjDC &&
             [](DeclContext *DC) {
               if (auto *RD = dyn_cast<CXXRecordDecl>(DC))
                 return RD->isAnonymousStructOrUnion();
               else return DC->isTransparentContext();
             }(ObjDC))
      if (isa<TranslationUnitDecl>(ObjDC))
        // Can happen if Target was a member of a static anonymous union at
        // namespace scope.
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract) << 2
            << "a field that is not a member of a class";
      else
        ObjDC = ObjDC->getParent();

      QualType MemPtrTy = C.getMemberPointerType(Decl->getType(), std::nullopt,
                                                 cast<CXXRecordDecl>(ObjDC));
      if (!isExtractCompatible(C, MemPtrTy, ResultTy, false))
        return Diagnoser(Range.getBegin(),
                         diag::metafn_extract_entity_type_mismatch)
            << ResultTy << DescriptionOf(RV) << MemPtrTy << Range;

      APValue MemPtrLV(Decl, false, ArrayRef<const CXXRecordDecl *> {});
      return SetAndSucceed(Result, MemPtrLV);
    } else if (auto *ECD = dyn_cast<EnumConstantDecl>(Decl)) {
      if (ECD->getType().getCanonicalType().getTypePtr() !=
          ResultTy.getCanonicalType().getTypePtr())
        return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
            << 2 << Decl->getType() << 0 << ResultTy << Range;

      return SetAndSucceed(Result, APValue(ECD->getInitVal()));
    } else {
      QualType FnPtrTy = C.getPointerType(Decl->getType());
      if (!isExtractCompatible(C, FnPtrTy, ResultTy, false))
        return Diagnoser(Range.getBegin(), diag::metafn_extract_type_mismatch)
            << 0 << Decl->getType() << ReturnsLValue << ResultTy << Range;

      return SetAndSucceed(Result, APValue(Decl, CharUnits::Zero(),
                           {}, false, false));
    }
  }
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:

  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_extract)
        << (ReturnsLValue ? 1 : 0) << DescriptionOf(RV) << Range;
  }
  llvm_unreachable("invalid reflection type");
}

template <AccessSpecifier Specifier>
bool is_ACCESS(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    bool HasTargetAccess = false;
    if (const Decl *D = findTypeDecl(RV.getReflectedType()))
      HasTargetAccess = (D->getAccess() == Specifier);

    return SetAndSucceed(Result, makeBool(C, HasTargetAccess));
  }
  case ReflectionKind::Declaration: {
    bool HasTargetAccess = (RV.getReflectedDecl()->getAccess() == Specifier);
    return SetAndSucceed(Result, makeBool(C, HasTargetAccess));
  }
  case ReflectionKind::Template: {
    const Decl *D = RV.getReflectedTemplate().getAsTemplateDecl();

    bool HasTargetAccess = (D->getAccess() == Specifier);
    return SetAndSucceed(Result, makeBool(C, HasTargetAccess));
  }
  case ReflectionKind::BaseSpecifier: {
    CXXBaseSpecifier *Base = RV.getReflectedBaseSpecifier();
    bool HasTargetAccess = (Base->getAccessSpecifier() == Specifier);
    return SetAndSucceed(Result, makeBool(C, HasTargetAccess));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Parameter:
  case ReflectionKind::Annotation:
  case ReflectionKind::Namespace:

    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("invalid reflection type");
}

template <AccessSpecifier AS>
static inline
bool is_ClassMember_ACCESS(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  [[maybe_unused]] bool scratch
    = is_class_member(Result, C, Meta, Evaluator, Diagnoser,
                      AllowInjection, ResultTy, Range, Args,
                      ContainingDecl);

  if (const bool isClassMember = Result.getInt().getBoolValue();isClassMember) {
    return is_ACCESS<AS>(Result, C, Meta, Evaluator, Diagnoser,
                                AllowInjection, ResultTy, Range, Args,
                                ContainingDecl);
  }
  // fallthrough: base-class relationship
  scratch = is_base(Result, C, Meta, Evaluator, Diagnoser,
                    AllowInjection, ResultTy, Range, Args,
                    ContainingDecl);
  if (const bool isBaseClass = Result.getInt().getBoolValue();isBaseClass) {
    return is_ACCESS<AS>(Result, C, Meta, Evaluator, Diagnoser,
                                AllowInjection, ResultTy, Range, Args,
                                ContainingDecl);
  }
  return false;
}

bool is_public(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
    return is_ClassMember_ACCESS<AS_public>(
      Result, C, Meta, Evaluator, Diagnoser,
      AllowInjection, ResultTy, Range, Args,
      ContainingDecl);
}

bool is_protected(APValue &Result, ASTContext &C, MetaActions &Meta,
                  EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                  QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                  Decl *ContainingDecl) {
  return is_ClassMember_ACCESS<AS_protected>(
    Result, C, Meta, Evaluator, Diagnoser,
    AllowInjection, ResultTy, Range, Args,
    ContainingDecl);
}

bool is_private(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  return is_ClassMember_ACCESS<AS_private>(
    Result, C, Meta, Evaluator, Diagnoser,
    AllowInjection, ResultTy, Range, Args,
    ContainingDecl);
}

bool is_virtual(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsVirtual = false;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Declaration: {
    if (auto *MD = dyn_cast<CXXMethodDecl>(RV.getReflectedDecl()))
      IsVirtual = MD->isVirtual();
    return SetAndSucceed(Result, makeBool(C, IsVirtual));
  }
  case ReflectionKind::BaseSpecifier: {
    IsVirtual = RV.getReflectedBaseSpecifier()->isVirtual();
    return SetAndSucceed(Result, makeBool(C, IsVirtual));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, IsVirtual));
  }
  llvm_unreachable("invalid reflection type");
}

bool is_pure_virtual(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsPureVirtual = false;
  if (RV.isReflectedDecl())
    if (const auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      IsPureVirtual = FD->isPureVirtual();

  return SetAndSucceed(Result, makeBool(C, IsPureVirtual));
}

bool is_override(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsOverride = false;
  if (RV.isReflectedDecl())
    if (auto *MD = dyn_cast<CXXMethodDecl>(RV.getReflectedDecl()))
      IsOverride = MD->size_overridden_methods() > 0;

  return SetAndSucceed(Result, makeBool(C, IsOverride));
}

bool is_deleted(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsDeleted = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      IsDeleted = FD->isDeleted();

  return SetAndSucceed(Result, makeBool(C, IsDeleted));
}

bool is_defaulted(APValue &Result, ASTContext &C, MetaActions &Meta,
                  EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                  QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                  Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsDefaulted = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      IsDefaulted = FD->getMostRecentDecl()->isDefaulted();

  return SetAndSucceed(Result, makeBool(C, IsDefaulted));
}

bool is_explicit(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsExplicit = false;
  if (RV.isReflectedDecl()) {
    if (auto *CtorD = dyn_cast<CXXConstructorDecl>(RV.getReflectedDecl()))
      IsExplicit = CtorD->getExplicitSpecifier().isExplicit();
    else if (auto *ConvD = dyn_cast<CXXConversionDecl>(RV.getReflectedDecl()))
      IsExplicit = ConvD->getExplicitSpecifier().isExplicit();
  }

  return SetAndSucceed(Result, makeBool(C, IsExplicit));
}

bool is_noexcept(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsNoexcept = false;
  if (RV.isReflectedType())
    IsNoexcept = isFunctionOrMethodNoexcept(RV.getReflectedType());
  else if (RV.isReflectedDecl()) {
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      Meta.EnsureInstantiationOfExceptionSpec(Range.getBegin(), FD);

    IsNoexcept = isFunctionOrMethodNoexcept(RV.getReflectedDecl()->getType());
  }

  return SetAndSucceed(Result, makeBool(C, IsNoexcept));
}

bool is_bit_field(APValue &Result, ASTContext &C, MetaActions &Meta,
                  EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                  QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                  Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl()) {
    if (const auto *FD = dyn_cast<FieldDecl>(RV.getReflectedDecl()))
      result = FD->isBitField();
    else if (const auto *BD = dyn_cast<BindingDecl>(RV.getReflectedDecl()))
      result = BD->getBinding()->refersToBitField();
  } else if (RV.isReflectedDataMemberSpec()) {
    result = RV.getReflectedDataMemberSpec()->BitWidth.has_value();
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_enumerator(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    result = isa<EnumConstantDecl>(RV.getReflectedDecl());

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_final(APValue &Result, ASTContext &C, MetaActions &Meta,
              EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
              QualType ResultTy, SourceRange Range,
              ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (auto *recordDecl =
            dyn_cast_or_null<CXXRecordDecl>(
                RV.getReflectedType()->getAsCXXRecordDecl())) {
      result = recordDecl->hasAttr<FinalAttr>();
    }
  } else if (RV.isReflectedDecl()) {
    if (auto * funcDecl = dyn_cast<CXXMethodDecl>(RV.getReflectedDecl())){
      result = funcDecl->hasAttr<FinalAttr>();
    }
    else if (auto * recordDecl = dyn_cast<CXXRecordDecl>(RV.getReflectedDecl())) {
      result = recordDecl->hasAttr<FinalAttr>();
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_const(APValue &Result, ASTContext &C, MetaActions &Meta,
              EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
              QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
              Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Type: {
    bool result = isConstQualifiedType(RV.getReflectedType());
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Declaration: {
    bool result = isConstQualifiedType(RV.getReflectedDecl()->getType());
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Object:
  case ReflectionKind::Value: {
    bool result = isConstQualifiedType(RV.getTypeOfReflectedResult(C));
    return SetAndSucceed(Result, makeBool(C, result));
  }
  }
  llvm_unreachable("invalid reflection type");
}

bool is_volatile(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:
    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Type: {
    bool result = isVolatileQualifiedType(RV.getReflectedType());

    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Declaration: {
    bool result = isVolatileQualifiedType(RV.getReflectedDecl()->getType());
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Object:
  case ReflectionKind::Value: {
    bool result = isVolatileQualifiedType(RV.getTypeOfReflectedResult(C));

    return SetAndSucceed(Result, makeBool(C, result));
  }
  }
  llvm_unreachable("invalid reflection type");
}

bool is_mutable_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsMutableMember = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FieldDecl>(RV.getReflectedDecl()))
      IsMutableMember = FD->isMutable();

  return SetAndSucceed(Result, makeBool(C, IsMutableMember));
}

bool is_lvalue_reference_qualified(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args,
                                   Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (const auto *FT = RV.getReflectedType()->getAs<FunctionProtoType>())
      result = (FT->getRefQualifier() == RQ_LValue);
  } else if (RV.isReflectedDecl()) {
    if (const auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      if (const auto *FT = FD->getType()->getAs<FunctionProtoType>())
        result = (FT->getRefQualifier() == RQ_LValue);
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_rvalue_reference_qualified(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args,
                                   Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (const auto *FT = RV.getReflectedType()->getAs<FunctionProtoType>())
      result = (FT->getRefQualifier() == RQ_RValue);
  } else if (RV.isReflectedDecl()) {
    if (const auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      if (const auto *FT = FD->getType()->getAs<FunctionProtoType>())
        result = (FT->getRefQualifier() == RQ_RValue);
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_static_storage_duration(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl()) {
    if (const auto *VD = dyn_cast<VarDecl>(RV.getReflectedDecl()))
      result = VD->getStorageDuration() == SD_Static;
    else if (isa<TemplateParamObjectDecl>(RV.getReflectedDecl()))
      result = true;
  } else if (RV.isReflectedObject()) {
    result = true;
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_thread_storage_duration(APValue &Result, ASTContext &C,
                                 MetaActions &Meta, EvalFn Evaluator,
                                 DiagFn Diagnoser, bool AllowInjection,
                                 QualType ResultTy, SourceRange Range,
                                 ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (const auto *VD = dyn_cast<VarDecl>(RV.getReflectedDecl()))
      result = VD->getStorageDuration() == SD_Thread;

  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_automatic_storage_duration(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl()) {
    if (const auto *VD = dyn_cast<VarDecl>(RV.getReflectedDecl()))
      result = VD->getStorageDuration() == SD_Automatic;
  }

  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_internal_linkage(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (NamedDecl *typeDecl =
            dyn_cast_or_null<NamedDecl>(findTypeDecl(RV.getReflectedType())))
      result = (typeDecl->getFormalLinkage() == Linkage::Internal);
  } else if (RV.isReflectedDecl()) {
    if (const auto *ND = dyn_cast<NamedDecl>(RV.getReflectedDecl()))
      result = (ND->getFormalLinkage() == Linkage::Internal);
  } else if (RV.isReflectedObject()) {
    if (APValue::LValueBase LVBase = RV.getReflectedObject().getLValueBase();
        LVBase.is<const ValueDecl *>()) {
      const ValueDecl *VD = LVBase.get<const ValueDecl *>();
      result = (VD->getFormalLinkage() == Linkage::Internal);
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_module_linkage(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (NamedDecl *typeDecl =
            dyn_cast_or_null<NamedDecl>(findTypeDecl(RV.getReflectedType())))
      result = (typeDecl->getFormalLinkage() == Linkage::Module);
  } else  if (RV.isReflectedDecl()) {
    if (const auto *ND = dyn_cast<NamedDecl>(RV.getReflectedDecl()))
      result = (ND->getFormalLinkage() == Linkage::Module);
  } else if (RV.isReflectedObject()) {
    if (APValue::LValueBase LVBase = RV.getReflectedObject().getLValueBase();
        LVBase.is<const ValueDecl *>()) {
      const ValueDecl *VD = LVBase.get<const ValueDecl *>();
      result = (VD->getFormalLinkage() == Linkage::Module);
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_external_linkage(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (NamedDecl *typeDecl =
            dyn_cast_or_null<NamedDecl>(findTypeDecl(RV.getReflectedType())))
      result = (typeDecl->getFormalLinkage() == Linkage::External ||
                typeDecl->getFormalLinkage() == Linkage::UniqueExternal);
  } else if (RV.isReflectedDecl()) {
    if (const auto *ND = dyn_cast<NamedDecl>(RV.getReflectedDecl()))
      result = (ND->getFormalLinkage() == Linkage::External ||
                ND->getFormalLinkage() == Linkage::UniqueExternal);
  } else if (RV.isReflectedObject()) {
    if (APValue::LValueBase LVBase = RV.getReflectedObject().getLValueBase();
        LVBase.is<const ValueDecl *>()) {
      const ValueDecl *VD = LVBase.get<const ValueDecl *>();
      result = (VD->getFormalLinkage() == Linkage::External ||
                VD->getFormalLinkage() == Linkage::UniqueExternal);
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool has_linkage(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    if (NamedDecl *typeDecl =
            dyn_cast_or_null<NamedDecl>(findTypeDecl(RV.getReflectedType())))
      result = typeDecl->hasLinkage();
  } else if (RV.isReflectedDecl()) {
    if (const auto *ND = dyn_cast<NamedDecl>(RV.getReflectedDecl()))
      result = ND->hasLinkage();
  } else if (RV.isReflectedObject()) {
    if (APValue::LValueBase LVBase = RV.getReflectedObject().getLValueBase();
        LVBase.is<const ValueDecl *>()) {
      const ValueDecl *VD = LVBase.get<const ValueDecl *>();
      result = (VD->hasLinkage());
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_class_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                     EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                     QualType ResultTy, SourceRange Range,
                     ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);
  APValue Scratch;
  bool result = false;

  decltype(Diagnoser) SwallowDiags {};
  if (!parent_of(Scratch, C, Meta, Evaluator, SwallowDiags, AllowInjection,
                 C.MetaInfoTy, Range, Args, ContainingDecl)) {
    assert(Scratch.isReflection());
    // For unscoped enumerators, parent_of will return its enumeration type
    // We need now to lookup context on that type
    if (Scratch.isReflectedType() && Scratch.getReflectedType()->isUnscopedEnumerationType()) {
      Decl *D = findTypeDecl(Scratch.getReflectedType());
      result = D && D->getDeclContext() && D->getDeclContext()->isRecord();
    } else {
      result = Scratch.isReflectedType() &&
              Scratch.getReflectedType()->isRecordType();
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_namespace_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue Scratch;
  bool result = false;

  decltype(Diagnoser) SwallowDiags {};
  if (!parent_of(Scratch, C, Meta, Evaluator, SwallowDiags, AllowInjection,
                 C.MetaInfoTy, Range, Args, ContainingDecl)) {
    assert(Scratch.isReflection());
    result = Scratch.isReflectedNamespace();
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_nonstatic_data_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                              EvalFn Evaluator, DiagFn Diagnoser,
                              bool AllowInjection, QualType ResultTy,
                              SourceRange Range, ArrayRef<Expr *> Args,
                              Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl()) {
    if (auto *FD = dyn_cast<FieldDecl>(RV.getReflectedDecl())) {
      // Unnamed bit-fields are not members, but just about every other field
      // should be a nonstatic data member.
      result = (!FD->isBitField() || FD->getIdentifier());
    }
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_static_member(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Declaration: {
    const ValueDecl *D = cast<ValueDecl>(RV.getReflectedDecl());
    if (const auto *MD = dyn_cast<CXXMethodDecl>(D))
      result = MD->isStatic();
    else if (const auto *VD = dyn_cast<VarDecl>(D))
      result = VD->isStaticDataMember();
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Template: {
    const Decl *D = RV.getReflectedTemplate().getAsTemplateDecl();
    if (const auto *FTD = dyn_cast<FunctionTemplateDecl>(D)) {
      if (const auto *MD = dyn_cast<CXXMethodDecl>(FTD->getTemplatedDecl()))
        result = MD->isStatic();
    } else if (const auto *VTD = dyn_cast<VarTemplateDecl>(D)) {
      if (const auto *VD = dyn_cast<VarDecl>(VTD->getTemplatedDecl()))
        result = VD->isStaticDataMember();
    }
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, result));
    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("unknown reflection kind");
}

bool is_base(APValue &Result, ASTContext &C, MetaActions &Meta,
             EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
             QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
             Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedBaseSpecifier()));
}

bool is_data_member_spec(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedDataMemberSpec()));
}

bool is_namespace(APValue &Result, ASTContext &C, MetaActions &Meta,
                  EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                  QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                  Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedNamespace()));
}

bool is_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    result = isa<const FunctionDecl>(RV.getReflectedDecl());
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_variable(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    result = isa<const VarDecl>(RV.getReflectedDecl());
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_type(APValue &Result, ASTContext &C, MetaActions &Meta,
             EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
             QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
             Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedType()));
}

bool is_alias(APValue &Result, ASTContext &C, MetaActions &Meta,
              EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
              QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
              Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    bool result = isTypeAlias(RV.getReflectedType());
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Namespace: {
    bool result = isa<NamespaceAliasDecl>(RV.getReflectedNamespace());
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Template: {
    TemplateDecl *TDecl = RV.getReflectedTemplate().getAsTemplateDecl();
    bool result = isa<TypeAliasTemplateDecl>(TDecl);
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Declaration:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Parameter:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("unknown reflection kind");
}

bool is_complete_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedType()) {
    // Desugar aliases first (exactly as the members_of family does): on a
    // TypedefType, findTypeDecl returns the alias declaration, for which
    // EnsureInstantiated is a no-op -- a never-yet-instantiated (but
    // perfectly instantiable) specialization named through an alias then
    // wrongly reported as incomplete.
    QualType QT = desugarType(RV.getReflectedType(), /*UnwrapAliases=*/true,
                              /*DropCV=*/false, /*DropRefs=*/false);

    // If this is a declared type with a reachable definition, ensure that the
    // type is instantiated.
    if (Decl *typeDecl = findTypeDecl(QT))
      (void) Meta.EnsureInstantiated(typeDecl, Range);

    result = !isIncompleteInReflectionContext(C, QT);
  }
  return SetAndSucceed(Result, makeBool(C, result));
}

static bool is_closure_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsClosure = false;
  if (RV.isReflectedType()) {
    QualType QT = desugarType(RV.getReflectedType(), /*UnwrapAliases=*/true,
                              /*DropCV=*/false, /*DropRefs=*/false);
    if (const auto *RD = QT->getAsCXXRecordDecl())
      IsClosure = RD->isLambda();
  }
  return SetAndSucceed(Result, makeBool(C, IsClosure));
}

bool has_complete_definition(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
    if (Decl *typeDecl = findTypeDecl(RV.getReflectedType())) {
      if (auto *TD = dyn_cast<TagDecl>(typeDecl))
        result = (TD->getDefinition() != nullptr &&
                  !TD->getDefinition()->isBeingDefined());
    }
    break;
  case ReflectionKind::Declaration: {
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      result = (FD->getDefinition() != nullptr &&
                FD->getDefinition()->hasBody());
    break;
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    break;
    break;
  }

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_enumerable_type(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  if (RV.isReflectedType())
    RV = makeReflection(desugarType(RV.getReflectedType(),
                                    /*UnwrapAliases=*/true, /*DropCV=*/true,
                                    /*DropRefs=*/false));

  bool result = false;
  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type:
    if (Decl *typeDecl = findTypeDecl(RV.getReflectedType())) {
      if (auto *TD = dyn_cast<TagDecl>(typeDecl)) {
        (void) Meta.EnsureInstantiated(TD, Range);
        result = (isReflectionDefinitionVisible(C, TD) &&
                  TD->getDefinition() != nullptr &&
                  !TD->getDefinition()->isBeingDefined());
      }
    }
    break;
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Declaration:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    break;
    break;
  }

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range,
                 ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedTemplate()));
}

bool is_function_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsFnTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    IsFnTemplate = isa<FunctionTemplateDecl>(TD);
  }
  return SetAndSucceed(Result, makeBool(C, IsFnTemplate));
}

bool is_variable_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsVarTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    IsVarTemplate = isa<VarTemplateDecl>(TD);
  }
  return SetAndSucceed(Result, makeBool(C, IsVarTemplate));
}

bool is_class_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsClsTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    IsClsTemplate = isa<ClassTemplateDecl>(TD);
  }
  return SetAndSucceed(Result, makeBool(C, IsClsTemplate));
}

bool is_alias_template(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                       QualType ResultTy, SourceRange Range,
                       ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsAliasTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    IsAliasTemplate = TD->isTypeAlias();
  }
  return SetAndSucceed(Result, makeBool(C, IsAliasTemplate));
}

bool is_conversion_function_template(APValue &Result, ASTContext &C,
                                     MetaActions &Meta, EvalFn Evaluator,
                                     DiagFn Diagnoser, bool AllowInjection,
                                     QualType ResultTy, SourceRange Range,
                                     ArrayRef<Expr *> Args,
                                     Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsConversionTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
      IsConversionTemplate = isa<CXXConversionDecl>(FTD->getTemplatedDecl());
  }
  return SetAndSucceed(Result, makeBool(C, IsConversionTemplate));
}

bool is_operator_function_template(APValue &Result, ASTContext &C,
                                   MetaActions &Meta, EvalFn Evaluator,
                                   DiagFn Diagnoser, bool AllowInjection,
                                   QualType ResultTy, SourceRange Range,
                                   ArrayRef<Expr *> Args,
                                   Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsOperatorTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
      IsOperatorTemplate = (FTD->getTemplatedDecl()->getOverloadedOperator() !=
                            OO_None);
  }
  return SetAndSucceed(Result, makeBool(C, IsOperatorTemplate));
}

bool is_literal_operator_template(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsLiteralOperator = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
      IsLiteralOperator = FTD->getDeclName().getNameKind() ==
                          DeclarationName::CXXLiteralOperatorName;
  }
  return SetAndSucceed(Result, makeBool(C, IsLiteralOperator));
}

bool is_constructor_template(APValue &Result, ASTContext &C,
                             MetaActions &Meta, EvalFn Evaluator,
                             DiagFn Diagnoser, bool AllowInjection,
                             QualType ResultTy, SourceRange Range,
                             ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsCtorTemplate = false;
  if (RV.isReflectedTemplate()) {
    const TemplateDecl *TD = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TD))
      IsCtorTemplate = isa<CXXConstructorDecl>(FTD->getTemplatedDecl());
  }
  return SetAndSucceed(Result, makeBool(C, IsCtorTemplate));
}

bool is_concept(APValue &Result, ASTContext &C, MetaActions &Meta,
                EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsConcept = false;
  if (RV.isReflectedTemplate())
    IsConcept = isa<ConceptDecl>(RV.getReflectedTemplate().getAsTemplateDecl());

  return SetAndSucceed(Result, makeBool(C, IsConcept));
}

bool is_structured_binding(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    result = isa<BindingDecl>(RV.getReflectedDecl());

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_value(APValue &Result, ASTContext &C, MetaActions &Meta,
              EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
              QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
              Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedValue()));
}

bool is_object(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsObject = RV.isReflectedObject();
  if (RV.isReflectedDecl())
    IsObject = isa<TemplateParamObjectDecl>(RV.getReflectedDecl());

  return SetAndSucceed(Result, makeBool(C, IsObject));
}

bool has_template_arguments(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();
    bool result = isTemplateSpecialization(QT);
    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Declaration: {
    bool result = false;

    Decl *D = RV.getReflectedDecl();
    if (auto *FD = dyn_cast<FunctionDecl>(D))
      result = (FD->getTemplateSpecializationArgs() != nullptr);
    else if (auto *VTSD = dyn_cast<VarTemplateSpecializationDecl>(D))
      result = VTSD->getTemplateArgs().size() > 0;

    return SetAndSucceed(Result, makeBool(C, result));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("unknown reflection kind");
}

bool has_default_member_initializer(APValue &Result, ASTContext &C,
                                    MetaActions &Meta, EvalFn Evaluator,
                                    DiagFn Diagnoser, bool AllowInjection,
                                    QualType ResultTy, SourceRange Range,
                                    ArrayRef<Expr *> Args,
                                    Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool HasInitializer = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FieldDecl>(RV.getReflectedDecl()))
      HasInitializer = FD->hasInClassInitializer();

  return SetAndSucceed(Result, makeBool(C, HasInitializer));
}

bool is_conversion_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsConversion = false;
  if (RV.isReflectedDecl())
    IsConversion = isa<CXXConversionDecl>(RV.getReflectedDecl());

  return SetAndSucceed(Result, makeBool(C, IsConversion));
}

bool is_operator_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsOperator = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      IsOperator = (FD->getOverloadedOperator() != OO_None);

  return SetAndSucceed(Result, makeBool(C, IsOperator));
}

bool is_literal_operator(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsLiteralOperator = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      IsLiteralOperator = FD->getDeclName().getNameKind() ==
                          DeclarationName::CXXLiteralOperatorName;

  return SetAndSucceed(Result, makeBool(C, IsLiteralOperator));
}

bool is_constructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::Template:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:
    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Declaration: {
    bool result = isa<CXXConstructorDecl>(RV.getReflectedDecl());
    return SetAndSucceed(Result, makeBool(C, result));
  }
    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("invalid reflection type");
}

bool is_default_constructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (auto *CtorD = dyn_cast<CXXConstructorDecl>(RV.getReflectedDecl()))
      result = CtorD->isDefaultConstructor();

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_copy_constructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (auto *CtorD = dyn_cast<CXXConstructorDecl>(RV.getReflectedDecl()))
      result = CtorD->isCopyConstructor();

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_move_constructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (auto *CtorD = dyn_cast<CXXConstructorDecl>(RV.getReflectedDecl()))
      result = CtorD->isMoveConstructor();

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_assignment(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      result = (FD->getOverloadedOperator() == OO_Equal);

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_copy_assignment(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (auto *MD = dyn_cast<CXXMethodDecl>(RV.getReflectedDecl()))
      result = MD->isCopyAssignmentOperator();

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_move_assignment(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                        QualType ResultTy, SourceRange Range,
                        ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedDecl())
    if (auto *MD = dyn_cast<CXXMethodDecl>(RV.getReflectedDecl()))
      result = MD->isMoveAssignmentOperator();

  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_destructor(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:
    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Declaration: {
    bool result = isa<CXXDestructorDecl>(RV.getReflectedDecl());
    return SetAndSucceed(Result, makeBool(C, result));
  }
    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("invalid reflection type");
}

bool is_special_member_function(APValue &Result, ASTContext &C,
                                MetaActions &Meta, EvalFn Evaluator,
                                DiagFn Diagnoser, bool AllowInjection,
                                QualType ResultTy, SourceRange Range,
                                ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:
    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Declaration: {
    bool IsSpecial = false;
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl()))
      IsSpecial = isSpecialMember(FD);

    return SetAndSucceed(Result, makeBool(C, IsSpecial));
  }
  case ReflectionKind::Template: {
    bool result = false;
    TemplateDecl *TDecl = RV.getReflectedTemplate().getAsTemplateDecl();
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(TDecl))
      result = isSpecialMember(FTD->getTemplatedDecl());
    return SetAndSucceed(Result, makeBool(C, result));
  }
    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("invalid reflection type");
}

bool is_user_provided(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsUserProvided = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl())) {
      FD = cast<FunctionDecl>(FD->getFirstDecl());
      IsUserProvided = !(FD->isImplicit() || FD->isDeleted() ||
                         FD->isDefaulted());
    }

  return SetAndSucceed(Result, makeBool(C, IsUserProvided));
}

bool is_user_declared(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool IsUserDeclared = false;
  if (RV.isReflectedDecl())
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl())) {
      FD = cast<FunctionDecl>(FD->getFirstDecl());
      IsUserDeclared = !(FD->isImplicit());
    }

  return SetAndSucceed(Result, makeBool(C, IsUserDeclared));
}

bool reflect_result(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue ArgTy;
  if (!Evaluator(ArgTy, Args[0], true))
    return true;
  assert(ArgTy.isReflectedType());
  bool IsLValue = isa<ReferenceType>(ArgTy.getReflectedType());

  if (!IsLValue && !ArgTy.getReflectedType()->isStructuralType())
    return Diagnoser(Range.getBegin(), diag::metafn_value_not_structural_type)
        << ArgTy.getReflectedType() << Range;

  // Validate values as template arguments below, rather than first requiring
  // them to be constant expressions in the current evaluation. That earlier
  // check would make a pointer to a local, whether a value of its own or held
  // by a class value, hard-error before the metafunction can throw its required
  // exception (reflect_constant throws unless TCls<V> would be valid).
  APValue Arg;
  if (!Evaluator(Arg, Args[1], IsLValue ? 0 : 2))
    return true;

  // Construct an expression whose result is 'Arg', and evaluate it to check if
  // it's an allowed result of a constant template argument.
  //
  // This is just a hack to get 'CheckConstantExpression' in ExprConstant.cpp
  // called on 'Arg', to diagnose cases like string literals and temporaries
  // that aren't allowed in template arguments.
  //
  // The expression is constructed in three layers:
  // - A ConstantExpr to hold 'Arg'
  // - An OpaqueValueExpr to act as the ConstantExpr's subexpression (we can
  //   otherwise ICE when e.g., checking source location of the ConstantExpr)
  // - An OpaqueValueExpr wrapper around the ConstantExpr to prevent
  //   EvaluateAsConstantExpr from grabbing 'Arg' and short-circuiting the
  //   evaluation (and, more imporantly, the result validation).
  Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(), Args[1]->getType(),
                                      IsLValue ? VK_LValue : VK_PRValue);
  {
    Expr *CE = ConstantExpr::Create(C, OVE, Arg);
    OVE = new (C) OpaqueValueExpr(Range.getBegin(), Args[1]->getType(),
                                  CE->getValueKind(), OK_Ordinary, CE);
  }
  {
    Expr::EvalResult Discarded;

    ConstantExprKind CEKind = (OVE->getType()->isRecordType() && !IsLValue) ?
                              ConstantExprKind::ClassTemplateArgument :
                              ConstantExprKind::NonClassTemplateArgument;
    if (!OVE->EvaluateAsConstantExpr(Discarded, C, CEKind))
      return Diagnoser(Range.getBegin(), diag::metafn_result_not_representable)
          << (IsLValue ? 1 : 0) << Range;
  }

  // If this is an lvalue to a function, promote the result to reflect
  // the declaration.
  if (OVE->getType()->isFunctionType() && Arg.isLValue() &&
      Arg.getLValueOffset().isZero())
    if (!Arg.hasLValuePath() || Arg.getLValuePath().size() == 0)
      if (APValue::LValueBase LVBase = Arg.getLValueBase();
          LVBase.is<const ValueDecl *>())
        return SetAndSucceed(
            Result,
            makeReflection(
                const_cast<ValueDecl *>(LVBase.get<const ValueDecl *>())));

  QualType ReflTy = ArgTy.getReflectedType();
  if (!IsLValue && ReflTy->isRecordType()) {
    auto *TPO = C.getTemplateParamObjectDecl(ReflTy, Arg);
    Arg = APValue(APValue::LValueBase{TPO}, CharUnits::Zero(), {}, false,
                  false);
    ReflTy = QualType{};
  }

  return SetAndSucceed(Result, Arg.Lift(ReflTy));
}

// The caller supplies converted leaf values in row-major order. In particular,
// class values are read directly, without creating intermediate class TPOs.
bool reflect_array_object(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  APValue Leaf, Rank, Count;
  if (!Evaluator(Leaf, Args[0], true) ||
      !Evaluator(Rank, Args[2], true) ||
      !Evaluator(Count, Args[4], true))
    return true;
  if (!Leaf.isReflectedType())
    return DiagnoseReflectionKind(Diagnoser, Range, "a type",
                                  DescriptionOf(Leaf));
  QualType LeafTy = C.getCanonicalType(Leaf.getReflectedType());
  if (!LeafTy->isStructuralType() || LeafTy->isArrayType())
    return Diagnoser(Range.getBegin(), diag::metafn_value_not_structural_type)
        << LeafTy << Range;
  if (!Args[3]->getType()->isPointerType() ||
      !C.hasSameUnqualifiedType(Args[3]->getType()->getPointeeType(), LeafTy))
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "array buffer has incorrect leaf type");

  auto Read = [&](Expr *Buffer, QualType Ty, uint64_t Index, APValue &Value) {
    if (Buffer->isGLValue())
      Buffer = ImplicitCastExpr::Create(
          C, Buffer->getType(), CK_LValueToRValue, Buffer, nullptr, VK_PRValue,
          FPOptionsOverride());
    Expr *Idx = IntegerLiteral::Create(
        C, llvm::APInt(C.getTypeSize(C.getSizeType()), Index), C.getSizeType(),
        Range.getBegin());
    Expr *Elt = new (C) ArraySubscriptExpr(Buffer, Idx, Ty, VK_LValue,
                                          OK_Ordinary, Range.getBegin());
    if (Ty->isRecordType() || Ty->isNullPtrType())
      return Evaluator(Value, Elt, true);
    // Load in the active evaluation, then validate the resulting leaf as a
    // template argument below. A premature constant-expression result check
    // would hard-error on local pointers before we can throw meta::exception.
    Elt = ImplicitCastExpr::Create(
        C, Ty.getUnqualifiedType(), CK_LValueToRValue, Elt, nullptr, VK_PRValue,
        FPOptionsOverride());
    return Evaluator(Value, Elt, false);
  };
  uint64_t NumDims = Rank.getInt().getZExtValue();
  uint64_t NumLeaves = Count.getInt().getZExtValue();
  if (!NumDims || !NumLeaves)
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "array object requires nonzero extents");
  SmallVector<uint64_t, 4> Dims;
  uint64_t Product = 1;
  for (uint64_t I = 0; I != NumDims; ++I) {
    APValue Extent;
    if (!Read(Args[1], Args[1]->getType()->getPointeeType(), I, Extent))
      return true;
    uint64_t N = Extent.getInt().getZExtValue();
    if (!N || N > NumLeaves / Product)
      return Meta.ThrowMetaException(Range.getBegin(),
                                     "array extents do not match buffer size");
    Product *= N;
    Dims.push_back(N);
  }
  if (Product != NumLeaves)
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "array extents do not match buffer size");

  SmallVector<APValue, 8> Values;
  for (uint64_t I = 0; I != NumLeaves; ++I) {
    APValue Value;
    if (!Read(Args[3], Args[3]->getType()->getPointeeType(), I, Value))
      return true;
    // Apply the same template-argument value validation as reflect_constant,
    // including pointer members of structural class leaves.
    Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(), LeafTy, VK_PRValue);
    Expr *CE = ConstantExpr::Create(C, OVE, Value);
    OVE = new (C) OpaqueValueExpr(Range.getBegin(), LeafTy, VK_PRValue,
                                 OK_Ordinary, CE);
    Expr::EvalResult Discarded;
    auto Kind = LeafTy->isRecordType()
                    ? ConstantExprKind::ClassTemplateArgument
                    : ConstantExprKind::NonClassTemplateArgument;
    if (!OVE->EvaluateAsConstantExpr(Discarded, C, Kind))
      return Diagnoser(Range.getBegin(), diag::metafn_result_not_representable)
          << 0 << Range;
    Values.push_back(std::move(Value));
  }

  uint64_t Next = 0;
  std::function<APValue(unsigned)> Build = [&](unsigned Depth) -> APValue {
    if (Depth == Dims.size())
      return std::move(Values[Next++]);
    unsigned N = Dims[Depth];
    APValue Array(APValue::UninitArray{}, N, N);
    for (unsigned I = 0; I != N; ++I)
      Array.getArrayInitializedElt(I) = Build(Depth + 1);
    return Array;
  };
  QualType Ty = LeafTy;
  for (uint64_t N : llvm::reverse(Dims))
    Ty = C.getConstantArrayType(Ty, llvm::APInt(64, N), nullptr,
                               ArraySizeModifier::Normal, 0);
  APValue Value = Build(0);
  auto *TPO = C.getTemplateParamObjectDecl(Ty, Value);
  return SetAndSucceed(
      Result, APValue(APValue::LValueBase{TPO}, CharUnits::Zero(), {}, false,
                      false).Lift(QualType{}));
}

bool data_member_spec(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue Scratch;
  size_t ArgIdx = 0;

  // Extract the data member type.
  if (!Evaluator(Scratch, Args[ArgIdx++], true) || !Scratch.isReflectedType())
    return true;
  QualType MemberTy = Scratch.getReflectedType();

  // Evaluate whether a member name was provided.
  std::optional<std::string> Name;
  if (!Evaluator(Scratch, Args[ArgIdx++], true))
    return true;

  // Evaluate the given name. Miserably inefficient, but gets the job done.
  if (static_cast<bool>(Scratch.getInt().getExtValue())) {
    // Evaluate 'name' length.
    if (!Evaluator(Scratch, Args[ArgIdx++], true))
      return true;
    size_t nameLen = Scratch.getInt().getExtValue();
    Name.emplace(nameLen, '\0');

    // Evaluate the character type.
    if (!Evaluator(Scratch, Args[ArgIdx++], true))
      return true;
    QualType CharTy = Scratch.getReflectedType();

    // Evaluate the data contents.
    for (uint64_t k = 0; k < nameLen; ++k) {
      llvm::APInt Idx(C.getTypeSize(C.getSizeType()), k, false);
      Expr *Synthesized = IntegerLiteral::Create(C, Idx, C.getSizeType(),
                                                 Args[ArgIdx]->getExprLoc());

      Synthesized = new (C) ArraySubscriptExpr(Args[ArgIdx], Synthesized,
                                               CharTy, VK_LValue, OK_Ordinary,
                                               Range.getBegin());
      if (Synthesized->isValueDependent() || Synthesized->isTypeDependent())
        return true;

      if (!Evaluator(Scratch, Synthesized, true))
        return true;

      (*Name)[k] = static_cast<char>(Scratch.getInt().getExtValue());
    }
    ArgIdx++;
  } else {
    ArgIdx += 3;
  }

  // Validate the name as an identifier.
  if (Name) {
    Lexer Lex(Range.getBegin(), C.getLangOpts(), Name->data(), Name->data(),
              Name->data() + Name->size(), false);
    if (Name->find('\\') != std::string::npos ||
        !Lex.validateIdentifier(*Name) ||
        C.Idents.get(*Name).getTokenID() != tok::identifier)
      return Diagnoser(Range.getBegin(), diag::metafn_name_invalid_identifier)
          << *Name << Range;
  }

  // Evaluate whether an alignment was provided.
  std::optional<size_t> Alignment;
  if (!Evaluator(Scratch, Args[ArgIdx++], true))
    return true;

  if (static_cast<bool>(Scratch.getInt().getExtValue())) {
    // Evaluate 'alignment' value.
    if (!Evaluator(Scratch, Args[ArgIdx], true))
      return true;
    int alignment = Scratch.getInt().getExtValue();

    if (alignment < 0)
      return true;
    Alignment = static_cast<size_t>(alignment);
  }
  ArgIdx++;

  // Evaluate whether a bit width was provided.
  std::optional<size_t> BitWidth;
  if (!Evaluator(Scratch, Args[ArgIdx++], true))
    return true;

  if (static_cast<bool>(Scratch.getInt().getExtValue())) {
    // Evaluate 'width' value.
    if (!Evaluator(Scratch, Args[ArgIdx], true))
      return true;
    int width = Scratch.getInt().getExtValue();

    if (width < 0)
      return true;
    BitWidth = static_cast<size_t>(width);
  }
  ArgIdx++;

  // Evaluate whether the "no_unique_address" attribute should apply.
  if (!Evaluator(Scratch, Args[ArgIdx++], true))
    return true;
  bool NoUniqueAddress = Scratch.getInt().getBoolValue();

  // Next is `N` and then { annotation_i, ..., annotation_N }
  if (!Evaluator(Scratch, Args[ArgIdx++], true))
    return true;
  llvm::SmallVector<APValue *, 2> Annotations;
  if (int64_t N = Scratch.getInt().getExtValue(); N > 0) {
    for (int64_t i = 0; i < N; ++i) {
      llvm::APInt Idx(C.getTypeSize(C.getSizeType()), i, false);
      Expr *indexExpr = IntegerLiteral::Create(C, Idx, C.getSizeType(),
                                               Args[ArgIdx]->getExprLoc());
      Expr *arraySubExpr = new (C) ArraySubscriptExpr(
          Args[ArgIdx], indexExpr, C.MetaInfoTy, VK_LValue, OK_Ordinary,
          Range.getBegin());
      if (!Evaluator(Scratch, arraySubExpr, true))
        return true;
      if (!Scratch.isReflectedValue() && !Scratch.isReflectedObject())
        return DiagnoseReflectionKind(Diagnoser, Range,
                                      "a reflected constant",
                                      DescriptionOf(Scratch));
      QualType AnnotationTy = Scratch.getTypeOfReflectedResult(C);
      if (AnnotationTy->isArrayType())
        return DiagnoseReflectionKind(Diagnoser, Range,
                                      "a non-array reflected constant",
                                      DescriptionOf(Scratch));
      Annotations.push_back(new (C) APValue(Scratch));
    }
  }
  ArgIdx++;

  TagDataMemberSpec *TDMS = new (C) TagDataMemberSpec {
    MemberTy, Name, Alignment, BitWidth, NoUniqueAddress, Annotations
  };
  return SetAndSucceed(Result, makeReflection(TDMS));
}

bool define_aggregate(APValue &Result, ASTContext &C, MetaActions &Meta,
                      EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                      QualType ResultTy, SourceRange Range,
                      ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue Scratch;
  if (!Evaluator(Scratch, Args[0], true))
    return true;
  if (!Scratch.isReflectedType())
    return DiagnoseReflectionKind(Diagnoser, Range, "a class type",
                                  DescriptionOf(Scratch));

  QualType ToComplete = Scratch.getReflectedType();
  if (!ToComplete->isRecordType())
    return DiagnoseReflectionKind(Diagnoser, Range, "a class type",
                                  DescriptionOf(Scratch));

  if (ToComplete.isConstQualified() || ToComplete.isVolatileQualified())
    return DiagnoseReflectionKind(Diagnoser, Range, "a cv-unqualified class type",
                                  DescriptionOf(Scratch));

  // Evaluate the number of members provided.
  if (!Evaluator(Scratch, Args[1], true))
    return true;
  size_t NumMembers = static_cast<size_t>(Scratch.getInt().getExtValue());

  SmallVector<TagDataMemberSpec *, 4> MemberSpecs;
  llvm::FoldingSetNodeID ID;
  llvm::StringSet<> MemberNames;
  for (size_t k = 0; k < NumMembers; ++k) {
    // Extract the reflection from the list of member specs.
    llvm::APInt Idx(C.getTypeSize(C.getSizeType()), k, false);
    Expr *Synthesized = IntegerLiteral::Create(C, Idx, C.getSizeType(),
                                               Args[2]->getExprLoc());

    Synthesized = new (C) ArraySubscriptExpr(Args[2], Synthesized, C.MetaInfoTy,
                                             VK_LValue, OK_Ordinary,
                                             Range.getBegin());
    if (Synthesized->isValueDependent() || Synthesized->isTypeDependent())
      return true;

    if (!Evaluator(Scratch, Synthesized, true))
      return true;
    if (!Scratch.isReflectedDataMemberSpec())
      return DiagnoseReflectionKind(Diagnoser, Range,
                                    "a description of a data member",
                                    DescriptionOf(Scratch));
    MemberSpecs.push_back(Scratch.getReflectedDataMemberSpec());
    Scratch.Profile(ID);

    if (Decl *TypeDecl = findTypeDecl(C.getBaseElementType(MemberSpecs.back()->Ty)))
      (void)Meta.EnsureInstantiated(TypeDecl, Range);
    if (MemberSpecs.back()->Ty->isIncompleteType())
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
          << 4 << 0 << Range;

    if (MemberSpecs.back()->Name && *MemberSpecs.back()->Name != "_" &&
        !MemberNames.insert(*MemberSpecs.back()->Name).second)
      return Diagnoser(Range.getBegin(), diag::metafn_duplicate_member_names)
          << *MemberSpecs.back()->Name << Range;
  }
  unsigned MemberSpecHash = ID.ComputeHash();

  CXXRecordDecl *IncompleteDecl;
  {
    NamedDecl *ND;
    if (!ToComplete->isIncompleteType(&ND)) {
      // NOTE: Uncomment following lines for 'define_aggregate' idempotency.
      /*unsigned PriorHash;
      if (C.checkClassMemberSpecHash(ToComplete, PriorHash) &&
          MemberSpecHash == PriorHash)
        return SetAndSucceed(Result, makeReflection(ToComplete));
      else*/
        return Diagnoser(Range.getBegin(), diag::metafn_already_complete_type)
          << ToComplete << Range;
    }
    IncompleteDecl = cast<CXXRecordDecl>(ND);
  }

  if (!AllowInjection)
    return Diagnoser(Range.getBegin(),
                     diag::metafn_injected_decl_non_plainly_consteval);

  CXXRecordDecl *Definition = Meta.DefineAggregate(IncompleteDecl, MemberSpecs,
                                                   ContainingDecl,
                                                   Range.getBegin());
  if (!Definition)
    return true;

  recordReflectionInjection(C, Definition);
  C.recordClassMemberSpecHash(ToComplete, MemberSpecHash);
  return SetAndSucceed(Result, makeReflection(ToComplete));
}

bool offset_of(APValue &Result, ASTContext &C, MetaActions &Meta,
               EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
               QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
               Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[1], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:
    return DiagnoseReflectionKind(Diagnoser, Range, "a non-static data member",
                                  DescriptionOf(RV));
  case ReflectionKind::Declaration: {
    if (const FieldDecl *FD = dyn_cast<FieldDecl>(RV.getReflectedDecl())) {
      if (!FD->getParent()->isCompleteDefinition())
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
               << 5 << 0 << Range;
      size_t Offset = getBitOffsetOfField(C, FD) / C.getTypeSize(C.CharTy);
      return SetAndSucceed(Result, APValue(C.MakeIntValue(Offset, ResultTy)));
    }
    return DiagnoseReflectionKind(Diagnoser, Range, "a non-static data member",
                                  DescriptionOf(RV));
  }
  case ReflectionKind::BaseSpecifier: {
    CXXBaseSpecifier *Base = RV.getReflectedBaseSpecifier();
    if (Base->isVirtual() && Base->getDerived()->isAbstract())
      return Diagnoser(Range.getBegin(),
                       diag::metafn_offset_virtual_base_of_abstract)
          << Range;

    if (!Base->getDerived()->isCompleteDefinition())
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
             << 5 << 0 << Range;
    size_t Offset = getOffsetOfBase(C, Base);
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Offset, ResultTy)));
  }
  }
  llvm_unreachable("unknown reflection kind");
}

bool size_of(APValue &Result, ASTContext &C, MetaActions &Meta,
             EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
             QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
             Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.getSizeType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  if (RV.isReflectedBaseSpecifier())
    RV = makeReflection(RV.getReflectedBaseSpecifier()->getType());

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();

    NamedDecl *typeDecl = findTypeDecl(RV.getReflectedType());
    if (typeDecl)
      Meta.EnsureInstantiated(typeDecl, Range);

    if (isIncompleteInReflectionContext(C, QT))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
          << 4 << 0 << Range;

    size_t Sz = C.getTypeSizeInChars(QT).getQuantity();
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::Object:
  case ReflectionKind::Value: {
    QualType QT = RV.getTypeOfReflectedResult(C);
    size_t Sz = C.getTypeSizeInChars(QT).getQuantity();
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::Declaration: {
    ValueDecl *VD = RV.getReflectedDecl();
    size_t Sz = C.getTypeSizeInChars(VD->getType()).getQuantity();
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::DataMemberSpec: {
    TagDataMemberSpec *TDMS = RV.getReflectedDataMemberSpec();
    size_t Sz = C.getTypeSizeInChars(TDMS->Ty).getQuantity();
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::Null:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:

  case ReflectionKind::Annotation:
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 3 << DescriptionOf(RV);
  }
  llvm_unreachable("unknown reflection kind");
}

bool bit_offset_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());

  APValue RV;
  if (!Evaluator(RV, Args[1], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:
    return DiagnoseReflectionKind(Diagnoser, Range, "a non-static data member",
                                  DescriptionOf(RV));
  case ReflectionKind::Declaration: {
    if (FieldDecl *FD = dyn_cast<FieldDecl>(RV.getReflectedDecl())) {
      if (!FD->getParent()->isCompleteDefinition())
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
               << 5 << 0 << Range;
      size_t Offset = getBitOffsetOfField(C, FD) % C.getTypeSize(C.CharTy);
      return SetAndSucceed(Result, APValue(C.MakeIntValue(Offset, ResultTy)));
    }
    return DiagnoseReflectionKind(Diagnoser, Range, "a non-static data member",
                                  DescriptionOf(RV));
  }
  case ReflectionKind::BaseSpecifier:
    return SetAndSucceed(Result, APValue(C.MakeIntValue(0, ResultTy)));
  }
  llvm_unreachable("unknown reflection kind");
}

bool has_c_language_linkage(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool ResultValue = false;
  if (RV.isReflectedDecl()) {
    if (const Decl *D = RV.getReflectedDecl()) {
      if (const auto *FD = dyn_cast<FunctionDecl>(D))
        ResultValue = FD->isExternC();
      else if (const auto *VD = dyn_cast<VarDecl>(D))
        ResultValue = VD->isExternC();
    }
  } else if (RV.isReflectedType()) {
    QualType QT = RV.getReflectedType();
    if (const auto *TT = QT->getAs<TypedefType>()) {
      if (TT->isFunctionType() || TT->desugar()->isFunctionType()) {
        if (const TypedefNameDecl *TD = TT->getDecl()) {
          for (const DeclContext *DC = TD->getDeclContext(); DC;
               DC = DC->getParent()) {
            if (const auto *LSD = dyn_cast<LinkageSpecDecl>(DC)) {
              ResultValue = LSD->getLanguage() ==
                            LinkageSpecLanguageIDs::C;
              break;
            }
          }
        }
      }
    }
  }
  return SetAndSucceed(Result, makeBool(C, ResultValue));
}

bool bit_size_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.getSizeType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  if (RV.isReflectedBaseSpecifier())
    RV = makeReflection(RV.getReflectedBaseSpecifier()->getType());

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();

    NamedDecl *typeDecl = findTypeDecl(RV.getReflectedType());
    if (typeDecl)
      Meta.EnsureInstantiated(typeDecl, Range);

    if (isIncompleteInReflectionContext(C, QT))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
          << 4 << 0 << Range;

    size_t Sz = C.getTypeSize(QT);
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::Object:
  case ReflectionKind::Value: {
    size_t Sz = C.getTypeSize(RV.getTypeOfReflectedResult(C));
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::Declaration: {
    const ValueDecl *VD = cast<ValueDecl>(RV.getReflectedDecl());
    size_t Sz = C.getTypeSize(VD->getType());

    if (const FieldDecl *FD = dyn_cast<const FieldDecl>(VD))
      if (FD->isBitField())
        Sz = FD->getBitWidthValue();

    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }
  case ReflectionKind::DataMemberSpec: {
    TagDataMemberSpec *TDMS = RV.getReflectedDataMemberSpec();

    size_t Sz = TDMS->BitWidth.value_or(C.getTypeSize(TDMS->Ty));
    return SetAndSucceed(Result, APValue(C.MakeIntValue(Sz, C.getSizeType())));
  }

  case ReflectionKind::Null:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:

  case ReflectionKind::Annotation:
    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 3 << DescriptionOf(RV);
  }
  llvm_unreachable("unknown reflection kind");
}

bool alignment_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                  EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                  QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                  Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.getSizeType());

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  if (RV.isReflectedBaseSpecifier())
    RV = makeReflection(RV.getReflectedBaseSpecifier()->getType());

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    QualType QT = RV.getReflectedType();
    if (isIncompleteInReflectionContext(C, QT))
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
          << 3 << 0 << Range;

    size_t Align = C.getTypeAlignInChars(QT).getQuantity();
    return SetAndSucceed(Result,
                         APValue(C.MakeIntValue(Align, C.getSizeType())));
  }
  case ReflectionKind::Object:
  case ReflectionKind::Value: {
    QualType QT = RV.getTypeOfReflectedResult(C);
    size_t Align = C.getTypeAlignInChars(QT).getQuantity();
    return SetAndSucceed(Result,
                         APValue(C.MakeIntValue(Align, C.getSizeType())));
  }
  case ReflectionKind::Declaration: {
    const ValueDecl *VD = cast<ValueDecl>(RV.getReflectedDecl());

    if (const FieldDecl *FD = dyn_cast<const FieldDecl>(VD)) {
      if (FD->isBitField())
        return true;
      if (!FD->getParent()->isCompleteDefinition())
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
               << 3 << 0 << Range;
    }
    size_t Align = C.getDeclAlign(VD, false).getQuantity();

    return SetAndSucceed(Result,
                         APValue(C.MakeIntValue(Align, C.getSizeType())));
  }
  case ReflectionKind::DataMemberSpec: {
    TagDataMemberSpec *TDMS = RV.getReflectedDataMemberSpec();
    if (TDMS->BitWidth)
      return true;

    size_t Align = TDMS->Alignment.value_or(
          C.getTypeAlignInChars(TDMS->Ty).getQuantity());

    return SetAndSucceed(Result,
                         APValue(C.MakeIntValue(Align, C.getSizeType())));
  }
  case ReflectionKind::Null:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::Annotation:

    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 4 << DescriptionOf(RV) << Range;
  }
  llvm_unreachable("unknown reflection kind");
}

bool get_ith_parameter_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  APValue Idx;
  if (!Evaluator(Idx, Args[2], true))
    return true;
  size_t idx = Idx.getInt().getExtValue();

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    if (const auto *FT = RV.getReflectedType()->getAs<FunctionProtoType>()) {
      unsigned numParams = FT->getNumParams();
      if (idx >= numParams)
        return SetAndSucceed(Result, Sentinel);

      // Like type_of(parameter): the parameter type, with aliases unwrapped.
      return SetAndSucceed(
          Result, makeReflection(desugarType(FT->getParamType(idx),
                                             /*UnwrapAliases=*/true,
                                             /*DropCV=*/true,
                                             /*DropRefs=*/false)));
    }
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  }
  case ReflectionKind::Declaration: {
    if (auto FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl())) {
      unsigned numParams = FD->getNumParams();
      if (idx >= numParams)
        return SetAndSucceed(Result, Sentinel);

      return SetAndSucceed(Result, makeReflection(FD->getParamDecl(idx)));
    }
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  }
  case ReflectionKind::Null:
  case ReflectionKind::Template:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  }
  return Meta.ThrowMetaException(Range.getBegin(),
                                 "invalid reflection operand");
}

// [meta.reflection.queries]: is_vararg_function is a total function over
// 'info': return false for every reflection that isn't a vararg function or
// function type. There is no Throws clause.
bool is_vararg_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                        EvalFn Evaluator, DiagFn Diagnoser,
                        bool AllowInjection, QualType ResultTy,
                        SourceRange Range, ArrayRef<Expr *> Args,
                        Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Type:
    if (const auto *FPT = RV.getReflectedType()->getAs<FunctionProtoType>()) {
      bool HasEllipsis = FPT->isVariadic();
      return SetAndSucceed(Result, makeBool(C, HasEllipsis));
    }
    return SetAndSucceed(Result, makeBool(C, false));
  case ReflectionKind::Declaration: {
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl())) {
      bool HasEllipsis = FD->isVariadic();
      return SetAndSucceed(Result, makeBool(C, HasEllipsis));
    }
    return SetAndSucceed(Result, makeBool(C, false));
  }
  }
  llvm_unreachable("unknown reflection kind");
}

// P3096R12 [meta.reflection.parameter]: has_default_argument is likewise a
// total function -- its Constant When clause was explicitly removed per a
// LEWG poll (R12 revision log), so it must return false rather than
// diagnose for every reflection that isn't a parameter with a default
// argument.
bool has_default_argument(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Parameter: {
    ParmVarDecl *PVD = getMostRecentParmVarDecl(RV.getReflectedParameter());
    return SetAndSucceed(Result, makeBool(C, PVD->hasDefaultArg()));
  }
  case ReflectionKind::Declaration:
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("unknown reflection kind");
}

bool is_explicit_object_parameter(APValue &Result, ASTContext &C,
                                  MetaActions &Meta, EvalFn Evaluator,
                                  DiagFn Diagnoser, bool AllowInjection,
                                  QualType ResultTy, SourceRange Range,
                                  ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  bool result = false;
  if (RV.isReflectedParameter())
    result = RV.getReflectedParameter()->isExplicitObjectParameter();
  return SetAndSucceed(Result, makeBool(C, result));
}

bool is_function_parameter(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedParameter()));
}

bool return_type_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    if (const auto *FPT = RV.getReflectedType()->getAs<FunctionProtoType>()) {
      QualType QT =
          desugarType(FPT->getReturnType(), /*UnwrapAliases=*/ true,
                      /*DropCV=*/false, /*DropRefs=*/false);
      return SetAndSucceed(Result, makeReflection(QT));
    }

    return Diagnoser(Range.getBegin(), diag::metafn_cannot_introspect_type)
        << 3 << 2 << Range;
  }
  case ReflectionKind::Declaration:
    if (auto *FD = dyn_cast<FunctionDecl>(RV.getReflectedDecl());
        FD && !isa<CXXConstructorDecl>(FD) && !isa<CXXDestructorDecl>(FD) &&
        // [meta.reflection.queries]: has-type(r) must hold, so a function whose
        // return type has not been deduced has no return type to report.
        !FD->getReturnType()->isUndeducedType()) {
      QualType QT =
          desugarType(FD->getReturnType(), /*UnwrapAliases=*/ true,
                      /*DropCV=*/false, /*DropRefs=*/false);
      return SetAndSucceed(Result, makeReflection(QT));
    }
    [[fallthrough]];
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Template:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return Diagnoser(Range.getBegin(), diag::metafn_cannot_query_property)
        << 6 << DescriptionOf(RV) << Range;
  }
  llvm_unreachable("unknown reflection kind");
}

bool variable_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                 EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                 QualType ResultTy, SourceRange Range, ArrayRef<Expr *> Args,
                 Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  if (!RV.isReflectedParameter())
    return DiagnoseReflectionKind(Diagnoser, Range, "a function parameter",
                                  DescriptionOf(RV));

  ParmVarDecl *PVD = RV.getReflectedParameter();
  FunctionDecl *FD = cast<FunctionDecl>(PVD->getDeclContext());

  FunctionDecl *CurrentFD = nullptr;
  APValue Current;
  StackLocationExpr *SLE = StackLocationExpr::Create(C, SourceRange(), 1);
  if (Evaluator(Current, SLE, true) && Current.isReflectedDecl())
    CurrentFD = dyn_cast_or_null<FunctionDecl>(Current.getReflectedDecl());
  if (!CurrentFD)
    CurrentFD = dyn_cast<FunctionDecl>(Meta.CurrentCtx());

  // A helper call does not replace the point of the enclosing manifestly
  // constant-evaluated expression in the reflection evaluation context.
  auto *EvaluationFD = dyn_cast<FunctionDecl>(Meta.CurrentCtx());
  if ((!CurrentFD || CurrentFD->getCanonicalDecl() != FD->getCanonicalDecl()) &&
      (!EvaluationFD ||
       EvaluationFD->getCanonicalDecl() != FD->getCanonicalDecl()))
    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  assert(FD->getDefinition());
  PVD = FD->getDefinition()->getParamDecl(PVD->getFunctionScopeIndex());

  APValue Var(ReflectionKind::Declaration, PVD);
  return SetAndSucceed(Result, Var);
}

bool get_ith_annotation_of(APValue &Result, ASTContext &C, MetaActions &Meta,
                           EvalFn Evaluator, DiagFn Diagnoser,
                           bool AllowInjection, QualType ResultTy,
                           SourceRange Range, ArrayRef<Expr *> Args,
                           Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.MetaInfoTy);

  auto findAnnotation = [&](Decl *D, size_t idx, APValue Sentinel,
                            bool IsParameter = false) {
    llvm::SmallVector<Decl *, 4> Decls;
    if (IsParameter) {
      auto *PVD = cast<ParmVarDecl>(D);
      const unsigned ParamIdx = PVD->getFunctionScopeIndex();
      auto *FD = cast<FunctionDecl>(PVD->getDeclContext());
      llvm::SmallPtrSet<ParmVarDecl *, 4> Seen;
      for (FD = FD->getMostRecentDecl(); FD; FD = FD->getPreviousDecl()) {
        PVD = FD->getParamDecl(ParamIdx);
        if (Seen.insert(PVD).second)
          Decls.push_back(PVD);
      }
    } else if (isa_and_nonnull<ParmVarDecl>(D)) {
      // A parameter variable denotes only its own declaration, whereas a
      // parameter reflection denotes the corresponding parameter of every
      // declaration of the function ([dcl.attr.annotation]).
      Decls.push_back(D);
    } else {
      for (D = D ? D->getMostRecentDecl() : D; D; D = D->getPreviousDecl())
        Decls.push_back(D);
    }

    llvm::SmallVector<CXX26AnnotationAttr *, 4> Annotations;
    for (Decl *Redecl : llvm::reverse(Decls))
      for (Attr *A : Redecl->attrs())
        if (auto *Annotation = dyn_cast<CXX26AnnotationAttr>(A);
            Annotation && !Annotation->isInherited())
          Annotations.push_back(Annotation);

    // Instantiated annotations can be attached after the specialization's
    // own annotations. Order by the annotation's source position, rather
    // than its position in a declaration's attribute list.
    llvm::stable_sort(Annotations, [&](const auto *L, const auto *R) {
      return C.getSourceManager().isBeforeInTranslationUnit(L->getEqLoc(),
                                                          R->getEqLoc());
    });
    if (idx < Annotations.size())
      return makeReflection(Annotations[idx]);
    return Sentinel;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  APValue Sentinel;
  if (!Evaluator(Sentinel, Args[1], true))
    return true;
  assert(Sentinel.isReflectedType());

  APValue Idx;
  if (!Evaluator(Idx, Args[2], true))
    return true;
  size_t idx = Idx.getInt().getExtValue();

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    NamedDecl *typeDecl = findTypeDecl(RV.getReflectedType());
    if (typeDecl)
      Meta.EnsureInstantiated(typeDecl, Range);

    return SetAndSucceed(Result, findAnnotation(typeDecl, idx, Sentinel));
  }
  case ReflectionKind::Declaration: {
    ValueDecl *VD = RV.getReflectedDecl();

    return SetAndSucceed(Result, findAnnotation(VD, idx, Sentinel));
  }
  case ReflectionKind::Namespace: {
    Decl *D = RV.getReflectedNamespace();

    return SetAndSucceed(Result, findAnnotation(D, idx, Sentinel));
  }
  case ReflectionKind::Parameter:
    return SetAndSucceed(
        Result, findAnnotation(RV.getReflectedParameter(), idx, Sentinel, true));
  case ReflectionKind::BaseSpecifier: {
    auto Annotations = RV.getReflectedBaseSpecifier()->getAnnotations();
    return SetAndSucceed(
        Result, idx < Annotations.size()
                    ? makeReflection(
                          const_cast<CXX26AnnotationAttr *>(Annotations[idx]))
                    : Sentinel);
  }
  // Disallow reflecting annotations of unspecialized templates, as they might
  // contain a dependent name.
  case ReflectionKind::Template: /*{
    Decl *D = RV.getReflectedTemplate().getAsTemplateDecl()->getTemplatedDecl();

    return SetAndSucceed(Result, findAnnotation(D, idx, Sentinel));
  }*/
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return Meta.ThrowMetaException(Range.getBegin(),
                                   "invalid reflection operand");
  }
  llvm_unreachable("unknown reflection kind");
}

bool is_annotation(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  return SetAndSucceed(Result, makeBool(C, RV.isReflectedAnnotation()));
}

static Decl *scopeAtPoint(Decl *Ctx, SourceLocation Point, ASTContext &C) {
  // Constraint substitution uses the function as CurContext to make its
  // parameters available, but the trailing requires-clause's scope is its
  // enclosing scope ([meta.reflection.scope]).
  if (auto *FD = dyn_cast<FunctionDecl>(Ctx)) {
    if (auto Requires = FD->getTrailingRequiresClause(); Requires &&
        Point.isValid()) {
      SourceRange Range = Requires.ConstraintExpr->getSourceRange();
      auto &SM = C.getSourceManager();
      if (!SM.isBeforeInTranslationUnit(Point, Range.getBegin()) &&
          !SM.isBeforeInTranslationUnit(Range.getEnd(), Point)) {
        // ctx-scope of a lambda scope is its call operator's parameter scope.
        if (auto *MD = dyn_cast<CXXMethodDecl>(FD); MD && MD->getParent()->isLambda())
          return MD->getParent()->getLambdaCallOperator();
        return cast<Decl>(FD->getDeclContext());
      }
    }
  }
  return Ctx;
}

// [meta.reflection.scope]/3.5: consteval blocks introduce implementation
// closures, but their evaluation point inhabits the enclosing scope. Stop at
// an ordinary lambda (or any other declaration context).
static Decl *skipConstevalBlockScopes(Decl *Ctx) {
  while (true) {
    if (auto *Method = dyn_cast<CXXMethodDecl>(Ctx)) {
      auto *Closure = Method->getParent();
      if (!Closure->isConstevalBlock())
        break;
      Ctx = cast<Decl>(Closure->getDeclContext());
      continue;
    }
    // The body of an expansion statement, the body of a requires-expression,
    // a linkage specification, ... are declaration contexts that are not
    // entities: the scope of the evaluation point is the enclosing entity.
    if (isa<NamedDecl, TranslationUnitDecl>(Ctx))
      break;
    Ctx = cast<Decl>(Ctx->getDeclContext());
  }
  return Ctx;
}

bool current_access_context(APValue &Result, ASTContext &C, MetaActions &Meta,
                            EvalFn Evaluator, DiagFn Diagnoser,
                            bool AllowInjection, QualType ResultTy,
                            SourceRange Range, ArrayRef<Expr *> Args,
                            Decl *ContainingDecl) {
  assert(ResultTy == C.MetaInfoTy);
  Decl *Ctx = nullptr;

  StackLocationExpr *SLE = StackLocationExpr::Create(C, SourceRange(), 1);
  if (!Evaluator(Result, SLE, true) || !Result.isReflectedDecl())
    return true;
  else if (Ctx = Result.getReflectedDecl(); !Ctx)
    Ctx = scopeAtPoint(Meta.CurrentCtx(), Range.getBegin(), C);

  Ctx = skipConstevalBlockScopes(Ctx);

  if (auto *Ctor = dyn_cast<CXXConstructorDecl>(Ctx);
      Ctor && Ctor->isInheritingConstructor())
    Ctx = cast<Decl>(Ctor->getDeclContext());

  if (auto *RD = dyn_cast<CXXRecordDecl>(Ctx))
    return SetAndSucceed(Result,
                         makeReflection(RD->getASTContext().getCanonicalTagType(RD)));
  return SetAndSucceed(Result, makeReflection(Ctx));
}

// Whether the function a scope query is asked from is part of the standard
// library implementation, which asks current_function() for its own purposes
// (naming the origin of an exception it throws): inside a macro body that must
// stay the library function.
static bool isStandardLibraryFunction(const Decl *D) {
  for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent())
    if (DC->isStdNamespace())
      return true;
  return false;
}

// \p MacroInvocationCtx is the function, class, or namespace around the
// invocation of the expression macro whose body is being evaluated, if any. A
// macro expands at its invocation, so a scope query made in its body (or in a
// helper the body calls) describes that point rather than the function
// being evaluated, which is the macro itself.
static bool current_scope(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *MacroInvocationCtx) {
  assert(ResultTy == C.MetaInfoTy);
  StackLocationExpr *SLE = StackLocationExpr::Create(C, SourceRange(), 1);
  if (!Evaluator(Result, SLE, true) || !Result.isReflectedDecl())
    return true;
  Decl *Ctx = Result.getReflectedDecl();
  if (MacroInvocationCtx &&
      (!Ctx || !isStandardLibraryFunction(Ctx) ||
       cast<FunctionDecl>(Ctx)->isExpressionMacro()))
    Ctx = MacroInvocationCtx;
  else if (!Ctx)
    Ctx = scopeAtPoint(Meta.CurrentCtx(), Range.getBegin(), C);

  Ctx = skipConstevalBlockScopes(Ctx);

  if (auto *Ctor = dyn_cast<CXXConstructorDecl>(Ctx);
      Ctor && Ctor->isInheritingConstructor())
    Ctx = cast<Decl>(Ctor->getDeclContext());
  if (auto *RD = dyn_cast<CXXRecordDecl>(Ctx))
    return SetAndSucceed(Result,
                         makeReflection(RD->getASTContext().getCanonicalTagType(RD)));
  return SetAndSucceed(Result, makeReflection(Ctx));
}

static bool current_function(APValue &Result, ASTContext &C, MetaActions &Meta,
                             EvalFn Evaluator, DiagFn Diagnoser,
                             bool AllowInjection, QualType ResultTy,
                             SourceRange Range, ArrayRef<Expr *> Args,
                             Decl *ContainingDecl) {
  return current_scope(Result, C, Meta, Evaluator, ResultTy, Range, Args,
                       ContainingDecl);
}

static bool current_class(APValue &Result, ASTContext &C, MetaActions &Meta,
                          EvalFn Evaluator, DiagFn Diagnoser,
                          bool AllowInjection, QualType ResultTy,
                          SourceRange Range, ArrayRef<Expr *> Args,
                          Decl *ContainingDecl) {
  return current_scope(Result, C, Meta, Evaluator, ResultTy, Range, Args,
                       ContainingDecl);
}

static bool current_namespace(APValue &Result, ASTContext &C,
                              MetaActions &Meta, EvalFn Evaluator,
                              DiagFn Diagnoser, bool AllowInjection,
                              QualType ResultTy, SourceRange Range,
                              ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  return current_scope(Result, C, Meta, Evaluator, ResultTy, Range, Args,
                       ContainingDecl);
}

bool is_accessible(APValue &Result, ASTContext &C, MetaActions &Meta,
                   EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                   QualType ResultTy, SourceRange Range,
                   ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(Args[1]->getType()->isReflectionType());
  assert(Args[2]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  APValue Scratch;
  if (!Evaluator(Scratch, Args[1], true) || !Scratch.isReflection())
    return true;

  bool UnconditionalAccess = false;

  DeclContext *AccessDC = nullptr;
  switch (Scratch.getReflectionKind()) {
  case ReflectionKind::Null:
    UnconditionalAccess = true;
    break;
  case ReflectionKind::Type:
    AccessDC = dyn_cast_or_null<DeclContext>(
        findTypeDecl(Scratch.getReflectedType()));
    if (!AccessDC)
      return Meta.ThrowMetaException(Range.getBegin(),
                                     "invalid reflection operand");
    break;
  case ReflectionKind::Namespace:
    AccessDC = dyn_cast<DeclContext>(Scratch.getReflectedNamespace());
    break;
  case ReflectionKind::Declaration:
    AccessDC = dyn_cast<DeclContext>(Scratch.getReflectedDecl());
    break;
  default:
    llvm_unreachable("invalid access context");
  }

  CXXRecordDecl *NamingCls = nullptr;
  if (!Evaluator(Scratch, Args[2], true) || !Scratch.isReflection())
    return true;
  assert(Scratch.isNullReflection() || Scratch.isReflectedType());
  if (Scratch.isReflectedType()) {
    NamingCls = cast<CXXRecordDecl>(findTypeDecl(Scratch.getReflectedType()));

    Meta.EnsureInstantiated(NamingCls, Range);
    NamingCls = NamingCls->getDefinition();

    if (!NamingCls)
      return Meta.ThrowMetaException(Range.getBegin(),
                                     "invalid reflection operand");
  }

  // Only an explicit designating class (ctx.designating_class()) restricts
  // membership; otherwise it defaults to the member's own parent class.
  const bool HasExplicitDesignating = NamingCls != nullptr;

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  auto validate = [&](Decl *D, CXXRecordDecl *&NamingCls) -> bool {
    auto *DC = dyn_cast<CXXRecordDecl>(D->getNonTransparentDeclContext());
    if (!NamingCls)
      NamingCls = DC;

    // A member declared while its class is still being defined already has a
    // fixed access specifier, and the class's bases are known, so accessibility
    // can be computed. In C++29 (P4380) this lets 'members_of' work
    // mid-definition (e.g. from a consteval block injecting members based on
    // those already present); before it, the query is diagnosed.
    if (DC && DC->isBeingDefined() && !C.getLangOpts().CPlusPlus29)
      return Diagnoser(Range.getBegin(),
                       diag::metafn_access_query_class_being_defined)
          << DC << Range;
    return false;
  };

  // [meta.reflection.access.queries]: a class member that is not a (possibly
  // indirect) member of the designating class is inaccessible, regardless of
  // the access context's scope.
  auto notMemberOfDesignating = [&](Decl *D, CXXRecordDecl *Designating) {
    DeclContext *Ctx = D->getDeclContext();
    // Members of anonymous structs/unions are (variant) members of the
    // enclosing class.
    while (auto *RD = dyn_cast<CXXRecordDecl>(Ctx)) {
      if (!RD->isAnonymousStructOrUnion())
        break;
      Ctx = RD->getDeclContext();
    }
    auto *DC = dyn_cast<CXXRecordDecl>(Ctx);
    if (!HasExplicitDesignating || !DC || !Designating)
      return false;
    return !(DC->getCanonicalDecl() == Designating->getCanonicalDecl() ||
             Designating->isDerivedFrom(DC));
  };

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    NamedDecl *D = findTypeDecl(RV.getReflectedType());
    if (validate(D, NamingCls))
      return true;
    else if (!NamingCls)
      return SetAndSucceed(Result, makeBool(C, true));

    if (notMemberOfDesignating(D, NamingCls))
      return SetAndSucceed(Result, makeBool(C, false));
    bool Accessible = UnconditionalAccess ||
                      Meta.IsAccessible(D, AccessDC, NamingCls);
    return SetAndSucceed(Result, makeBool(C, Accessible));
  }
  case ReflectionKind::Declaration: {
    ValueDecl *D = RV.getReflectedDecl();
    if (validate(D, NamingCls))
      return true;
    else if (!NamingCls)
      return SetAndSucceed(Result, makeBool(C, true));

    if (notMemberOfDesignating(D, NamingCls))
      return SetAndSucceed(Result, makeBool(C, false));
    bool Accessible = UnconditionalAccess ||
                      Meta.IsAccessible(RV.getReflectedDecl(), AccessDC,
                                        NamingCls);
    return SetAndSucceed(Result, makeBool(C, Accessible));
  }
  case ReflectionKind::Template: {
    TemplateDecl *D = RV.getReflectedTemplate().getAsTemplateDecl();
    if (validate(D, NamingCls))
      return true;
    else if (!NamingCls)
      return SetAndSucceed(Result, makeBool(C, true));

    if (notMemberOfDesignating(D, NamingCls))
      return SetAndSucceed(Result, makeBool(C, false));
    bool Accessible = UnconditionalAccess ||
                      Meta.IsAccessible(D, AccessDC, NamingCls);
    return SetAndSucceed(Result, makeBool(C, Accessible));
  }
  case ReflectionKind::BaseSpecifier: {
    CXXBaseSpecifier *BaseSpec = RV.getReflectedBaseSpecifier();

    auto *Base = findTypeDecl(BaseSpec->getType());
    assert(Base && "base class has no type declaration?");

    QualType BaseTy = BaseSpec->getType();

    CXXRecordDecl *DerivedDecl = BaseSpec->getDerived();
    // The base-clause is complete once the class is being defined, so the
    // base's access specifier is known; C++29 (P4380) allows the query then.
    if (DerivedDecl->isBeingDefined() && !C.getLangOpts().CPlusPlus29)
      return Diagnoser(Range.getBegin(),
                       diag::metafn_access_query_class_being_defined)
          << DerivedDecl << Range;
    QualType DerivedTy =
        DerivedDecl->getASTContext().getCanonicalTagType(DerivedDecl);

    // The relationship's parent must be the designating class or a base of it.
    if (HasExplicitDesignating && NamingCls &&
        DerivedDecl->getCanonicalDecl() != NamingCls->getCanonicalDecl() &&
        !NamingCls->isDerivedFrom(DerivedDecl))
      return SetAndSucceed(Result, makeBool(C, false));

    CXXBasePathElement bpe = { BaseSpec, BaseSpec->getDerived(), 0 };
    CXXBasePath path;
    path.push_back(bpe);
    path.Access = BaseSpec->getAccessSpecifier();

    bool Accessible = UnconditionalAccess ||
                      Meta.IsAccessibleBase(BaseTy, DerivedTy, path, AccessDC,
                                            Range.getBegin());
    return SetAndSucceed(Result, makeBool(C, Accessible));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("invalid reflection type");
}


bool is_access_specified(APValue &Result, ASTContext &C, MetaActions &Meta,
                         EvalFn Evaluator, DiagFn Diagnoser,
                         bool AllowInjection, QualType ResultTy,
                         SourceRange Range, ArrayRef<Expr *> Args,
                         Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(ResultTy == C.BoolTy);

  auto findAccessSpec = [](Decl *D) -> AccessSpecifier {
    DeclContext *DC = D->getDeclContext();
    for (auto I = DC->decls_begin(); *I != D; ++I) {
      assert(I != DC->decls_end());
      if (auto *ASD = dyn_cast<AccessSpecDecl>(*I))
        return ASD->getAccess();
    }
    return AS_none;
  };

  APValue RV;
  if (!Evaluator(RV, Args[0], true))
    return true;

  switch (RV.getReflectionKind()) {
  case ReflectionKind::Type: {
    bool IsSpecified = false;
    if (Decl *D = findTypeDecl(RV.getReflectedType()))
      IsSpecified = findAccessSpec(D) != AS_none;

    return SetAndSucceed(Result, makeBool(C, IsSpecified));
  }
  case ReflectionKind::Declaration: {
    bool IsSpecified = findAccessSpec(RV.getReflectedDecl()) != AS_none;
    return SetAndSucceed(Result, makeBool(C, IsSpecified));
  }
  case ReflectionKind::Template: {
    Decl *D = RV.getReflectedTemplate().getAsTemplateDecl();

    bool IsSpecified = findAccessSpec(D) != AS_none;
    return SetAndSucceed(Result, makeBool(C, IsSpecified));
  }
  case ReflectionKind::BaseSpecifier: {
    CXXBaseSpecifier *Base = RV.getReflectedBaseSpecifier();
    bool IsSpecified = (Base->getAccessSpecifierAsWritten() != AS_none);
    return SetAndSucceed(Result, makeBool(C, IsSpecified));
  }
  case ReflectionKind::Null:
  case ReflectionKind::Object:
  case ReflectionKind::Value:
  case ReflectionKind::Namespace:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return SetAndSucceed(Result, makeBool(C, false));
  }
  llvm_unreachable("invalid reflection type");
}

bool is_nonstatic_member_function(ValueDecl *FD) {
  if (!FD) {
    return false;
  }

  if (dyn_cast<CXXConstructorDecl>(FD)) {
    return false;
  }

  auto *MD = dyn_cast<CXXMethodDecl>(FD);
  if (!MD) {
    // might be a pointer to member function
    QualType QT = FD->getType();
    // check if the type is a pointer to a member
    if (const MemberPointerType *MPT = QT->getAs<MemberPointerType>()) {
      QualType PT = MPT->getPointeeType();
      // check if the pointee type is a function type
      if (PT->getAs<FunctionProtoType>()) {
        return true;
      }
    }
  } else {
    return !MD->isStatic();
  }

  return false;
}

CXXMethodDecl *getCXXMethodDeclFromDeclRefExpr(DeclRefExpr *DRE,
                                               ASTContext &C) {
  ValueDecl *VD = DRE->getDecl();

  if (auto *MD = dyn_cast<CXXMethodDecl>(VD)) {
    // method declaration
    return MD;
  } else {
    // pointer to non-static method
    // validation was done in is_nonstatic_member_function
    Expr::EvalResult ER;
    if (!DRE->EvaluateAsRValue(ER, C)) {
      return nullptr;
    }

    APValue Result = ER.Val;
    if (!Result.isMemberPointer()) {
      return nullptr;
    }

    const ValueDecl *MemberDecl = Result.getMemberPointerDecl();
    if (const CXXMethodDecl *MethodDecl = dyn_cast<CXXMethodDecl>(MemberDecl)) {
      // get non-const version
      return const_cast<CXXMethodDecl *>(MethodDecl);
    }
  }

  return nullptr;
}

bool reflect_invoke(APValue &Result, ASTContext &C, MetaActions &Meta,
                    EvalFn Evaluator, DiagFn Diagnoser, bool AllowInjection,
                    QualType ResultTy, SourceRange Range,
                    ArrayRef<Expr *> Args, Decl *ContainingDecl) {
  assert(Args[0]->getType()->isReflectionType());
  assert(
      Args[1]->getType()->getPointeeOrArrayElementType()->isReflectionType());
  assert(Args[2]->getType()->isIntegerType());
  assert(
      Args[3]->getType()->getPointeeOrArrayElementType()->isReflectionType());
  assert(Args[4]->getType()->isIntegerType());

  using ReflectionVector = SmallVector<APValue, 4>;
  auto UnpackReflectionsIntoVector = [&](ReflectionVector &Out,
                                         Expr *DataExpr, Expr *SzExpr) -> bool {
    APValue Scratch;
    if (!Evaluator(Scratch, SzExpr, true))
      return false;

    size_t nArgs = Scratch.getInt().getExtValue();
    Out.reserve(nArgs);
    for (uint64_t k = 0; k < nArgs; ++k) {
      llvm::APInt Idx(C.getTypeSize(C.getSizeType()), k, false);
      Expr *Synthesized = IntegerLiteral::Create(C, Idx, C.getSizeType(),
                                                 DataExpr->getExprLoc());

      Synthesized = new (C) ArraySubscriptExpr(DataExpr, Synthesized,
                                               C.MetaInfoTy, VK_LValue,
                                               OK_Ordinary, Range.getBegin());

      if (Synthesized->isValueDependent() || Synthesized->isTypeDependent())
        return false;

      if (!Evaluator(Scratch, Synthesized, true) || !Scratch.isReflection())
        return false;
      Out.push_back(Scratch);
    }

    return true;
  };

  APValue FnRefl;
  if (!Evaluator(FnRefl, Args[0], true))
    return true;

  // Neither a function nor an argument that is only known once the template
  // around it is instantiated can be called now: the expansion waits for the
  // instantiation, as it does for a value-dependent macro argument.
  auto WaitForInstantiation = [&]() -> bool {
    return Diagnoser(Range.getBegin(), diag::metafn_expand_at_instantiation)
           << Range;
  };
  if (isDependentReflection(FnRefl))
    return WaitForInstantiation();

  SmallVector<TemplateArgument, 4> ExplicitTArgs;
  {
    SmallVector<APValue, 4> Reflections;
    if (!UnpackReflectionsIntoVector(Reflections, Args[1], Args[2]))
      llvm_unreachable("failed to unpack template arguments from vector?");

    if (llvm::any_of(Reflections, isDependentReflection))
      return WaitForInstantiation();

    if (Reflections.size() > 0 && !FnRefl.isReflectedTemplate())
      return DiagnoseReflectionKind(Diagnoser, Range, "a template",
                                    DescriptionOf(FnRefl));

    SmallVector<TemplateArgument, 4> TArgs;
    for (APValue RV : Reflections) {
      if (!CanActAsTemplateArg(RV))
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_be_arg)
            << DescriptionOf(RV) << 1 << Range;

      TemplateArgument TArg = TArgFromReflection(C, Meta, Evaluator, RV,
                                                 Range.getBegin());
      if (TArg.isNull())
        return true;
      TArgs.push_back(TArg);
    }

    expandTemplateArgPacks(TArgs, ExplicitTArgs);

    // As for substitute(): a dependent template argument cannot be formed into
    // a function to call until instantiation.
    if (llvm::any_of(ExplicitTArgs, [](const TemplateArgument &A) {
          return A.isDependent();
        }))
      return Diagnoser(Range.getBegin(), diag::metafn_expand_at_instantiation)
             << Range;
  }

  SmallVector<Expr *, 4> ArgExprs;
  {
    SmallVector<APValue, 4> Reflections;
    if (!UnpackReflectionsIntoVector(Reflections, Args[3], Args[4]))
      llvm_unreachable("failed to unpack function arguments from vector?");

    if (llvm::any_of(Reflections, isDependentReflection))
      return WaitForInstantiation();

    for (APValue RV : Reflections) {
      if (RV.isReflectedObject()) {
        Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(),
                                            RV.getTypeOfReflectedResult(C),
                                            VK_LValue);
        Expr *CE = ConstantExpr::Create(C, OVE, RV.getReflectedObject());
        ArgExprs.push_back(CE);
      } else if (RV.isReflectedValue()) {
        Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(),
                                            RV.getTypeOfReflectedResult(C),
                                            VK_PRValue);
        Expr *CE = ConstantExpr::Create(C, OVE, RV.getReflectedValue());
        ArgExprs.push_back(CE);
      } else if (RV.isReflectedDecl()) {
        ValueDecl *D = RV.getReflectedDecl();
        ArgExprs.push_back(
              DeclRefExpr::Create(C, NestedNameSpecifierLoc(), SourceLocation(),
                                  D, false, Range.getBegin(), D->getType(),
                                  VK_LValue, D, nullptr));
      } else {
        return Diagnoser(Range.getBegin(), diag::metafn_cannot_be_arg)
            << DescriptionOf(RV) << 0 << Range;
      }
    }
  }

  Expr *FnRefExpr = nullptr;
  switch (FnRefl.getReflectionKind()) {
  case ReflectionKind::Null:
  case ReflectionKind::Type:
  case ReflectionKind::Namespace:
  case ReflectionKind::BaseSpecifier:
  case ReflectionKind::Parameter:
  case ReflectionKind::DataMemberSpec:
  case ReflectionKind::DeclarationSpec:
  case ReflectionKind::Annotation:

    return Diagnoser(Range.getBegin(), diag::metafn_cannot_invoke)
        << DescriptionOf(FnRefl) << Range;
  case ReflectionKind::Object: {
    Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(),
                                        FnRefl.getTypeOfReflectedResult(C),
                                        VK_LValue);
    FnRefExpr = ConstantExpr::Create(C, OVE, FnRefl.getReflectedObject());
    break;
  }
  case ReflectionKind::Value: {
    Expr *OVE = new (C) OpaqueValueExpr(Range.getBegin(),
                                        FnRefl.getTypeOfReflectedResult(C),
                                        VK_PRValue);
    FnRefExpr = ConstantExpr::Create(C, OVE, FnRefl.getReflectedValue());
    break;
  }
  case ReflectionKind::Declaration: {
    ValueDecl *D = FnRefl.getReflectedDecl();
    Meta.EnsureInstantiated(D, Range);

    FnRefExpr =
          DeclRefExpr::Create(C, NestedNameSpecifierLoc(), SourceLocation(), D,
                              false, Range.getBegin(), D->getType(), VK_LValue,
                              D, nullptr);
    break;
  }
  case ReflectionKind::Template: {
    TemplateDecl *TDecl = FnRefl.getReflectedTemplate().getAsTemplateDecl();
    auto *FTD = dyn_cast<FunctionTemplateDecl>(TDecl);
    if (!FTD) {
      return Diagnoser(Range.getBegin(), diag::metafn_cannot_invoke)
          << DescriptionOf(FnRefl) << Range;
    }

    FunctionDecl *Spec;
    {
      bool exclude_first_arg =
          is_nonstatic_member_function(FTD->getTemplatedDecl()) &&
          ArgExprs.size() > 0;

      SmallVector<TemplateArgument, 4> ExpandedTArgs;
      expandTemplateArgPacks(ExplicitTArgs, ExpandedTArgs);

      ArrayRef ArgView(ArgExprs.begin() + (exclude_first_arg ? 1 : 0),
                       ArgExprs.end());

      Spec = Meta.DeduceSpecialization(FTD, ExpandedTArgs, ArgView,
                                       Range.getBegin());
      if (!Spec)
        return Diagnoser(Range.getBegin(), diag::metafn_no_specialization_found)
            << FTD << Range;

      Meta.EnsureInstantiated(Spec, Range);
    }

    FnRefExpr = DeclRefExpr::Create(C, NestedNameSpecifierLoc(),
                                    SourceLocation(), Spec, false,
                                    Range.getBegin(), Spec->getType(),
                                    VK_LValue, Spec, nullptr);
    break;
  }
    llvm_unreachable("proxies should already have been unwrapped");
  }

  Expr* CallExpr;
  {
    auto *DRE = dyn_cast<DeclRefExpr>(FnRefExpr);
    if (DRE && dyn_cast<CXXConstructorDecl>(DRE->getDecl())) {
      CallExpr = Meta.SynthesizeCallExpr(DRE, ArgExprs);
    } else {
      Expr *FnExpr = FnRefExpr;
      bool handle_member_func =
          DRE && is_nonstatic_member_function(DRE->getDecl());

      if (handle_member_func) {
        if (ArgExprs.size() < 1)
          // need to have object as a first argument
          return Diagnoser(Range.getBegin(),
                           diag::metafn_first_argument_is_not_object)
                 << Range;

        Expr *ObjExpr = ArgExprs[0];
        QualType ObjType = ObjExpr->getType();

        if (ObjType->isPointerType()) {
          ObjType = ObjType->getPointeeType();
          // Convert pointer to rvalue (if needed).
          APValue Val;
          if (!Evaluator(Val, ObjExpr, true))
            return true;

          ObjExpr = new (C) OpaqueValueExpr(Range.getBegin(),
                                            ObjExpr->getType(), VK_PRValue);
          ObjExpr = ConstantExpr::Create(C, ObjExpr, Val);
        }

        if (!ObjType->getAsCXXRecordDecl()) {
          // first argument is not an object
          return Diagnoser(Range.getBegin(),
                           diag::metafn_first_argument_is_not_object)
                 << Range;
        }

        CXXMethodDecl *MD = getCXXMethodDeclFromDeclRefExpr(DRE, C);
        if (!MD) {
          // most likely, non-constexpr pointer to method was passed
          return true;
        }

        APValue ReflMD = makeReflection(MD);
        CXXReflectExpr *ReflMDExpr =
            CXXReflectExpr::Create(C, Range.getBegin(), Range, ReflMD);

        auto ObjClass = ObjType->getAsCXXRecordDecl();
        // check that method belongs to class
        bool IsMethodFromClassOrParent = (MD->getParent() == ObjClass) ||
                                       ObjClass->isDerivedFrom(MD->getParent());
        if (!IsMethodFromClassOrParent) {
          return Diagnoser(Range.getBegin(),
                           diag::metafn_function_is_not_member_of_object)
                 << Range;
        }

        if (MD->getReturnType()->isVoidType()) {
          // void return type is not supported
          return Diagnoser(Range.getBegin(), diag::metafn_function_returns_void)
                 << Range;
        }

        FnExpr = Meta.SynthesizeDirectMemberAccess(ObjExpr, ReflMDExpr,
                                                   Range.getBegin());
        if (!FnExpr)
          return true;
      }

      MutableArrayRef<Expr *> ArgView(
            ArgExprs.begin() + (handle_member_func ? 1 : 0), ArgExprs.end());
      CallExpr = Meta.SynthesizeCallExpr(FnExpr, ArgView);
    }
  }

  if (!CallExpr)
    return Diagnoser(Range.getBegin(), diag::metafn_invalid_call_expr) << Range;

  if (CallExpr->isTypeDependent() || CallExpr->isValueDependent())
    return true;

  if (!CallExpr->getType()->isStructuralType() && !CallExpr->isLValue())
    return Diagnoser(Range.getBegin(), diag::metafn_returns_non_structural_type)
        << CallExpr->getType() << Range;

  Expr::EvalResult EvalResult;
  if (!CallExpr->EvaluateAsConstantExpr(EvalResult, C))
    return Diagnoser(Range.getBegin(),
                     diag::metafn_invocation_not_constant_expr)
        << Range;

  // If this is an lvalue to a function, promote the result to reflect
  // the declaration.
  if (CallExpr->getType()->isFunctionType() &&
      EvalResult.Val.getKind() == APValue::LValue &&
      EvalResult.Val.getLValueOffset().isZero())
    if (!EvalResult.Val.hasLValuePath() ||
         EvalResult.Val.getLValuePath().size() == 0)
      if (APValue::LValueBase LVBase = EvalResult.Val.getLValueBase();
          LVBase.is<const ValueDecl *>())
        return SetAndSucceed(
              Result,
              makeReflection(
                  const_cast<ValueDecl *>(LVBase.get<const ValueDecl *>())));

  return SetAndSucceed(Result, EvalResult.Val.Lift(CallExpr->getType()));
}

bool is_string_literal(APValue &Result, ASTContext &C, MetaActions &Meta,
                       EvalFn Evaluator, DiagFn Diagnoser,
                       bool AllowInjection, QualType ResultTy,
                       SourceRange Range, ArrayRef<Expr *> Args,
                       Decl *ContainingDecl) {
  assert(Args[0]->getType()->isPointerType());
  assert(ResultTy == C.BoolTy);

  APValue Pointer;
  if (!Evaluator(Pointer, Args[0], true))
    return true;

  const Expr *Base = Pointer.getLValueBase().dyn_cast<const Expr *>();
  return SetAndSucceed(Result, makeBool(C, isa_and_nonnull<StringLiteral>(Base)));
}

}  // end namespace clang
