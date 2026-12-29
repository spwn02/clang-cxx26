//===---- StmtProfile.cpp - Profile implementation for Stmt ASTs ----------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
//
// This file implements the Stmt::Profile method, which builds a unique bit
// representation that identifies a statement/expression.
//
//===----------------------------------------------------------------------===//
#include "clang/Lex/Token.h"
#include "clang/AST/ASTContext.h"
#include "clang/AST/ASTLambda.h"
#include "clang/AST/Attr.h"
#include "clang/AST/ContractPredicateEquivalence.h"
#include "clang/AST/DeclCXX.h"
#include "clang/AST/DeclObjC.h"
#include "clang/AST/DeclTemplate.h"
#include "clang/AST/Expr.h"
#include "clang/AST/ExprCXX.h"
#include "clang/AST/ExprObjC.h"
#include "clang/AST/ExprOpenMP.h"
#include "clang/AST/ODRHash.h"
#include "clang/AST/OpenMPClause.h"
#include "clang/AST/RecursiveASTVisitor.h"
#include "clang/AST/StmtVisitor.h"
#include "clang/Basic/SourceManager.h"
#include "llvm/ADT/FoldingSet.h"
#include "llvm/ADT/SmallPtrSet.h"
#include "llvm/Support/SaveAndRestore.h"
using namespace clang;

namespace {
  class StmtProfiler : public ConstStmtVisitor<StmtProfiler> {
  protected:
    llvm::FoldingSetNodeID &ID;
    bool Canonical;
    bool ProfileLambdaExpr;
    /// Profile the declarations that the statement makes by their order, and a
    /// lambda-expression by what it holds (see hasSameContractPredicate).
    bool Structural;

    /// Whether the statement is in the body of a lambda-expression, of a
    /// do-expression or in a match: it is told apart by more than what an
    /// expression is (the profile of an expression in the signature of a
    /// template tells which of them are equivalent, [temp.over.link]). What is
    /// left out of a canonical type has to be left out of the hash as well:
    /// the type has the expression of the declaration that was made first.
    bool InCode;

    /// Enter the code of \p S.
    class CodeRAII {
      StmtProfiler &Profiler;
      const bool Entered;
      SourceRange SavedRange;

    public:
      CodeRAII(StmtProfiler &Profiler, const Stmt *S)
          : Profiler(Profiler),
            Entered(!Profiler.InCode && Profiler.Canonical) {
        if (!Entered)
          return;
        SavedRange = Profiler.getWrittenRange();
        Profiler.InCode = true;
        Profiler.setWrittenRange(S->getSourceRange());
      }
      ~CodeRAII() {
        if (!Entered)
          return;
        Profiler.InCode = false;
        Profiler.setWrittenRange(SavedRange);
      }
    };

  public:
    /// Profile what is written, not the form that it is built in (Structural):
    /// the implicit conversions are what the types of the operands say, and the
    /// call of a member function is a call when the class of the object is
    /// dependent. A type that the predicate declares is dependent where the
    /// function is a template and the specifier is parsed with it, and is not
    /// where it is parsed before the function is made, so that the same text is
    /// built in the one form and in the other (see hasSameContractPredicate).
    bool Textual = false;

    StmtProfiler(llvm::FoldingSetNodeID &ID, bool Canonical,
                 bool ProfileLambdaExpr, bool Structural = false)
        : ID(ID), Canonical(Canonical), ProfileLambdaExpr(ProfileLambdaExpr),
          Structural(Structural), InCode(Structural) {}

    virtual ~StmtProfiler() {}

    void VisitStmt(const Stmt *S);
    void VisitMatchPattern(const MatchPattern *P);

    /// Profile what a block declares (InCode): a declaration that declares no
    /// entity of its own is what it is written with.
    void VisitDeclaration(const Decl *D);

    /// Profile what the variable \p Var is declared as, besides its name.
    void VisitDeclaredVariable(const VarDecl *Var);

    /// Profile the attributes that \p D is declared with, or \p Attrs.
    void VisitAttributes(const Decl *D);
    void VisitAttributes(ArrayRef<const Attr *> Attrs, const SourceManager *SM,
                         bool IncludeImplicit);

    /// Whether the statement is in the code of a signature: two predicates that
    /// are written the same (Textual) can be built in two forms, and are not
    /// told apart by what only one of the forms has.
    bool tellsWholeCode() const { return InCode && !Textual; }

    /// Profile a construction of an object that is written with the type and
    /// the arguments (Textual), the way the construction of an object whose
    /// type depends on a template parameter is (CXXUnresolvedConstructExpr).
    void VisitWrittenConstruction(const CXXConstructExpr *S, QualType Type);

    /// Profile the access to a member as it is written (Textual): the object,
    /// the name of the member, the arrow, and the qualifier. The member that
    /// is found is what the name and the qualifier name in the class of the
    /// object, where the class is one that the predicate declares (and the
    /// access of an object that depends on a template parameter is not looked
    /// up yet): 'd.v' and 'd.B::v' are two accesses.
    void VisitWrittenMemberAccess(const Expr *Base, DeclarationName Name,
                                  bool IsArrow, NestedNameSpecifier Qualifier);

    void VisitStmtNoChildren(const Stmt *S) {
      Stmt::StmtClass SC = S->getStmtClass();
      if (Textual && SC == Stmt::CXXMemberCallExprClass)
        SC = Stmt::CallExprClass;
      HandleStmtClass(SC);
    }

    virtual void HandleStmtClass(Stmt::StmtClass SC) = 0;

#define STMT(Node, Base) void Visit##Node(const Node *S);
#include "clang/AST/StmtNodes.inc"

    /// Visit the value of a reflection (`^^int`). The default profiles it by
    /// what it holds, with the pointers of the translation unit (right to tell
    /// the template arguments of one translation unit apart); the ODR hash must
    /// not use pointers and overrides it.
    virtual void VisitReflectionValue(const APValue &V) { V.Profile(ID); }

    /// The same for the value of an object that is a template argument.
    virtual void VisitStructuralValue(const APValue &V) { V.Profile(ID); }

    /// Visit the function that a call names whose arguments are dependent.
    virtual void VisitDependentCallee(const DeclRefExpr *S) { Visit(S); }

    /// Visit a declaration that is referenced within an expression
    /// or statement.
    virtual void VisitDecl(const Decl *D) = 0;

    /// Visit a type that is referenced within an expression or
    /// statement.
    virtual void VisitType(QualType T) = 0;

    /// Visit a name that occurs within an expression or statement.
    virtual void VisitName(DeclarationName Name, bool TreatAsDecl = false) = 0;

    /// Visit identifiers that are not in Decl's or Type's.
    virtual void VisitIdentifierInfo(const IdentifierInfo *II) = 0;

    /// Visit a nested-name-specifier that occurs within an expression
    /// or statement.
    virtual void VisitNestedNameSpecifier(NestedNameSpecifier NNS) = 0;

    /// Visit a template name that occurs within an expression or
    /// statement.
    virtual void VisitTemplateName(TemplateName Name) = 0;

    /// A parameter that the code of a lambda-expression declares (Structural):
    /// the profile of the lambda holds its signature, and the profile that
    /// names the declarations of the code by the order they are made in meets
    /// the parameter here, where it is declared, not where the body names it
    /// first ('a > b' and 'b > a' name the same two parameters in another
    /// order). The ODR hash names a declaration by its name and has no use
    /// for it.
    virtual void VisitDeclaredParameter(const ParmVarDecl *) {}

    /// Note that the code (InCode) declares \p D, before anything that names it
    /// is visited.
    virtual void VisitLocalOfCode(const Decl *D) {}

    /// The type that a parameter of a requires-expression is declared with, for
    /// the ODR hash: it has the position of a parameter only, where the profile
    /// with pointers has the type at each use.
    virtual void VisitDeclaredRequiresParameter(const ParmVarDecl *) {}

    /// The source range of the code that is hashed, as the ODR hash that the
    /// profile is made for has it (see ODRHash::setWrittenRange).
    virtual SourceRange getWrittenRange() const = 0;
    virtual void setWrittenRange(SourceRange Range) = 0;

    /// Visit template arguments that occur within an expression or
    /// statement.
    void VisitTemplateArguments(const TemplateArgumentLoc *Args,
                                unsigned NumArgs);

    /// Visit a single template argument.
    void VisitTemplateArgument(const TemplateArgument &Arg);

    /// Whether the canonical type of \p T is not what two declarations of a
    /// predicate that spell the type the same name the same type by (see
    /// hasSameContractPredicate): the type of an expression that depends on a
    /// parameter of the lambda that the predicate holds ('decltype(a)'; the
    /// canonical type of a dependent one is made for the expression where it is
    /// written, and the parameters that the expression names are of the
    /// declaration they are in), or a type that the predicate declares (a local
    /// class or enumeration: each declaration declares one of its own).
    ///
    /// The answer is the type's, and is asked for it again and again (for each
    /// use of it in the predicate, and by each type that has it among the
    /// arguments of its template): it is kept, so that types that have each
    /// other as the arguments ('W<W<X, X>, W<X, X>>') are looked at once each.
    bool typeHasStructureOfItsOwn(QualType T);

    /// Whether the template argument \p Arg is, or holds, a type that the code
    /// of the predicate declares (typeHasStructureOfItsOwn), or the closure
    /// type of a lambda-expression of it.
    bool argumentIsTypeOfPredicateCode(const TemplateArgument &Arg);

    /// Whether \p S is, or holds, an expression of a type that the code of the
    /// predicate declares (typeHasStructureOfItsOwn): what it names is not
    /// looked up where the function is a template and the specifier is parsed
    /// with it, and what is not looked up is not part of the profile that is
    /// the same for the declarations that are parsed before the function is
    /// made. (Kept for each statement as well: an expression that is a chain
    /// of operators asks it of each operator, for all that is under it.)
    bool mentionsTypeOfPredicateCode(const Stmt *S);

  private:
    /// The answers of typeHasStructureOfItsOwn, by the type (not by what
    /// qualifies it), and of mentionsTypeOfPredicateCode, by the statement.
    llvm::DenseMap<const Type *, bool> TypeStructure;
    llvm::DenseMap<const Stmt *, bool> StmtMentionsLocalType;
  };

  bool StmtProfiler::typeHasStructureOfItsOwn(QualType T) {
    if (T.isNull())
      return false;
    if (T->hasUnnamedOrLocalType())
      return true;
    if (auto Known = TypeStructure.find(T.getTypePtr());
        Known != TypeStructure.end())
      return Known->second;
    struct Finder : RecursiveASTVisitor<Finder> {
      StmtProfiler &Profiler;
      bool Found = false;
      explicit Finder(StmtProfiler &Profiler) : Profiler(Profiler) {}
      // The answer of each type that is met on the way is kept (and asked
      // again where it is met again): a type that has a type twice as its
      // arguments ('W<W<X, X>, W<X, X>>', as the type of an expression in a
      // template is, where the arguments are written) is walked once for each
      // way that leads to it otherwise, and the walk doubles with each level.
      bool TraverseType(QualType Ty, bool TraverseQualifier = true) {
        // (Not the walk that leaves the qualifier out: it is the answer for
        // the type without it.)
        if (Ty.isNull() || !TraverseQualifier)
          return RecursiveASTVisitor::TraverseType(Ty, TraverseQualifier);
        auto Known = Profiler.TypeStructure.find(Ty.getTypePtr());
        if (Known != Profiler.TypeStructure.end()) {
          Found |= Known->second;
          return !Found;
        }
        bool Outer = Found;
        Found = false;
        RecursiveASTVisitor::TraverseType(Ty, TraverseQualifier);
        // (A walk that is cut short has found one.)
        Profiler.TypeStructure.try_emplace(Ty.getTypePtr(), Found);
        Found |= Outer;
        return !Found;
      }
      bool VisitDecltypeType(DecltypeType *) { return Found = true, false; }
      bool VisitTypeOfExprType(TypeOfExprType *) { return Found = true, false; }
      // What the predicate declares and an expression in the type names (the
      // enumerator that is the length of an array): in a template the type is
      // one of the expression.
      bool VisitDeclRefExpr(DeclRefExpr *E) {
        if (E->getDecl()->getParentFunctionOrMethod() &&
            !isa<ParmVarDecl>(E->getDecl()))
          Found = true;
        return !Found;
      }
      // A specialization of a class template on a type that the predicate
      // declares ('V<L>') is a type with linkage (it is named, in a namespace),
      // and it is a specialization of the class that each declaration of the
      // predicate makes of its own: the type that has no linkage is its
      // argument.
      // (A class that is nested in one that the predicate declares is no local
      // class, and is one that each declaration of the predicate makes.)
      // (So is a class that is nested in such a specialization: the iterator
      // of a view of a closure type.)
      bool VisitRecordType(RecordType *RT) {
        if (RT->getDecl()->getParentFunctionOrMethod())
          return Found = true, false;
        for (const DeclContext *Class = RT->getDecl(); Class->isRecord();
             Class = Class->getParent())
          if (const auto *Spec =
                  dyn_cast<ClassTemplateSpecializationDecl>(Class);
              Spec &&
              llvm::any_of(Spec->getTemplateArgs().asArray(),
                           [&](const TemplateArgument &Arg) {
                             return Profiler.argumentIsTypeOfPredicateCode(Arg);
                           }))
            return Found = true, false;
        return true;
      }
      bool VisitEnumType(EnumType *ET) {
        if (ET->getDecl()->getParentFunctionOrMethod())
          Found = true;
        return !Found;
      }
      // The same where the type is not made yet: in a template, a local class
      // is a member of the current instantiation, and 'W<L>' is a type that is
      // made of it when the template is instantiated.
      bool VisitTemplateSpecializationType(TemplateSpecializationType *TST) {
        for (const TemplateArgument &Arg : TST->template_arguments())
          if (Profiler.argumentIsTypeOfPredicateCode(Arg)) {
            Found = true;
            break;
          }
        return !Found;
      }
    } F(*this);
    F.TraverseType(T);
    return F.Found;
  }

  bool
  StmtProfiler::argumentIsTypeOfPredicateCode(const TemplateArgument &Arg) {
    switch (Arg.getKind()) {
    case TemplateArgument::Type: {
      QualType T = Arg.getAsType();
      const CXXRecordDecl *Class = T->getAsCXXRecordDecl();
      return typeHasStructureOfItsOwn(T) || (Class && Class->isLambda());
    }
    case TemplateArgument::Integral:
      return typeHasStructureOfItsOwn(Arg.getIntegralType());
    case TemplateArgument::StructuralValue:
      return argumentIsTypeOfPredicateCode(
          TemplateArgument(Arg.getStructuralValueType()));
    case TemplateArgument::Declaration:
      if (const auto *Object =
              dyn_cast<TemplateParamObjectDecl>(Arg.getAsDecl()))
        return argumentIsTypeOfPredicateCode(
            TemplateArgument(Object->getType()));
      return false;
    case TemplateArgument::Expression:
      return mentionsTypeOfPredicateCode(Arg.getAsExpr());
    case TemplateArgument::Pack:
      for (const TemplateArgument &Element : Arg.pack_elements())
        if (argumentIsTypeOfPredicateCode(Element))
          return true;
      return false;
    default:
      return false;
    }
  }

  /// Whether \p D is the closure type of a lambda or one of its members.
  bool isLambdaClassOrMember(const Decl *D) {
    const auto *Class = dyn_cast<CXXRecordDecl>(D);
    if (const auto *Method = dyn_cast<CXXMethodDecl>(D))
      Class = Method->getParent();
    return Class && Class->isLambda();
  }

  bool StmtProfiler::mentionsTypeOfPredicateCode(const Stmt *S) {
    if (!S)
      return false;
    if (auto Known = StmtMentionsLocalType.find(S);
        Known != StmtMentionsLocalType.end())
      return Known->second;

    // One walk answers it for every statement under \p S: a statement
    // mentions such a type if an expression of it, or of a statement under it,
    // is of one, so the answer of a statement is known when the walk leaves it
    // (and the walk of a statement that is above one that is known does not
    // enter it again).
    struct Finder : RecursiveASTVisitor<Finder> {
      StmtProfiler &Profiler;
      SmallVector<bool, 16> Mentions;
      explicit Finder(StmtProfiler &Profiler) : Profiler(Profiler) {}
      bool dataTraverseStmtPre(Stmt *S) {
        if (auto Known = Profiler.StmtMentionsLocalType.find(S);
            Known != Profiler.StmtMentionsLocalType.end()) {
          if (Known->second && !Mentions.empty())
            Mentions.back() = true;
          return false;
        }
        Mentions.push_back(false);
        return true;
      }
      bool dataTraverseStmtPost(Stmt *S) {
        bool Mentioned = Mentions.pop_back_val();
        Profiler.StmtMentionsLocalType.try_emplace(S, Mentioned);
        if (Mentioned && !Mentions.empty())
          Mentions.back() = true;
        return true;
      }
      bool VisitExpr(Expr *E) {
        if (!Mentions.empty() &&
            Profiler.typeHasStructureOfItsOwn(E->getType()))
          Mentions.back() = true;
        return true;
      }
    } F(*this);
    F.TraverseStmt(const_cast<Stmt *>(S));
    return StmtMentionsLocalType.lookup(S);
  }

  /// Whether \p D is declared in the code of a lambda or of a do-expression
  /// (or in a class that is), not outside the predicate. A do-expression that
  /// is parsed with the function that its specifier is of (the specifier of a
  /// member function that is declared in its class is parsed when the function
  /// is) declares in that function: the hidden function that holds the body of
  /// a do-expression in the specifier of a declaration that is made after it
  /// is not there. What a function declares in the predicate that is written
  /// on it is what the predicate declares, whichever of the two it is.
  bool isDeclaredByPredicateCode(const Decl *D) {
    for (const DeclContext *DC = D->getDeclContext(); DC; DC = DC->getParent())
      if (isLambdaCallOperator(DC) || isDoExprBodyContext(DC) ||
          isa<FunctionDecl>(DC))
        return true;
    return false;
  }

  /// Whether \p Parm is a parameter that the code of the predicate declares (of
  /// a lambda-expression, of a requires-expression), and not one of the
  /// function that the predicate is written on. A parameter of the function is
  /// the one at that depth and index, whichever declaration the predicate is
  /// of; one that the predicate declares has the depth and index of the
  /// parameter of the function it happens to be written beside (the lambda
  /// '[&](int a) { return a > q; }' declares a parameter of index 0, as the
  /// parameter 'q' does), and is told apart by what declares it and the order.
  bool isParameterOfPredicateCode(const ParmVarDecl *Parm) {
    const DeclContext *DC = Parm->getDeclContext();
    return DC && (isLambdaCallOperator(DC) || isDoExprBodyContext(DC) ||
                  isa<RequiresExprBodyDecl>(DC));
  }

  /// Whether \p Var is a variable of the body of a do-expression or of a match
  /// that is not in a function (an expansion statement is a context too).
  bool isDeclaredByDoExprBody(const VarDecl *Var) {
    const DeclContext *DC = Var->getDeclContext();
    while (isa<ExpansionStmtDecl>(DC))
      DC = DC->getParent();
    return isDoExprBodyContext(DC);
  }

  class StmtProfilerWithPointers : public StmtProfiler {
    const ASTContext &Context;
    /// The index of each local that the profiled statement declares, in the
    /// order it was met (structural profile).
    llvm::DenseMap<const Decl *, unsigned> DeclaredLocals;
    /// The variables (and functions) that the code of the profiled statement
    /// declares, whatever
    /// function they are in: the exception specification of a member function
    /// is parsed in the context of the function when the class is complete, and
    /// the one of its definition, which is written the same, is not.
    llvm::SmallPtrSet<const Decl *, 8> LocalsOfCode;
    /// The hash of each type that is named by what it holds (VisitType).
    llvm::DenseMap<const void *, unsigned> TypeHashes;

  public:
    /// The predicate that is profiled, as it is written (structural profile).
    SourceRange Written;

    SourceRange getWrittenRange() const override { return Written; }
    void setWrittenRange(SourceRange Range) override { Written = Range; }

    StmtProfilerWithPointers(llvm::FoldingSetNodeID &ID,
                             const ASTContext &Context, bool Canonical,
                             bool ProfileLambdaExpr, bool Structural = false)
        : StmtProfiler(ID, Canonical, ProfileLambdaExpr, Structural),
          Context(Context) {}

  private:
    void HandleStmtClass(Stmt::StmtClass SC) override {
      ID.AddInteger(SC);
    }

    void VisitLocalOfCode(const Decl *D) override {
      if (const auto *Var = dyn_cast<VarDecl>(D); Var && Var->isLocalVarDecl())
        LocalsOfCode.insert(Var->getCanonicalDecl());
      if (isa<FunctionDecl>(D))
        LocalsOfCode.insert(D->getCanonicalDecl());
    }

    void VisitDecl(const Decl *D) override {
      ID.AddInteger(D ? D->getKind() : 0);

      // A variable that a do-expression or a match declares where it is
      // written in a declaration (the trailing return type of a function
      // template, a default argument) is not named by its address: each
      // declaration of the template declares one of its own, and the
      // declarations that have the same text are the same declaration
      // ([temp.over.link]). It is named by the order its code declares it in,
      // as the code of a predicate is (see below).
      if (Canonical && !Structural && D) {
        const auto *Var = dyn_cast<VarDecl>(D);
        if (const auto *Binding = dyn_cast<BindingDecl>(D))
          Var = dyn_cast_or_null<VarDecl>(Binding->getDecomposedDecl());
        // (A label is named by its name too: a body has one of each.)
        if (const auto *Label = dyn_cast<LabelDecl>(D); Label && InCode) {
          ID.AddPointer(Label->getDeclName().getAsOpaquePtr());
          return;
        }
        if ((Var && !isa<ParmVarDecl>(Var) &&
             (isDeclaredByDoExprBody(Var) ||
              LocalsOfCode.contains(Var->getCanonicalDecl()))) ||
            (isa<FunctionDecl>(D) &&
             LocalsOfCode.contains(D->getCanonicalDecl()))) {
          auto [Pos, IsNew] = DeclaredLocals.try_emplace(
              D->getCanonicalDecl(), DeclaredLocals.size());
          ID.AddInteger(Pos->second);
          // And by its name, as the mangling of the declaration does (the hash
          // of the statement has the names of what it declares): two
          // declarations that differ in the name of a variable are two
          // declarations, whichever of them is the first of the translation
          // unit. Were the name left out, the type that the statement is in
          // would be one for both, and the name of the first one the name
          // of the type in every translation unit that has them.
          ID.AddPointer(cast<NamedDecl>(D)->getDeclName().getAsOpaquePtr());
          if (IsNew) {
            VisitType(cast<ValueDecl>(D)->getType());
            if (const auto *Decomposition = dyn_cast<DecompositionDecl>(D))
              for (const BindingDecl *B : Decomposition->bindings())
                VisitDecl(B);
          }
          return;
        }
      }

      if (Structural && D) {
        // An automatic variable (a binding included) is declared by the
        // statement or by an enclosing function; the second is a variable that
        // the two statements name as the same one.
        // A static local is one too: it is declared by the statement, and its
        // address says nothing about what it is. A structured binding is a
        // variable of its own (the bindings of one declaration are different
        // variables, and a use names one of them): the declaration of the
        // structure declares them in order.
        auto IsLocal = [](const VarDecl *V) {
          if (const auto *Parm = dyn_cast_or_null<ParmVarDecl>(V))
            return isParameterOfPredicateCode(Parm);
          return V && (V->hasLocalStorage() || V->isLocalVarDecl());
        };
        const auto *Var = dyn_cast<VarDecl>(D);
        const auto *Binding = dyn_cast<BindingDecl>(D);
        if (Binding)
          Var = dyn_cast_or_null<VarDecl>(Binding->getDecomposedDecl());
        if (IsLocal(Var)) {
          auto [Pos, IsNew] = DeclaredLocals.try_emplace(
              D->getCanonicalDecl(), DeclaredLocals.size());
          ID.AddInteger(Pos->second);
          if (IsNew) {
            VisitType(cast<ValueDecl>(D)->getType());
            // What a variable is declared as besides its type: 'static int
            // s = 0;' is not 'int s = 0;' (the first is one variable of the
            // function, the second one of each call), nor 'constexpr'.
            ID.AddInteger(Var->getStorageClass());
            ID.AddInteger(Var->getTSCSpec());
            ID.AddBoolean(Var->isConstexpr());
            if (const auto *Decomposition = dyn_cast<DecompositionDecl>(D))
              for (const BindingDecl *B : Decomposition->bindings())
                VisitDecl(B);
          }
          return;
        }
        // A label that the statement declares: the order that it is met in.
        if (isa<LabelDecl>(D)) {
          ID.AddInteger(declaredLocalIndex(D));
          return;
        }
        // A declaration that declares nothing is what it is written with.
        if (const auto *Assert = dyn_cast<StaticAssertDecl>(D)) {
          Visit(Assert->getAssertExpr());
          ID.AddBoolean(Assert->getMessage());
          if (Assert->getMessage())
            Visit(Assert->getMessage());
          return;
        }
        if (const auto *Using = dyn_cast<UsingEnumDecl>(D)) {
          VisitDecl(Using->getEnumDecl());
          return;
        }
        // A class, an enumeration (and its enumerators), a type alias, or a
        // member of a class that a lambda or a do-expression of the statement
        // declares: each declaration of the statement declares its own, and
        // what is the same is what is declared in the same order.
        // A function that a block declares ('G l();') is a member of the
        // enclosing namespace, and is declared in the block (its lexical
        // context): a function that the predicate names and is not declared in
        // a function is one of the program.
        const auto *BlockFunction = dyn_cast<FunctionDecl>(D);
        if (BlockFunction &&
            (isa<CXXMethodDecl>(BlockFunction) ||
             !BlockFunction->getLexicalDeclContext()->isFunctionOrMethod()))
          BlockFunction = nullptr;
        if ((BlockFunction ||
             (isa<TagDecl, EnumConstantDecl, TypedefNameDecl, FieldDecl,
                  CXXMethodDecl>(D) &&
              !isLambdaClassOrMember(D) && isDeclaredByPredicateCode(D)))) {
          auto [Pos, IsNew] = DeclaredLocals.try_emplace(
              D->getCanonicalDecl(), DeclaredLocals.size());
          ID.AddInteger(Pos->second);
          // A member that is named is the one of that name: the first member
          // that the code meets is the first of the class, whichever one it is
          // ('l.a' and 'l.b' are not the same access). (A constructor, a
          // destructor and a conversion function are named by the class, that
          // each declaration of the predicate declares.)
          if (isa<FieldDecl, FunctionDecl>(D)) {
            DeclarationName Name = cast<NamedDecl>(D)->getDeclName();
            if (const IdentifierInfo *II = Name.getAsIdentifierInfo())
              ID.AddPointer(II);
            else if (Name.getNameKind() == DeclarationName::CXXOperatorName)
              ID.AddInteger(Name.getCXXOverloadedOperator());
          }
          if (IsNew) {
            if (const auto *Typedef = dyn_cast<TypedefNameDecl>(D)) {
              VisitType(Typedef->getUnderlyingType());
            } else if (const auto *Fn = dyn_cast<FunctionDecl>(D);
                       Fn && !isa<CXXMethodDecl>(Fn)) {
              // A function that the code declares in a block ('G l();'):
              // what it is called and its type.
              ID.AddPointer(Fn->getDeclName().getAsOpaquePtr());
              VisitType(Fn->getType());
            } else if (const auto *Tag = dyn_cast<TagDecl>(D)) {
              // What the declaration holds: the members and their types, the
              // enumerators and their values.
              ODRHash TagHash;
              TagHash.setHashLambdaBodies();
              TagHash.setWrittenRange(getWrittenRange());
              if (const auto *Enum = dyn_cast<EnumDecl>(Tag);
                  Enum && Enum->isCompleteDefinition())
                TagHash.AddEnumDecl(Enum->getDefinition());
              else if (const auto *Class = dyn_cast<CXXRecordDecl>(Tag);
                       Class && Class->hasDefinition())
                TagHash.AddCXXRecordDecl(Class->getDefinition());
              ID.AddInteger(TagHash.CalculateHash());
            }
          }
          return;
        }
        // A lambda that the statement declares, and what a call of it names:
        // its closure type and the members of that.
        const CXXRecordDecl *Closure = dyn_cast<CXXRecordDecl>(D);
        if (const auto *Method = dyn_cast<CXXMethodDecl>(D))
          Closure = Method->getParent();
        if (Closure && Closure->isLambda()) {
          visitClosure(Closure);
          if (const auto *Method = dyn_cast<CXXMethodDecl>(D))
            VisitName(Method->getDeclName(), /*TreatAsDecl=*/false);
          return;
        }
        // A specialization of a function template, or a member of a
        // specialization of a class template, whose arguments are types that
        // the statement declares ('use(L{})' of a local class L, 'v.size()' of
        // a 'V<L>'): each declaration of the predicate declares a class of its
        // own, and the specialization it makes is another one of the same
        // template, which is the same specialization where the arguments are
        // (the types that are declared in the same order) the same: it is named
        // by the template and the arguments, not by the address of the
        // specialization that one of the declarations happens to make first.
        // (The class can be one that is nested in the specialization, and the
        // function a specialization of a member template. The same is true of a
        // specialization of a variable template.)
        const auto *Fn = dyn_cast<FunctionDecl>(D);
        const auto *VarSpec = dyn_cast<VarTemplateSpecializationDecl>(D);
        if (Fn || VarSpec) {
          const Decl *Pattern = nullptr;
          SmallVector<TemplateArgument, 4> Args;
          auto SetTemplate = [&](const auto *Template) {
            while (const auto *From =
                       Template->getInstantiatedFromMemberTemplate())
              Template = From;
            Pattern = Template;
          };
          if (VarSpec) {
            SetTemplate(VarSpec->getSpecializedTemplate());
            llvm::append_range(Args, VarSpec->getTemplateArgs().asArray());
          } else if (const TemplateArgumentList *FnArgs =
                         Fn->getTemplateSpecializationArgs()) {
            SetTemplate(Fn->getPrimaryTemplate());
            llvm::append_range(Args, FnArgs->asArray());
          } else {
            Pattern =
                Fn->getTemplateInstantiationPattern(/*ForDefinition=*/false);
          }
          // (A friend that the class defines is made with the class.)
          for (const DeclContext *Class =
                   D->getFriendObjectKind() != Decl::FOK_None
                       ? D->getLexicalDeclContext()
                       : D->getDeclContext();
               Class->isRecord(); Class = Class->getParent())
            if (const auto *Spec =
                    dyn_cast<ClassTemplateSpecializationDecl>(Class);
                Spec && !isa<ClassTemplatePartialSpecializationDecl>(Spec))
              llvm::append_range(Args, Spec->getTemplateArgs().asArray());
          if (Pattern && llvm::any_of(Args, [&](const TemplateArgument &Arg) {
                return argumentIsTypeOfPredicateCode(Arg);
              })) {
            ID.AddPointer(Pattern->getCanonicalDecl());
            ID.AddInteger(Args.size());
            for (const TemplateArgument &Arg : Args)
              VisitTemplateArgument(Arg);
            return;
          }
        }
        // The object that a template argument of a closure type is.
        if (const auto *Object = dyn_cast<TemplateParamObjectDecl>(D);
            Object && argumentIsTypeOfPredicateCode(
                          TemplateArgument(Object->getType()))) {
          VisitType(Object->getType());
          VisitStructuralValue(Object->getValue());
          return;
        }
        // Any other member of such a specialization, and a static data member
        // of a class that the statement declares, is the one of that name.
        if (isa<FieldDecl, VarDecl, EnumConstantDecl, IndirectFieldDecl>(D)) {
          const DeclContext *Scope = D->getDeclContext();
          while (isa<EnumDecl>(Scope))
            Scope = Scope->getParent();
          if (const auto *Class = dyn_cast<CXXRecordDecl>(Scope);
              Class && !Class->isLambda()) {
            QualType ClassType = Context.getCanonicalTagType(Class);
            if (typeHasStructureOfItsOwn(ClassType)) {
              ID.AddPointer(cast<NamedDecl>(D)->getDeclName().getAsOpaquePtr());
              VisitType(ClassType);
              return;
            }
          }
        }
      }

      if (Canonical && D) {
        if (const NonTypeTemplateParmDecl *NTTP =
                dyn_cast<NonTypeTemplateParmDecl>(D)) {
          ID.AddInteger(NTTP->getDepth());
          ID.AddInteger(NTTP->getIndex());
          ID.AddBoolean(NTTP->isParameterPack());
          // C++20 [temp.over.link]p6:
          //   Two template-parameters are equivalent under the following
          //   conditions: [...] if they declare non-type template parameters,
          //   they have equivalent types ignoring the use of type-constraints
          //   for placeholder types
          //
          // TODO: Why do we need to include the type in the profile? It's not
          // part of the mangling.
          VisitType(Context.getUnconstrainedType(NTTP->getType()));
          return;
        }

        if (const ParmVarDecl *Parm = dyn_cast<ParmVarDecl>(D)) {
          // The Itanium C++ ABI uses the type, scope depth, and scope
          // index of a parameter when mangling expressions that involve
          // function parameters, so we will use the parameter's type for
          // establishing function parameter identity. That way, our
          // definition of "equivalent" (per C++ [temp.over.link]) is at
          // least as strong as the definition of "equivalent" used for
          // name mangling.
          //
          // TODO: The Itanium C++ ABI only uses the top-level cv-qualifiers,
          // not the entirety of the type.
          VisitType(Parm->getType());
          ID.AddInteger(Parm->getFunctionScopeDepth());
          ID.AddInteger(Parm->getFunctionScopeIndex());
          return;
        }

        if (const auto *RND = dyn_cast<ResultNameDecl>(D)) {
          // Pointer equality cannot be used on result names either, since the
          // result name on different declarations should be considered
          // equivalent. Result names of different declarations of a function
          // are the same entity: they are identified by their type and function
          // scope depth. (The result of a lambda that a predicate declares is
          // not the result of the function: it is named by the order that the
          // predicate declares it in, like the parameters of the lambda.)
          bool DeclaredByCode =
              Structural && isLambdaCallOperator(RND->getDeclContext());
          ID.AddBoolean(DeclaredByCode);
          if (DeclaredByCode) {
            ID.AddInteger(declaredLocalIndex(RND));
            return;
          }
          VisitType(RND->getType());
          ID.AddInteger(RND->getFunctionScopeDepth());
          return;
        }

        if (const TemplateTypeParmDecl *TTP =
                dyn_cast<TemplateTypeParmDecl>(D)) {
          ID.AddInteger(TTP->getDepth());
          ID.AddInteger(TTP->getIndex());
          ID.AddBoolean(TTP->isParameterPack());
          return;
        }

        if (const TemplateTemplateParmDecl *TTP =
                dyn_cast<TemplateTemplateParmDecl>(D)) {
          ID.AddInteger(TTP->getDepth());
          ID.AddInteger(TTP->getIndex());
          ID.AddBoolean(TTP->isParameterPack());
          return;
        }
      }

      ID.AddPointer(D ? D->getCanonicalDecl() : nullptr);
    }

    void VisitType(QualType T) override {
      if (Canonical && !T.isNull())
        T = Context.getCanonicalType(T);

      if (Structural && !T.isNull()) {
        // The closure type of a lambda that the statement declares.
        QualType Object = T.getNonReferenceType();
        if (const CXXRecordDecl *Closure = Object->getAsCXXRecordDecl();
            Closure && Closure->isLambda()) {
          visitClosure(Closure);
          ID.AddInteger(Object.getLocalFastQualifiers());
          ID.AddInteger(T->isLValueReferenceType() + 2 * T->isRValueReferenceType());
          return;
        }
        if (typeHasStructureOfItsOwn(T)) {
          // What the hash of the type holds is the type's: a type that is used
          // again (as the argument of each type that is built on it) is hashed
          // once.
          auto [Known, IsNew] = TypeHashes.try_emplace(T.getAsOpaquePtr(), 0);
          if (IsNew) {
            ODRHash TypeHash;
            TypeHash.setWrittenRange(getWrittenRange());
            TypeHash.AddQualType(T);
            Known->second = TypeHash.CalculateHash();
          }
          ID.AddInteger(Known->second);
          return;
        }
      }

      ID.AddPointer(T.getAsOpaquePtr());
    }

    /// Profile the closure type \p Closure (structural profile): by the order
    /// that it is met in and, if its lambda-expression is not in the predicate,
    /// by where that is. (A default template argument makes a closure type for
    /// each use.)
    void visitClosure(const CXXRecordDecl *Closure) {
      Closure = Closure->getCanonicalDecl();
      ID.AddInteger(declaredLocalIndex(Closure));
      const SourceManager &SM = Context.getSourceManager();
      SourceLocation Loc = Closure->getLocation();
      if (Written.isValid() &&
          !SM.isPointWithin(Loc, Written.getBegin(), Written.getEnd()))
        ODRHash::AddPlaceInText(ID, SM, Loc);
    }

    unsigned declaredLocalIndex(const Decl *D) {
      return DeclaredLocals
          .try_emplace(D->getCanonicalDecl(), DeclaredLocals.size())
          .first->second;
    }

    void VisitDeclaredParameter(const ParmVarDecl *Parm) override {
      // The parameter has the next index of the declarations of the code (as
      // the type of the one that is met first is what it is declared with), and
      // so has the default argument that it is declared with.
      VisitDecl(Parm);
      bool HasDefault = Parm->hasDefaultArg() && !Parm->hasUnparsedDefaultArg() &&
                        !Parm->hasUninstantiatedDefaultArg();
      ID.AddBoolean(HasDefault);
      if (HasDefault)
        Visit(Parm->getDefaultArg());
    }

    void VisitName(DeclarationName Name, bool /*TreatAsDecl*/) override {
      // The name of a constructor, a destructor or a conversion function is the
      // type that it is of, and the pointer of that is not what the same text
      // names where it is a type that the statement declares (each declaration
      // of the predicate declares one): the type is named as a type is.
      if (Structural) {
        switch (Name.getNameKind()) {
        case DeclarationName::CXXConstructorName:
        case DeclarationName::CXXDestructorName:
        case DeclarationName::CXXConversionFunctionName:
          ID.AddInteger(llvm::to_underlying(Name.getNameKind()));
          VisitType(Name.getCXXNameType());
          return;
        default:
          break;
        }
      }
      ID.AddPointer(Name.getAsOpaquePtr());
    }

    void VisitIdentifierInfo(const IdentifierInfo *II) override {
      ID.AddPointer(II);
    }

    void VisitNestedNameSpecifier(NestedNameSpecifier NNS) override {
      if (Canonical)
        NNS = NNS.getCanonical();
      // A type that the statement declares ('E::B' of a local enumeration) is
      // the one that each declaration declares, and is named by what it holds.
      if (Structural && NNS.getKind() == NestedNameSpecifier::Kind::Type &&
          typeHasStructureOfItsOwn(QualType(NNS.getAsType(), 0))) {
        ID.AddInteger(llvm::to_underlying(NNS.getKind()));
        VisitType(QualType(NNS.getAsType(), 0));
        return;
      }
      NNS.Profile(ID);
    }

    void VisitTemplateName(TemplateName Name) override {
      if (Canonical)
        Name = Context.getCanonicalTemplateName(Name);

      Name.Profile(ID);
    }
  };

  class StmtProfilerWithoutPointers : public StmtProfiler {
    ODRHash &Hash;
  public:
    StmtProfilerWithoutPointers(llvm::FoldingSetNodeID &ID, ODRHash &Hash)
        : StmtProfiler(ID, /*Canonical=*/Hash.hashesLambdaBodies(),
                       /*ProfileLambdaExpr=*/false,
                       /*Structural=*/Hash.hashesLambdaBodies()),
          Hash(Hash) {
      // The name of a function template is made of the hash: two expressions
      // that are equivalent have one, and it is the one of the expression that
      // was declared first. The hash is the canonical profile, with what the
      // declarations are in place of where they are.
      InCode = Structural && !Hash.isInCanonicalType();
    }

    SourceRange getWrittenRange() const override {
      return Hash.getWrittenRange();
    }
    void setWrittenRange(SourceRange Range) override {
      Hash.setWrittenRange(Range);
    }

  private:
    void HandleStmtClass(Stmt::StmtClass SC) override {
      if (SC == Stmt::UnresolvedLookupExprClass) {
        // Pretend that the name looked up is a Decl due to how templates
        // handle some Decl lookups.
        ID.AddInteger(Stmt::DeclRefExprClass);
      } else {
        ID.AddInteger(SC);
      }
    }

    void VisitType(QualType T) override { Hash.AddQualType(T); }

    void VisitName(DeclarationName Name, bool TreatAsDecl) override {
      if (TreatAsDecl) {
        // A Decl can be null, so each Decl is preceded by a boolean to
        // store its nullness.  Add a boolean here to match.
        ID.AddBoolean(true);
      }
      Hash.AddDeclarationName(Name, TreatAsDecl);
    }
    void VisitIdentifierInfo(const IdentifierInfo *II) override {
      ID.AddBoolean(II);
      if (II) {
        Hash.AddIdentifierInfo(II);
      }
    }
    void VisitDecl(const Decl *D) override {
      ID.AddBoolean(D);
      if (!D)
        return;
      if (!Structural) {
        Hash.AddDecl(D);
        return;
      }
      // A parameter of the declaration that the expression is written in (the
      // trailing return type, the requires-clause) is the one at that depth
      // and index, as the mangling of a function parameter has it ('fp'), and
      // not the one with that name: each declaration of a function template
      // has parameters of its own. So is one of a requires-expression, and any
      // one that is named in a type: that is what the profile tells it by.
      if (const auto *Parm = dyn_cast<ParmVarDecl>(D);
          Parm &&
          (!InCode || isa<RequiresExprBodyDecl>(Parm->getDeclContext()) ||
           !Hash.isDeclaredByCode(Parm))) {
        ID.AddInteger(Parm->getFunctionScopeDepth());
        ID.AddInteger(Parm->getFunctionScopeIndex());
        return;
      }
      // The result that a postcondition names, in the signature of a lambda
      // in it, is the result of the function whatever it is called.
      if (isa<ResultNameDecl>(D) &&
          !isLambdaCallOperator(D->getDeclContext())) {
        ID.AddInteger(D->getKind());
        return;
      }
      Hash.AddDecl(D);
      if (!InCode)
        return;

      // What the code declares is what it is declared as (a variable: see
      // VisitDeclaredVariable).
      if (const auto *Fn = dyn_cast<FunctionDecl>(D);
          Fn && Fn->getLexicalDeclContext()->isFunctionOrMethod() &&
          !isa<CXXMethodDecl>(Fn)) {
        // A function that the lambda declares (a declaration in a block): its
        // type, with the exception specification that it is written with, and
        // what it is declared with.
        Hash.AddQualType(Fn->getType());
        ID.AddInteger(Fn->getStorageClass());
        Hash.AddAttributes(Fn);
      } else if (const auto *Enum = dyn_cast<EnumDecl>(D);
                 Enum && Enum->getDeclContext()->isFunctionOrMethod() &&
                 Enum->isCompleteDefinition()) {
        // An enumeration that the lambda defines: its enumerators, their
        // values and its underlying type.
        ODRHash EnumHash;
        EnumHash.setHashLambdaBodies();
        EnumHash.setWrittenRange(getWrittenRange());
        EnumHash.AddEnumDecl(Enum->getDefinition());
        ID.AddInteger(EnumHash.CalculateHash());
      } else if (const auto *Class = dyn_cast<CXXRecordDecl>(D);
                 Class && !Class->isLambda() && Class->isLocalClass() &&
                 Class->hasDefinition()) {
        // A class that the lambda defines is the code of its members as well,
        // whose bodies the hash of a name is not.
        ODRHash ClassHash;
        ClassHash.setHashLambdaBodies();
        ClassHash.setWrittenRange(getWrittenRange());
        ClassHash.AddCXXRecordDecl(Class->getDefinition());
        ID.AddInteger(ClassHash.CalculateHash());
      }
    }
    void VisitDeclaredRequiresParameter(const ParmVarDecl *Parm) override {
      if (Structural)
        VisitType(Parm->getType());
    }
    void VisitDependentCallee(const DeclRefExpr *S) override {
      // 'A::f(t)' names the function that is declared or, where more than one
      // of them is, an overload set that is resolved when 't' is known: the
      // code is the same, and what is declared before it is not part of it.
      const auto *Fn = dyn_cast<FunctionDecl>(S->getDecl());
      if (!Structural || !Fn || Fn->isTemplateInstantiation() ||
          Hash.isDeclaredByCode(Fn)) {
        Visit(S);
        return;
      }
      const ASTContext &Context = Fn->getASTContext();
      const DeclContext *DC = Fn->getDeclContext()->getRedeclContext();
      NestedNameSpecifier Scope = NestedNameSpecifier::getGlobal();
      if (const auto *NS = dyn_cast<NamespaceDecl>(DC))
        Scope = NestedNameSpecifier(Context, NS->getFirstDecl(), std::nullopt);
      else if (const auto *Class = dyn_cast<CXXRecordDecl>(DC))
        Scope = NestedNameSpecifier(
            Context.getCanonicalTagType(Class).getTypePtr());
      VisitStmtNoChildren(S);
      VisitNestedNameSpecifier(Scope);
      VisitName(Fn->getDeclName(), /*TreatAsDecl=*/true);
      ID.AddBoolean(false);
    }
    void VisitTemplateName(TemplateName Name) override {
      Hash.AddTemplateName(Name);
    }
    void VisitNestedNameSpecifier(NestedNameSpecifier NNS) override {
      ID.AddBoolean(bool(NNS));
      if (NNS)
        Hash.AddNestedNameSpecifier(Structural ? NNS.getCanonical() : NNS);
    }
    // APValue::Profile identifies a reflected type or declaration by its
    // pointer, which differs for the same entity from one translation unit (or
    // module) to the next: two identical definitions would hash differently.
    void VisitReflectionValue(const APValue &Value) override {
      Hash.AddReflectionValue(Value);
    }
    void VisitStructuralValue(const APValue &Value) override {
      if (Structural)
        Hash.AddValueOfTemplateArgument(Value);
      else
        Value.Profile(ID);
    }
  };
}

void StmtProfiler::VisitStmt(const Stmt *S) {
  assert(S && "Requires non-null Stmt pointer");

  VisitStmtNoChildren(S);

  unsigned NumChildren = 0;
  for (const Stmt *SubStmt : S->children()) {
    ++NumChildren;
    if (SubStmt)
      Visit(SubStmt);
    else
      ID.AddInteger(0);
  }

  // Where the children end: 'g(t, g(t, t), t)' is not 'g(t, g(t, t, t))', and
  // '{ { a; } b; }' is not '{ { a; b; } }'. (Two forms of the same text do not
  // have the same children, see Textual.)
  if (!Textual || isa<CompoundStmt>(S))
    ID.AddInteger(NumChildren);
}

void StmtProfiler::VisitMatchPattern(const MatchPattern *P) {
  ID.AddInteger(P->getMatchPatternClass());
  switch (P->getMatchPatternClass()) {
  case MatchPattern::WildcardPatternClass:
    ID.AddBoolean(static_cast<const WildcardPattern *>(P)->isPackExpansion());
    return;
  case MatchPattern::ExpressionPatternClass: {
    const auto *EP = static_cast<const ExpressionPattern *>(P);
    ID.AddBoolean(EP->isPackExpansion());
    Visit(EP->getExpr());
    return;
  }
  case MatchPattern::ParenPatternClass:
    VisitMatchPattern(static_cast<const ParenPattern *>(P)->getSubPattern());
    return;
  case MatchPattern::DeclarationPatternClass:
    // (A declaration that is named by the order it is declared in, see
    // VisitDecl(), is profiled where it is declared: what names it later is
    // told apart from the declaration that comes after it by the order.)
    if (InCode)
      VisitLocalOfCode(
          static_cast<const DeclarationPattern *>(P)->getDeclaration());
    if (Structural ||
        (Canonical && (InCode || isDoExprBodyContext(
                                     static_cast<const DeclarationPattern *>(P)
                                         ->getDeclaration()
                                         ->getDeclContext()))))
      VisitDecl(static_cast<const DeclarationPattern *>(P)->getDeclaration());
    if (tellsWholeCode())
      if (const auto *Var = dyn_cast<VarDecl>(
              static_cast<const DeclarationPattern *>(P)->getDeclaration()))
        VisitDeclaredVariable(Var);
    VisitType(static_cast<const DeclarationPattern *>(P)
                  ->getDeclaration()
                  ->getType());
    return;
  case MatchPattern::TypePatternClass:
    VisitType(static_cast<const TypePattern *>(P)->getType());
    return;
  case MatchPattern::OrPatternClass: {
    const auto *OP = static_cast<const OrPattern *>(P);
    ID.AddInteger(OP->alternatives().size());
    // (What the code names is a variable that stands for the ones that the
    // alternatives declare.)
    if (InCode)
      for (const VarDecl *Binding : OP->bindings())
        VisitLocalOfCode(Binding);
    for (const MatchPattern *Alternative : OP->alternatives())
      VisitMatchPattern(Alternative);
    return;
  }
  case MatchPattern::AlternativePatternClass: {
    const auto *AP = static_cast<const AlternativePattern *>(P);
    ID.AddInteger(AP->getAlternativeKind());
    VisitIdentifierInfo(AP->getName());
    if (const ConceptReference *Constraint = AP->getTypeConstraintSelector()) {
      VisitTemplateName(TemplateName(Constraint->getNamedConcept()));
      if (const ASTTemplateArgumentListInfo *Args =
              Constraint->getTemplateArgsAsWritten())
        VisitTemplateArguments(Args->getTemplateArgs(), Args->NumTemplateArgs);
    }
    if (AP->getSelector())
      VisitMatchPattern(AP->getSelector());
    if (AP->getSubPattern())
      VisitMatchPattern(AP->getSubPattern());
    return;
  }
  case MatchPattern::DecompositionPatternClass: {
    const auto *DP = static_cast<const DecompositionPattern *>(P);
    ID.AddInteger(DP->getNumPatterns());
    for (const MatchPattern *Child : DP->children())
      VisitMatchPattern(Child);
    return;
  }
  }
  llvm_unreachable("unknown match pattern kind");
}

/// The number of the arguments of a construction that are written: the
/// default arguments that the compiler adds are not (Textual).
static unsigned getNumWrittenArgs(const CXXConstructExpr *S) {
  unsigned N = S->getNumArgs();
  while (N && isa<CXXDefaultArgExpr>(S->getArg(N - 1)))
    --N;
  return N;
}

void StmtProfiler::VisitDeclaredVariable(const VarDecl *Var) {
  VisitType(Var->getType());
  // 'auto x = 1' is not written as 'int x = 1' is.
  ID.AddBoolean(Var->getType()->getContainedDeducedType() != nullptr);
  if (const auto *Written = dyn_cast<DecltypeType>(Var->getType().getTypePtr()))
    Visit(Written->getUnderlyingExpr());
  ID.AddInteger(Var->getInitStyle());
  ID.AddInteger(Var->getStorageClass());
  ID.AddInteger(Var->getTSCSpec());
  ID.AddBoolean(Var->isConstexpr());
  // The names are declared in order: 'auto [a, b]' is not 'auto [b, a]'.
  if (const auto *Decomposition = dyn_cast<DecompositionDecl>(Var))
    for (const BindingDecl *Binding : Decomposition->bindings())
      VisitDecl(Binding);
  VisitAttributes(Var);
}

void StmtProfiler::VisitDeclaration(const Decl *D) {
  switch (D->getKind()) {
  case Decl::StaticAssert: {
    const auto *Assert = cast<StaticAssertDecl>(D);
    ID.AddInteger(D->getKind());
    Visit(Assert->getAssertExpr());
    ID.AddBoolean(Assert->getMessage());
    if (Assert->getMessage())
      Visit(Assert->getMessage());
    return;
  }
  case Decl::ExpansionStmt:
    ID.AddInteger(D->getKind());
    Visit(cast<ExpansionStmtDecl>(D)->getStmt());
    return;
  case Decl::UsingDirective:
    ID.AddInteger(D->getKind());
    VisitDecl(cast<UsingDirectiveDecl>(D)->getNominatedNamespace());
    return;
  case Decl::NamespaceAlias:
    ID.AddInteger(D->getKind());
    VisitName(cast<NamespaceAliasDecl>(D)->getDeclName());
    VisitDecl(cast<NamespaceAliasDecl>(D)->getNamespace());
    return;
  case Decl::Using:
    ID.AddInteger(D->getKind());
    VisitNestedNameSpecifier(cast<UsingDecl>(D)->getQualifier());
    VisitName(cast<UsingDecl>(D)->getDeclName());
    ID.AddBoolean(cast<UsingDecl>(D)->hasTypename());
    return;
  case Decl::UsingEnum:
    ID.AddInteger(D->getKind());
    VisitDecl(cast<UsingEnumDecl>(D)->getEnumDecl());
    return;
  case Decl::Typedef:
  case Decl::TypeAlias:
    // (The one that a predicate declares is named by the order.)
    if (Textual)
      break;
    ID.AddInteger(D->getKind());
    VisitName(cast<TypedefNameDecl>(D)->getDeclName());
    VisitType(cast<TypedefNameDecl>(D)->getUnderlyingType());
    VisitAttributes(D);
    return;
  default:
    break;
  }
  VisitDecl(D);
  if (const auto *Var = dyn_cast<VarDecl>(D); Var && !Textual)
    VisitDeclaredVariable(Var);
}

void StmtProfiler::VisitAttributes(const Decl *D) {
  if (D->hasAttrs())
    VisitAttributes(
        ArrayRef<const Attr *>(D->getAttrs().begin(), D->getAttrs().end()),
        &D->getASTContext().getSourceManager(), /*IncludeImplicit=*/false);
  else
    ID.AddInteger(0);
}

void StmtProfiler::VisitAttributes(ArrayRef<const Attr *> Attrs,
                                   const SourceManager *SM,
                                   bool IncludeImplicit) {
  ODRHash::ProfileAttributes(
      ID, Attrs, SM, getWrittenRange(), IncludeImplicit,
      [&](const Stmt *S) { Visit(S); }, [&](QualType T) { VisitType(T); });
}

void StmtProfiler::VisitDeclStmt(const DeclStmt *S) {
  if (Textual) {
    // A variable whose type is dependent where the function is a template and
    // the specifier is parsed with it has the initializer that is written, and
    // the one that is not (the default initialization of an object of a class
    // type) is not made. The initializer of another is what is written: the
    // object that is constructed from it ('L l = L();' is not a copy of a
    // temporary), the arguments in parentheses ('L l(a, b);').
    struct WrittenInitializer {
      const Stmt *Init = nullptr;
      bool IsParenList = false;
      /// 'L l = {};': the list is initialized from a copy-list-initialization,
      /// which is not the direct-list-initialization 'L l{};' ([dcl.init.list]:
      /// the first one cannot call an explicit constructor).
      bool IsCopyList = false;
      const CXXConstructExpr *Construct = nullptr;
    };
    llvm::DenseMap<const Stmt *, WrittenInitializer> Written;
    for (const Decl *D : S->decls()) {
      const auto *Var = dyn_cast<VarDecl>(D);
      const Expr *Init = Var ? Var->getInit() : nullptr;
      if (!Init)
        continue;
      const Expr *Peeled = Init;
      for (;;) {
        if (const auto *Cleanups = dyn_cast<ExprWithCleanups>(Peeled))
          Peeled = Cleanups->getSubExpr();
        else if (const auto *Temporary =
                     dyn_cast<MaterializeTemporaryExpr>(Peeled))
          Peeled = Temporary->getSubExpr();
        else if (const auto *Bound = dyn_cast<CXXBindTemporaryExpr>(Peeled))
          Peeled = Bound->getSubExpr();
        else if (const auto *Construct = dyn_cast<CXXConstructExpr>(Peeled);
                 Construct &&
                 Construct->getStmtClass() == Stmt::CXXConstructExprClass &&
                 Var->getInitStyle() == VarDecl::CInit &&
                 getNumWrittenArgs(Construct) == 1)
          Peeled = Construct->getArg(0);
        else
          break;
      }
      WrittenInitializer &Entry = Written[Init];
      const auto *Construct = dyn_cast<CXXConstructExpr>(Peeled);
      if (Construct && Construct->getStmtClass() != Stmt::CXXConstructExprClass)
        Construct = nullptr;
      // Default initialization ('L l;') is a construction without arguments
      // that is not written, whether the object is initialized by what the
      // declaration is written with or by the default constructor that it
      // calls (a class that has default member initializers).
      if (Var->getInitStyle() != VarDecl::ListInit && Construct &&
          !Construct->isListInitialization() &&
          getNumWrittenArgs(Construct) == 0)
        continue; // Nothing is written.
      if (Var->getInitStyle() == VarDecl::CallInit &&
          !isa<ParenListExpr>(Peeled)) {
        Entry.IsParenList = true;
        if (Construct && !Construct->isListInitialization())
          Entry.Construct = Construct;
        else
          Entry.Init = Peeled;
        continue;
      }
      Entry.Init = Peeled;
      Entry.IsCopyList = Var->getInitStyle() == VarDecl::CInit &&
                         (isa<InitListExpr>(Peeled) ||
                          (Construct && Construct->isListInitialization()));
    }
    VisitStmtNoChildren(S);
    for (const Stmt *Child : S->children()) {
      if (!Child) {
        ID.AddInteger(0);
        continue;
      }
      auto Found = Written.find(Child);
      if (Found == Written.end()) {
        Visit(Child);
        continue;
      }
      const WrittenInitializer &Entry = Found->second;
      if (Entry.IsParenList)
        HandleStmtClass(Stmt::ParenListExprClass);
      if (Entry.IsCopyList)
        ID.AddBoolean(true);
      if (Entry.Construct) {
        for (unsigned I = 0, N = getNumWrittenArgs(Entry.Construct); I != N;
             ++I)
          Visit(Entry.Construct->getArg(I));
      } else if (Entry.Init) {
        Visit(Entry.Init);
      }
    }
    for (const auto *D : S->decls())
      VisitDeclaration(D);
    return;
  }
  if (InCode)
    for (const auto *D : S->decls())
      VisitLocalOfCode(D);
  VisitStmt(S);
  for (const auto *D : S->decls()) {
    if (InCode)
      VisitDeclaration(D);
    else
      VisitDecl(D);
  }
}

void StmtProfiler::VisitNullStmt(const NullStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCompoundStmt(const CompoundStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCaseStmt(const CaseStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitDefaultStmt(const DefaultStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitLabelStmt(const LabelStmt *S) {
  VisitStmt(S);
  VisitDecl(S->getDecl());
}

void StmtProfiler::VisitAttributedStmt(const AttributedStmt *S) {
  VisitStmt(S);
  // Which attributes there are: their arguments and spellings are not part of
  // the identity of the statement, but they are of what the code of a
  // lambda-expression is ('[[assume(x > 0)]]' is not '[[assume(x > 1)]]').
  for (const Attr *A : S->getAttrs())
    ID.AddInteger(A->getKind());
  if (InCode)
    VisitAttributes(S->getAttrs(), /*SM=*/nullptr, /*IncludeImplicit=*/true);
}

void StmtProfiler::VisitIfStmt(const IfStmt *S) {
  VisitStmt(S);
  VisitDecl(S->getConditionVariable());
  // 'if consteval { A } else { B }' and 'if !consteval { A } else { B }' have
  // the same operands, as do 'if constexpr (c)' and 'if (c)': the code is not
  // the same.
  if (InCode) {
    ID.AddBoolean(S->isConstexpr());
    ID.AddBoolean(S->isConsteval());
    ID.AddBoolean(S->isNegatedConsteval());
  }
}

void StmtProfiler::VisitSwitchStmt(const SwitchStmt *S) {
  VisitStmt(S);
  VisitDecl(S->getConditionVariable());
}

void StmtProfiler::VisitWhileStmt(const WhileStmt *S) {
  VisitStmt(S);
  VisitDecl(S->getConditionVariable());
}

void StmtProfiler::VisitDoStmt(const DoStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitForStmt(const ForStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitGotoStmt(const GotoStmt *S) {
  VisitStmt(S);
  VisitDecl(S->getLabel());
}

void StmtProfiler::VisitIndirectGotoStmt(const IndirectGotoStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitContinueStmt(const ContinueStmt *S) {
  VisitStmt(S);
  if (S->hasLabelTarget())
    VisitDecl(S->getLabelDecl());
}

void StmtProfiler::VisitBreakStmt(const BreakStmt *S) {
  VisitStmt(S);
  if (S->hasLabelTarget())
    VisitDecl(S->getLabelDecl());
}

void StmtProfiler::VisitReturnStmt(const ReturnStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitDeferStmt(const DeferStmt *S) { VisitStmt(S); }

void StmtProfiler::VisitGCCAsmStmt(const GCCAsmStmt *S) {
  VisitStmt(S);
  ID.AddBoolean(S->isVolatile());
  ID.AddBoolean(S->isSimple());
  // The strings are what the statement is: 'asm("")' is not 'asm("nop")'
  // (VisitExpr does not profile the bytes of a string literal, Visit does).
  Visit(S->getAsmStringExpr());
  ID.AddInteger(S->getNumOutputs());
  for (unsigned I = 0, N = S->getNumOutputs(); I != N; ++I) {
    ID.AddString(S->getOutputName(I));
    Visit(S->getOutputConstraintExpr(I));
  }
  ID.AddInteger(S->getNumInputs());
  for (unsigned I = 0, N = S->getNumInputs(); I != N; ++I) {
    ID.AddString(S->getInputName(I));
    Visit(S->getInputConstraintExpr(I));
  }
  ID.AddInteger(S->getNumClobbers());
  for (unsigned I = 0, N = S->getNumClobbers(); I != N; ++I)
    Visit(S->getClobberExpr(I));
  ID.AddInteger(S->getNumLabels());
  for (auto *L : S->labels())
    VisitDecl(L->getLabel());
}

void StmtProfiler::VisitMSAsmStmt(const MSAsmStmt *S) {
  // FIXME: Implement MS style inline asm statement profiler.
  VisitStmt(S);
}

void StmtProfiler::VisitCXXCatchStmt(const CXXCatchStmt *S) {
  if (InCode && S->getExceptionDecl())
    VisitLocalOfCode(S->getExceptionDecl());
  VisitStmt(S);
  VisitType(S->getCaughtType());
}

void StmtProfiler::VisitCXXTryStmt(const CXXTryStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCXXForRangeStmt(const CXXForRangeStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitMSDependentExistsStmt(const MSDependentExistsStmt *S) {
  VisitStmt(S);
  ID.AddBoolean(S->isIfExists());
  VisitNestedNameSpecifier(S->getQualifierLoc().getNestedNameSpecifier());
  VisitName(S->getNameInfo().getName());
}

void StmtProfiler::VisitSEHTryStmt(const SEHTryStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitSEHFinallyStmt(const SEHFinallyStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitSEHExceptStmt(const SEHExceptStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitSEHLeaveStmt(const SEHLeaveStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCapturedStmt(const CapturedStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitSYCLKernelCallStmt(const SYCLKernelCallStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitObjCForCollectionStmt(const ObjCForCollectionStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitObjCAtCatchStmt(const ObjCAtCatchStmt *S) {
  VisitStmt(S);
  ID.AddBoolean(S->hasEllipsis());
  if (S->getCatchParamDecl())
    VisitType(S->getCatchParamDecl()->getType());
}

void StmtProfiler::VisitObjCAtFinallyStmt(const ObjCAtFinallyStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitObjCAtTryStmt(const ObjCAtTryStmt *S) {
  VisitStmt(S);
}

void
StmtProfiler::VisitObjCAtSynchronizedStmt(const ObjCAtSynchronizedStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitObjCAtThrowStmt(const ObjCAtThrowStmt *S) {
  VisitStmt(S);
}

void
StmtProfiler::VisitObjCAutoreleasePoolStmt(const ObjCAutoreleasePoolStmt *S) {
  VisitStmt(S);
}

namespace {
class OMPClauseProfiler : public ConstOMPClauseVisitor<OMPClauseProfiler> {
  StmtProfiler *Profiler;
  /// Process clauses with list of variables.
  template <typename T>
  void VisitOMPClauseList(T *Node);

public:
  OMPClauseProfiler(StmtProfiler *P) : Profiler(P) { }
#define GEN_CLANG_CLAUSE_CLASS
#define CLAUSE_CLASS(Enum, Str, Class) void Visit##Class(const Class *C);
#include "llvm/Frontend/OpenMP/OMP.inc"
  void VisitOMPClauseWithPreInit(const OMPClauseWithPreInit *C);
  void VisitOMPClauseWithPostUpdate(const OMPClauseWithPostUpdate *C);
};

void OMPClauseProfiler::VisitOMPClauseWithPreInit(
    const OMPClauseWithPreInit *C) {
  if (auto *S = C->getPreInitStmt())
    Profiler->VisitStmt(S);
}

void OMPClauseProfiler::VisitOMPClauseWithPostUpdate(
    const OMPClauseWithPostUpdate *C) {
  VisitOMPClauseWithPreInit(C);
  if (auto *E = C->getPostUpdateExpr())
    Profiler->VisitStmt(E);
}

void OMPClauseProfiler::VisitOMPIfClause(const OMPIfClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getCondition())
    Profiler->VisitStmt(C->getCondition());
}

void OMPClauseProfiler::VisitOMPFinalClause(const OMPFinalClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getCondition())
    Profiler->VisitStmt(C->getCondition());
}

void OMPClauseProfiler::VisitOMPNumThreadsClause(const OMPNumThreadsClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getNumThreads())
    Profiler->VisitStmt(C->getNumThreads());
}

void OMPClauseProfiler::VisitOMPAlignClause(const OMPAlignClause *C) {
  if (C->getAlignment())
    Profiler->VisitStmt(C->getAlignment());
}

void OMPClauseProfiler::VisitOMPSafelenClause(const OMPSafelenClause *C) {
  if (C->getSafelen())
    Profiler->VisitStmt(C->getSafelen());
}

void OMPClauseProfiler::VisitOMPSimdlenClause(const OMPSimdlenClause *C) {
  if (C->getSimdlen())
    Profiler->VisitStmt(C->getSimdlen());
}

void OMPClauseProfiler::VisitOMPSizesClause(const OMPSizesClause *C) {
  for (auto *E : C->getSizesRefs())
    if (E)
      Profiler->VisitExpr(E);
}

void OMPClauseProfiler::VisitOMPPermutationClause(
    const OMPPermutationClause *C) {
  for (Expr *E : C->getArgsRefs())
    if (E)
      Profiler->VisitExpr(E);
}

void OMPClauseProfiler::VisitOMPFullClause(const OMPFullClause *C) {}

void OMPClauseProfiler::VisitOMPPartialClause(const OMPPartialClause *C) {
  if (const Expr *Factor = C->getFactor())
    Profiler->VisitExpr(Factor);
}

void OMPClauseProfiler::VisitOMPLoopRangeClause(const OMPLoopRangeClause *C) {
  if (const Expr *First = C->getFirst())
    Profiler->VisitExpr(First);
  if (const Expr *Count = C->getCount())
    Profiler->VisitExpr(Count);
}

void OMPClauseProfiler::VisitOMPAllocatorClause(const OMPAllocatorClause *C) {
  if (C->getAllocator())
    Profiler->VisitStmt(C->getAllocator());
}

void OMPClauseProfiler::VisitOMPCollapseClause(const OMPCollapseClause *C) {
  if (C->getNumForLoops())
    Profiler->VisitStmt(C->getNumForLoops());
}

void OMPClauseProfiler::VisitOMPDetachClause(const OMPDetachClause *C) {
  if (Expr *Evt = C->getEventHandler())
    Profiler->VisitStmt(Evt);
}

void OMPClauseProfiler::VisitOMPNovariantsClause(const OMPNovariantsClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getCondition())
    Profiler->VisitStmt(C->getCondition());
}

void OMPClauseProfiler::VisitOMPNocontextClause(const OMPNocontextClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getCondition())
    Profiler->VisitStmt(C->getCondition());
}

void OMPClauseProfiler::VisitOMPDefaultClause(const OMPDefaultClause *C) { }

void OMPClauseProfiler::VisitOMPThreadsetClause(const OMPThreadsetClause *C) {}

void OMPClauseProfiler::VisitOMPProcBindClause(const OMPProcBindClause *C) { }

void OMPClauseProfiler::VisitOMPUnifiedAddressClause(
    const OMPUnifiedAddressClause *C) {}

void OMPClauseProfiler::VisitOMPUnifiedSharedMemoryClause(
    const OMPUnifiedSharedMemoryClause *C) {}

void OMPClauseProfiler::VisitOMPReverseOffloadClause(
    const OMPReverseOffloadClause *C) {}

void OMPClauseProfiler::VisitOMPDynamicAllocatorsClause(
    const OMPDynamicAllocatorsClause *C) {}

void OMPClauseProfiler::VisitOMPAtomicDefaultMemOrderClause(
    const OMPAtomicDefaultMemOrderClause *C) {}

void OMPClauseProfiler::VisitOMPSelfMapsClause(const OMPSelfMapsClause *C) {}

void OMPClauseProfiler::VisitOMPAtClause(const OMPAtClause *C) {}

void OMPClauseProfiler::VisitOMPSeverityClause(const OMPSeverityClause *C) {}

void OMPClauseProfiler::VisitOMPMessageClause(const OMPMessageClause *C) {
  if (C->getMessageString())
    Profiler->VisitStmt(C->getMessageString());
}

void OMPClauseProfiler::VisitOMPScheduleClause(const OMPScheduleClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (auto *S = C->getChunkSize())
    Profiler->VisitStmt(S);
}

void OMPClauseProfiler::VisitOMPOrderedClause(const OMPOrderedClause *C) {
  if (auto *Num = C->getNumForLoops())
    Profiler->VisitStmt(Num);
}

void OMPClauseProfiler::VisitOMPNowaitClause(const OMPNowaitClause *C) {
  if (C->getCondition())
    Profiler->VisitStmt(C->getCondition());
}

void OMPClauseProfiler::VisitOMPUntiedClause(const OMPUntiedClause *) {}

void OMPClauseProfiler::VisitOMPMergeableClause(const OMPMergeableClause *) {}

void OMPClauseProfiler::VisitOMPReadClause(const OMPReadClause *) {}

void OMPClauseProfiler::VisitOMPWriteClause(const OMPWriteClause *) {}

void OMPClauseProfiler::VisitOMPUpdateClause(const OMPUpdateClause *) {}

void OMPClauseProfiler::VisitOMPCaptureClause(const OMPCaptureClause *) {}

void OMPClauseProfiler::VisitOMPCompareClause(const OMPCompareClause *) {}

void OMPClauseProfiler::VisitOMPFailClause(const OMPFailClause *) {}

void OMPClauseProfiler::VisitOMPAbsentClause(const OMPAbsentClause *) {}

void OMPClauseProfiler::VisitOMPHoldsClause(const OMPHoldsClause *) {}

void OMPClauseProfiler::VisitOMPContainsClause(const OMPContainsClause *) {}

void OMPClauseProfiler::VisitOMPNoOpenMPClause(const OMPNoOpenMPClause *) {}

void OMPClauseProfiler::VisitOMPNoOpenMPRoutinesClause(
    const OMPNoOpenMPRoutinesClause *) {}

void OMPClauseProfiler::VisitOMPNoOpenMPConstructsClause(
    const OMPNoOpenMPConstructsClause *) {}

void OMPClauseProfiler::VisitOMPNoParallelismClause(
    const OMPNoParallelismClause *) {}

void OMPClauseProfiler::VisitOMPSeqCstClause(const OMPSeqCstClause *) {}

void OMPClauseProfiler::VisitOMPAcqRelClause(const OMPAcqRelClause *) {}

void OMPClauseProfiler::VisitOMPAcquireClause(const OMPAcquireClause *) {}

void OMPClauseProfiler::VisitOMPReleaseClause(const OMPReleaseClause *) {}

void OMPClauseProfiler::VisitOMPRelaxedClause(const OMPRelaxedClause *) {}

void OMPClauseProfiler::VisitOMPWeakClause(const OMPWeakClause *) {}

void OMPClauseProfiler::VisitOMPThreadsClause(const OMPThreadsClause *) {}

void OMPClauseProfiler::VisitOMPSIMDClause(const OMPSIMDClause *) {}

void OMPClauseProfiler::VisitOMPNogroupClause(const OMPNogroupClause *) {}

void OMPClauseProfiler::VisitOMPInitClause(const OMPInitClause *C) {
  VisitOMPClauseList(C);
}

void OMPClauseProfiler::VisitOMPUseClause(const OMPUseClause *C) {
  if (C->getInteropVar())
    Profiler->VisitStmt(C->getInteropVar());
}

void OMPClauseProfiler::VisitOMPDestroyClause(const OMPDestroyClause *C) {
  if (C->getInteropVar())
    Profiler->VisitStmt(C->getInteropVar());
}

void OMPClauseProfiler::VisitOMPFilterClause(const OMPFilterClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getThreadID())
    Profiler->VisitStmt(C->getThreadID());
}

template<typename T>
void OMPClauseProfiler::VisitOMPClauseList(T *Node) {
  for (auto *E : Node->varlist()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}

void OMPClauseProfiler::VisitOMPPrivateClause(const OMPPrivateClause *C) {
  VisitOMPClauseList(C);
  for (auto *E : C->private_copies()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void
OMPClauseProfiler::VisitOMPFirstprivateClause(const OMPFirstprivateClause *C) {
  VisitOMPClauseList(C);
  VisitOMPClauseWithPreInit(C);
  for (auto *E : C->private_copies()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->inits()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void
OMPClauseProfiler::VisitOMPLastprivateClause(const OMPLastprivateClause *C) {
  VisitOMPClauseList(C);
  VisitOMPClauseWithPostUpdate(C);
  for (auto *E : C->source_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->destination_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->assignment_ops()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void OMPClauseProfiler::VisitOMPSharedClause(const OMPSharedClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPReductionClause(
                                         const OMPReductionClause *C) {
  Profiler->VisitNestedNameSpecifier(
      C->getQualifierLoc().getNestedNameSpecifier());
  Profiler->VisitName(C->getNameInfo().getName());
  VisitOMPClauseList(C);
  VisitOMPClauseWithPostUpdate(C);
  for (auto *E : C->privates()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->lhs_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->rhs_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->reduction_ops()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  if (C->getModifier() == clang::OMPC_REDUCTION_inscan) {
    for (auto *E : C->copy_ops()) {
      if (E)
        Profiler->VisitStmt(E);
    }
    for (auto *E : C->copy_array_temps()) {
      if (E)
        Profiler->VisitStmt(E);
    }
    for (auto *E : C->copy_array_elems()) {
      if (E)
        Profiler->VisitStmt(E);
    }
  }
}
void OMPClauseProfiler::VisitOMPTaskReductionClause(
    const OMPTaskReductionClause *C) {
  Profiler->VisitNestedNameSpecifier(
      C->getQualifierLoc().getNestedNameSpecifier());
  Profiler->VisitName(C->getNameInfo().getName());
  VisitOMPClauseList(C);
  VisitOMPClauseWithPostUpdate(C);
  for (auto *E : C->privates()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->lhs_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->rhs_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->reduction_ops()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void OMPClauseProfiler::VisitOMPInReductionClause(
    const OMPInReductionClause *C) {
  Profiler->VisitNestedNameSpecifier(
      C->getQualifierLoc().getNestedNameSpecifier());
  Profiler->VisitName(C->getNameInfo().getName());
  VisitOMPClauseList(C);
  VisitOMPClauseWithPostUpdate(C);
  for (auto *E : C->privates()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->lhs_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->rhs_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->reduction_ops()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->taskgroup_descriptors()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void OMPClauseProfiler::VisitOMPLinearClause(const OMPLinearClause *C) {
  VisitOMPClauseList(C);
  VisitOMPClauseWithPostUpdate(C);
  for (auto *E : C->privates()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->inits()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->updates()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->finals()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  if (C->getStep())
    Profiler->VisitStmt(C->getStep());
  if (C->getCalcStep())
    Profiler->VisitStmt(C->getCalcStep());
}
void OMPClauseProfiler::VisitOMPAlignedClause(const OMPAlignedClause *C) {
  VisitOMPClauseList(C);
  if (C->getAlignment())
    Profiler->VisitStmt(C->getAlignment());
}
void OMPClauseProfiler::VisitOMPCopyinClause(const OMPCopyinClause *C) {
  VisitOMPClauseList(C);
  for (auto *E : C->source_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->destination_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->assignment_ops()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void
OMPClauseProfiler::VisitOMPCopyprivateClause(const OMPCopyprivateClause *C) {
  VisitOMPClauseList(C);
  for (auto *E : C->source_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->destination_exprs()) {
    if (E)
      Profiler->VisitStmt(E);
  }
  for (auto *E : C->assignment_ops()) {
    if (E)
      Profiler->VisitStmt(E);
  }
}
void OMPClauseProfiler::VisitOMPFlushClause(const OMPFlushClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPDepobjClause(const OMPDepobjClause *C) {
  if (const Expr *Depobj = C->getDepobj())
    Profiler->VisitStmt(Depobj);
}
void OMPClauseProfiler::VisitOMPDependClause(const OMPDependClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPDeviceClause(const OMPDeviceClause *C) {
  if (C->getDevice())
    Profiler->VisitStmt(C->getDevice());
}
void OMPClauseProfiler::VisitOMPMapClause(const OMPMapClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPAllocateClause(const OMPAllocateClause *C) {
  if (Expr *Allocator = C->getAllocator())
    Profiler->VisitStmt(Allocator);
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPNumTeamsClause(const OMPNumTeamsClause *C) {
  VisitOMPClauseList(C);
  VisitOMPClauseWithPreInit(C);
}
void OMPClauseProfiler::VisitOMPThreadLimitClause(
    const OMPThreadLimitClause *C) {
  VisitOMPClauseList(C);
  VisitOMPClauseWithPreInit(C);
}
void OMPClauseProfiler::VisitOMPPriorityClause(const OMPPriorityClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getPriority())
    Profiler->VisitStmt(C->getPriority());
}
void OMPClauseProfiler::VisitOMPGrainsizeClause(const OMPGrainsizeClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getGrainsize())
    Profiler->VisitStmt(C->getGrainsize());
}
void OMPClauseProfiler::VisitOMPNumTasksClause(const OMPNumTasksClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (C->getNumTasks())
    Profiler->VisitStmt(C->getNumTasks());
}
void OMPClauseProfiler::VisitOMPHintClause(const OMPHintClause *C) {
  if (C->getHint())
    Profiler->VisitStmt(C->getHint());
}
void OMPClauseProfiler::VisitOMPToClause(const OMPToClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPFromClause(const OMPFromClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPUseDevicePtrClause(
    const OMPUseDevicePtrClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPUseDeviceAddrClause(
    const OMPUseDeviceAddrClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPIsDevicePtrClause(
    const OMPIsDevicePtrClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPHasDeviceAddrClause(
    const OMPHasDeviceAddrClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPNontemporalClause(
    const OMPNontemporalClause *C) {
  VisitOMPClauseList(C);
  for (auto *E : C->private_refs())
    Profiler->VisitStmt(E);
}
void OMPClauseProfiler::VisitOMPInclusiveClause(const OMPInclusiveClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPExclusiveClause(const OMPExclusiveClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPUsesAllocatorsClause(
    const OMPUsesAllocatorsClause *C) {
  for (unsigned I = 0, E = C->getNumberOfAllocators(); I < E; ++I) {
    OMPUsesAllocatorsClause::Data D = C->getAllocatorData(I);
    Profiler->VisitStmt(D.Allocator);
    if (D.AllocatorTraits)
      Profiler->VisitStmt(D.AllocatorTraits);
  }
}
void OMPClauseProfiler::VisitOMPAffinityClause(const OMPAffinityClause *C) {
  if (const Expr *Modifier = C->getModifier())
    Profiler->VisitStmt(Modifier);
  for (const Expr *E : C->varlist())
    Profiler->VisitStmt(E);
}
void OMPClauseProfiler::VisitOMPOrderClause(const OMPOrderClause *C) {}
void OMPClauseProfiler::VisitOMPBindClause(const OMPBindClause *C) {}
void OMPClauseProfiler::VisitOMPXDynCGroupMemClause(
    const OMPXDynCGroupMemClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (Expr *Size = C->getSize())
    Profiler->VisitStmt(Size);
}
void OMPClauseProfiler::VisitOMPDynGroupprivateClause(
    const OMPDynGroupprivateClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (auto *Size = C->getSize())
    Profiler->VisitStmt(Size);
}
void OMPClauseProfiler::VisitOMPDoacrossClause(const OMPDoacrossClause *C) {
  VisitOMPClauseList(C);
}
void OMPClauseProfiler::VisitOMPXAttributeClause(const OMPXAttributeClause *C) {
}
void OMPClauseProfiler::VisitOMPXBareClause(const OMPXBareClause *C) {}
} // namespace

void
StmtProfiler::VisitOMPExecutableDirective(const OMPExecutableDirective *S) {
  VisitStmt(S);
  OMPClauseProfiler P(this);
  ArrayRef<OMPClause *> Clauses = S->clauses();
  for (ArrayRef<OMPClause *>::iterator I = Clauses.begin(), E = Clauses.end();
       I != E; ++I)
    if (*I)
      P.Visit(*I);
}

void StmtProfiler::VisitOMPCanonicalLoop(const OMPCanonicalLoop *L) {
  VisitStmt(L);
}

void StmtProfiler::VisitOMPLoopBasedDirective(const OMPLoopBasedDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPLoopDirective(const OMPLoopDirective *S) {
  VisitOMPLoopBasedDirective(S);
}

void StmtProfiler::VisitOMPMetaDirective(const OMPMetaDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPParallelDirective(const OMPParallelDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPSimdDirective(const OMPSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPCanonicalLoopNestTransformationDirective(
    const OMPCanonicalLoopNestTransformationDirective *S) {
  VisitOMPLoopBasedDirective(S);
}

void StmtProfiler::VisitOMPTileDirective(const OMPTileDirective *S) {
  VisitOMPCanonicalLoopNestTransformationDirective(S);
}

void StmtProfiler::VisitOMPStripeDirective(const OMPStripeDirective *S) {
  VisitOMPCanonicalLoopNestTransformationDirective(S);
}

void StmtProfiler::VisitOMPUnrollDirective(const OMPUnrollDirective *S) {
  VisitOMPCanonicalLoopNestTransformationDirective(S);
}

void StmtProfiler::VisitOMPReverseDirective(const OMPReverseDirective *S) {
  VisitOMPCanonicalLoopNestTransformationDirective(S);
}

void StmtProfiler::VisitOMPInterchangeDirective(
    const OMPInterchangeDirective *S) {
  VisitOMPCanonicalLoopNestTransformationDirective(S);
}

void StmtProfiler::VisitOMPCanonicalLoopSequenceTransformationDirective(
    const OMPCanonicalLoopSequenceTransformationDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPFuseDirective(const OMPFuseDirective *S) {
  VisitOMPCanonicalLoopSequenceTransformationDirective(S);
}

void StmtProfiler::VisitOMPForDirective(const OMPForDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPForSimdDirective(const OMPForSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPSectionsDirective(const OMPSectionsDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPSectionDirective(const OMPSectionDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPScopeDirective(const OMPScopeDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPSingleDirective(const OMPSingleDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPMasterDirective(const OMPMasterDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPCriticalDirective(const OMPCriticalDirective *S) {
  VisitOMPExecutableDirective(S);
  VisitName(S->getDirectiveName().getName());
}

void
StmtProfiler::VisitOMPParallelForDirective(const OMPParallelForDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelForSimdDirective(
    const OMPParallelForSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelMasterDirective(
    const OMPParallelMasterDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPParallelMaskedDirective(
    const OMPParallelMaskedDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPParallelSectionsDirective(
    const OMPParallelSectionsDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTaskDirective(const OMPTaskDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTaskyieldDirective(const OMPTaskyieldDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPBarrierDirective(const OMPBarrierDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTaskwaitDirective(const OMPTaskwaitDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPAssumeDirective(const OMPAssumeDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPErrorDirective(const OMPErrorDirective *S) {
  VisitOMPExecutableDirective(S);
}
void StmtProfiler::VisitOMPTaskgroupDirective(const OMPTaskgroupDirective *S) {
  VisitOMPExecutableDirective(S);
  if (const Expr *E = S->getReductionRef())
    VisitStmt(E);
}

void StmtProfiler::VisitOMPFlushDirective(const OMPFlushDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPDepobjDirective(const OMPDepobjDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPScanDirective(const OMPScanDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPOrderedDirective(const OMPOrderedDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPAtomicDirective(const OMPAtomicDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetDirective(const OMPTargetDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetDataDirective(const OMPTargetDataDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetEnterDataDirective(
    const OMPTargetEnterDataDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetExitDataDirective(
    const OMPTargetExitDataDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetParallelDirective(
    const OMPTargetParallelDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetParallelForDirective(
    const OMPTargetParallelForDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTeamsDirective(const OMPTeamsDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPCancellationPointDirective(
    const OMPCancellationPointDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPCancelDirective(const OMPCancelDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTaskLoopDirective(const OMPTaskLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTaskLoopSimdDirective(
    const OMPTaskLoopSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPMasterTaskLoopDirective(
    const OMPMasterTaskLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPMaskedTaskLoopDirective(
    const OMPMaskedTaskLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPMasterTaskLoopSimdDirective(
    const OMPMasterTaskLoopSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPMaskedTaskLoopSimdDirective(
    const OMPMaskedTaskLoopSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelMasterTaskLoopDirective(
    const OMPParallelMasterTaskLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelMaskedTaskLoopDirective(
    const OMPParallelMaskedTaskLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelMasterTaskLoopSimdDirective(
    const OMPParallelMasterTaskLoopSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelMaskedTaskLoopSimdDirective(
    const OMPParallelMaskedTaskLoopSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPDistributeDirective(
    const OMPDistributeDirective *S) {
  VisitOMPLoopDirective(S);
}

void OMPClauseProfiler::VisitOMPDistScheduleClause(
    const OMPDistScheduleClause *C) {
  VisitOMPClauseWithPreInit(C);
  if (auto *S = C->getChunkSize())
    Profiler->VisitStmt(S);
}

void OMPClauseProfiler::VisitOMPDefaultmapClause(const OMPDefaultmapClause *) {}

void StmtProfiler::VisitOMPTargetUpdateDirective(
    const OMPTargetUpdateDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPDistributeParallelForDirective(
    const OMPDistributeParallelForDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPDistributeParallelForSimdDirective(
    const OMPDistributeParallelForSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPDistributeSimdDirective(
    const OMPDistributeSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetParallelForSimdDirective(
    const OMPTargetParallelForSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetSimdDirective(
    const OMPTargetSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTeamsDistributeDirective(
    const OMPTeamsDistributeDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTeamsDistributeSimdDirective(
    const OMPTeamsDistributeSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTeamsDistributeParallelForSimdDirective(
    const OMPTeamsDistributeParallelForSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTeamsDistributeParallelForDirective(
    const OMPTeamsDistributeParallelForDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetTeamsDirective(
    const OMPTargetTeamsDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPTargetTeamsDistributeDirective(
    const OMPTargetTeamsDistributeDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetTeamsDistributeParallelForDirective(
    const OMPTargetTeamsDistributeParallelForDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetTeamsDistributeParallelForSimdDirective(
    const OMPTargetTeamsDistributeParallelForSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetTeamsDistributeSimdDirective(
    const OMPTargetTeamsDistributeSimdDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPInteropDirective(const OMPInteropDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPDispatchDirective(const OMPDispatchDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPMaskedDirective(const OMPMaskedDirective *S) {
  VisitOMPExecutableDirective(S);
}

void StmtProfiler::VisitOMPGenericLoopDirective(
    const OMPGenericLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTeamsGenericLoopDirective(
    const OMPTeamsGenericLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetTeamsGenericLoopDirective(
    const OMPTargetTeamsGenericLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPParallelGenericLoopDirective(
    const OMPParallelGenericLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitOMPTargetParallelGenericLoopDirective(
    const OMPTargetParallelGenericLoopDirective *S) {
  VisitOMPLoopDirective(S);
}

void StmtProfiler::VisitExpr(const Expr *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitConstantExpr(const ConstantExpr *S) {
  // Profile exactly as the sub-expression.
  Visit(S->getSubExpr());
}

void StmtProfiler::VisitDeclRefExpr(const DeclRefExpr *S) {
  // An enumerator that the predicate declares, named with the enumeration
  // ('E::B'): a name that depends on the enumeration (which is, where the
  // function is a template and the specifier is parsed with it) is not looked
  // up yet, and is the name that is written, with what it is written in.
  if (Textual && S->hasQualifier() && isa<EnumConstantDecl>(S->getDecl()) &&
      isDeclaredByPredicateCode(S->getDecl())) {
    HandleStmtClass(Stmt::DependentScopeDeclRefExprClass);
    VisitName(S->getDecl()->getDeclName());
    VisitNestedNameSpecifier(S->getQualifier());
    ID.AddBoolean(false);
    return;
  }
  VisitExpr(S);
  if (!Canonical)
    VisitNestedNameSpecifier(S->getQualifier());
  VisitDecl(S->getDecl());
  if (!Canonical) {
    ID.AddBoolean(S->hasExplicitTemplateArgs());
    if (S->hasExplicitTemplateArgs())
      VisitTemplateArguments(S->getTemplateArgs(), S->getNumTemplateArgs());
  }
}

void StmtProfiler::VisitSYCLUniqueStableNameExpr(
    const SYCLUniqueStableNameExpr *S) {
  VisitExpr(S);
  VisitType(S->getTypeSourceInfo()->getType());
}

void StmtProfiler::VisitPredefinedExpr(const PredefinedExpr *S) {
  VisitExpr(S);
  ID.AddInteger(llvm::to_underlying(S->getIdentKind()));
}

void StmtProfiler::VisitOpenACCAsteriskSizeExpr(
    const OpenACCAsteriskSizeExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitIntegerLiteral(const IntegerLiteral *S) {
  VisitExpr(S);
  S->getValue().Profile(ID);

  QualType T = S->getType();
  if (Canonical)
    T = T.getCanonicalType();
  ID.AddInteger(T->getTypeClass());
  if (auto BitIntT = T->getAs<BitIntType>())
    BitIntT->Profile(ID);
  else
    ID.AddInteger(T->castAs<BuiltinType>()->getKind());
}

void StmtProfiler::VisitFixedPointLiteral(const FixedPointLiteral *S) {
  VisitExpr(S);
  S->getValue().Profile(ID);
  ID.AddInteger(S->getType()->castAs<BuiltinType>()->getKind());
}

void StmtProfiler::VisitCharacterLiteral(const CharacterLiteral *S) {
  VisitExpr(S);
  ID.AddInteger(llvm::to_underlying(S->getKind()));
  ID.AddInteger(S->getValue());
}

void StmtProfiler::VisitFloatingLiteral(const FloatingLiteral *S) {
  VisitExpr(S);
  S->getValue().Profile(ID);
  ID.AddBoolean(S->isExact());
  ID.AddInteger(S->getType()->castAs<BuiltinType>()->getKind());
}

void StmtProfiler::VisitImaginaryLiteral(const ImaginaryLiteral *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitStringLiteral(const StringLiteral *S) {
  VisitExpr(S);
  ID.AddString(S->getBytes());
  ID.AddInteger(llvm::to_underlying(S->getKind()));
}

void StmtProfiler::VisitParenExpr(const ParenExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitParenListExpr(const ParenListExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitUnaryOperator(const UnaryOperator *S) {
  VisitExpr(S);
  ID.AddInteger(S->getOpcode());
  if (Textual)
    ID.AddBoolean(false); // Not a call of a function (see the operator call).
}

void StmtProfiler::VisitOffsetOfExpr(const OffsetOfExpr *S) {
  VisitType(S->getTypeSourceInfo()->getType());
  unsigned n = S->getNumComponents();
  for (unsigned i = 0; i < n; ++i) {
    const OffsetOfNode &ON = S->getComponent(i);
    ID.AddInteger(ON.getKind());
    switch (ON.getKind()) {
    case OffsetOfNode::Array:
      // Expressions handled below.
      break;

    case OffsetOfNode::Field:
      VisitDecl(ON.getField());
      break;

    case OffsetOfNode::Identifier:
      VisitIdentifierInfo(ON.getFieldName());
      break;

    case OffsetOfNode::Base:
      // These nodes are implicit, and therefore don't need profiling.
      break;
    }
  }

  VisitExpr(S);
}

void
StmtProfiler::VisitUnaryExprOrTypeTraitExpr(const UnaryExprOrTypeTraitExpr *S) {
  VisitExpr(S);
  ID.AddInteger(S->getKind());
  if (S->isArgumentType())
    VisitType(S->getArgumentType());
}

void StmtProfiler::VisitArraySubscriptExpr(const ArraySubscriptExpr *S) {
  VisitExpr(S);
  if (Textual)
    ID.AddBoolean(false); // Not a call of a function (see the operator call).
}

void StmtProfiler::VisitMatrixSingleSubscriptExpr(
    const MatrixSingleSubscriptExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitMatrixSubscriptExpr(const MatrixSubscriptExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitArraySectionExpr(const ArraySectionExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitOMPArrayShapingExpr(const OMPArrayShapingExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitOMPIteratorExpr(const OMPIteratorExpr *S) {
  VisitExpr(S);
  for (unsigned I = 0, E = S->numOfIterators(); I < E; ++I)
    VisitDecl(S->getIteratorDecl(I));
}

void StmtProfiler::VisitCallExpr(const CallExpr *S) {
  if (const auto *Callee = dyn_cast<DeclRefExpr>(S->getCallee());
      Callee && Structural && S->isTypeDependent()) {
    VisitStmtNoChildren(S);
    VisitDependentCallee(Callee);
    for (const Expr *Arg : S->arguments())
      Visit(Arg);
    return;
  }
  VisitExpr(S);
}

void StmtProfiler::VisitMemberExpr(const MemberExpr *S) {
  // A member of a class that the predicate declares is named by what the
  // member is called: where the class is dependent the member is the first one
  // of that name (the overload is chosen when the call is built), where it is
  // not it is the one that is chosen. The arguments tell the overloads apart.
  if (const ValueDecl *Member = S->getMemberDecl();
      Textual && isa<CXXMethodDecl, FieldDecl>(Member) &&
      !isLambdaClassOrMember(Member) && isDeclaredByPredicateCode(Member)) {
    VisitWrittenMemberAccess(S->getBase(), Member->getDeclName(),
                             S->isArrow(), S->getQualifier());
    return;
  }
  VisitExpr(S);
  VisitDecl(S->getMemberDecl());
  if (!Canonical)
    VisitNestedNameSpecifier(S->getQualifier());
  // The qualifier is not part of what a canonical profile holds (the member
  // is what it names), but it is what tells 'p->f()' from 'p->B::f()': the
  // second is not a virtual call.
  if (InCode)
    ID.AddBoolean(S->hasQualifier());
  ID.AddBoolean(S->isArrow());
}

void StmtProfiler::VisitCompoundLiteralExpr(const CompoundLiteralExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->isFileScope());
  if (tellsWholeCode())
    VisitType(S->getTypeSourceInfo()->getType());
}

void StmtProfiler::VisitCastExpr(const CastExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitImplicitCastExpr(const ImplicitCastExpr *S) {
  if (Textual) {
    Visit(S->getSubExpr());
    return;
  }
  VisitCastExpr(S);
  ID.AddInteger(S->getValueKind());
}

void StmtProfiler::VisitExplicitCastExpr(const ExplicitCastExpr *S) {
  VisitCastExpr(S);
  VisitType(S->getTypeAsWritten());
}

void StmtProfiler::VisitCStyleCastExpr(const CStyleCastExpr *S) {
  VisitExplicitCastExpr(S);
}

void StmtProfiler::VisitBinaryOperator(const BinaryOperator *S) {
  VisitExpr(S);
  ID.AddInteger(S->getOpcode());
  if (Textual)
    ID.AddBoolean(false); // Not a call of a function (see the operator call).
}

void
StmtProfiler::VisitCompoundAssignOperator(const CompoundAssignOperator *S) {
  VisitBinaryOperator(S);
}

void StmtProfiler::VisitConditionalOperator(const ConditionalOperator *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitBinaryConditionalOperator(
    const BinaryConditionalOperator *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitAddrLabelExpr(const AddrLabelExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getLabel());
}

void StmtProfiler::VisitStmtExpr(const StmtExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitDoExpr(const DoExpr *S) {
  CodeRAII Code(*this, S);
  VisitExpr(S);
  ID.AddBoolean(S->hasInitStmt());
  ID.AddBoolean(S->hasExplicitType());
  if (S->hasExplicitType())
    VisitType(S->getExplicitType()->getType());
}

void StmtProfiler::VisitShuffleVectorExpr(const ShuffleVectorExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitConvertVectorExpr(const ConvertVectorExpr *S) {
  VisitExpr(S);
  if (tellsWholeCode())
    VisitType(S->getType());
}

void StmtProfiler::VisitChooseExpr(const ChooseExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitGNUNullExpr(const GNUNullExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitVAArgExpr(const VAArgExpr *S) {
  VisitExpr(S);
  if (tellsWholeCode())
    VisitType(S->getType());
}

void StmtProfiler::VisitInitListExpr(const InitListExpr *S) {
  if (S->getSyntacticForm()) {
    VisitInitListExpr(S->getSyntacticForm());
    return;
  }

  VisitExpr(S);
}

void StmtProfiler::VisitDesignatedInitExpr(const DesignatedInitExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->usesGNUSyntax());
  for (const DesignatedInitExpr::Designator &D : S->designators()) {
    if (D.isFieldDesignator()) {
      ID.AddInteger(0);
      VisitName(D.getFieldName());
      continue;
    }

    if (D.isArrayDesignator()) {
      ID.AddInteger(1);
    } else {
      assert(D.isArrayRangeDesignator());
      ID.AddInteger(2);
    }
    ID.AddInteger(D.getArrayIndex());
  }
}

// Seems that if VisitInitListExpr() only works on the syntactic form of an
// InitListExpr, then a DesignatedInitUpdateExpr is not encountered.
void StmtProfiler::VisitDesignatedInitUpdateExpr(
    const DesignatedInitUpdateExpr *S) {
  llvm_unreachable("Unexpected DesignatedInitUpdateExpr in syntactic form of "
                   "initializer");
}

void StmtProfiler::VisitArrayInitLoopExpr(const ArrayInitLoopExpr *S) {
  VisitExpr(S);
  // (The array that is copied is not a child of the opaque value.)
  if (const Expr *Array = S->getCommonExpr()->getSourceExpr(); Array && InCode)
    Visit(Array);
}

void StmtProfiler::VisitArrayInitIndexExpr(const ArrayInitIndexExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitNoInitExpr(const NoInitExpr *S) {
  llvm_unreachable("Unexpected NoInitExpr in syntactic form of initializer");
}

void StmtProfiler::VisitImplicitValueInitExpr(const ImplicitValueInitExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitExtVectorElementExpr(const ExtVectorElementExpr *S) {
  VisitExpr(S);
  VisitName(&S->getAccessor());
}

void StmtProfiler::VisitBlockExpr(const BlockExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getBlockDecl());
}

void StmtProfiler::VisitGenericSelectionExpr(const GenericSelectionExpr *S) {
  VisitExpr(S);
  for (const GenericSelectionExpr::ConstAssociation Assoc :
       S->associations()) {
    QualType T = Assoc.getType();
    if (T.isNull())
      ID.AddPointer(nullptr);
    else
      VisitType(T);
    VisitExpr(Assoc.getAssociationExpr());
  }
}

void StmtProfiler::VisitPseudoObjectExpr(const PseudoObjectExpr *S) {
  VisitExpr(S);
  for (PseudoObjectExpr::const_semantics_iterator
         i = S->semantics_begin(), e = S->semantics_end(); i != e; ++i)
    // Normally, we would not profile the source expressions of OVEs.
    if (const OpaqueValueExpr *OVE = dyn_cast<OpaqueValueExpr>(*i))
      Visit(OVE->getSourceExpr());
}

void StmtProfiler::VisitAtomicExpr(const AtomicExpr *S) {
  VisitExpr(S);
  ID.AddInteger(S->getOp());
}

void StmtProfiler::VisitConceptSpecializationExpr(
                                           const ConceptSpecializationExpr *S) {
  VisitExpr(S);
  VisitTemplateName(S->getNamedConcept());
  for (const TemplateArgument &Arg : S->getTemplateArguments())
    VisitTemplateArgument(Arg);
}

void StmtProfiler::VisitRequiresExpr(const RequiresExpr *S) {
  VisitExpr(S);
  ID.AddInteger(S->getLocalParameters().size());
  for (ParmVarDecl *LocalParam : S->getLocalParameters()) {
    VisitDecl(LocalParam);
    VisitDeclaredRequiresParameter(LocalParam);
  }
  ID.AddInteger(S->getRequirements().size());
  for (concepts::Requirement *Req : S->getRequirements()) {
    if (auto *TypeReq = dyn_cast<concepts::TypeRequirement>(Req)) {
      ID.AddInteger(concepts::Requirement::RK_Type);
      ID.AddBoolean(TypeReq->isSubstitutionFailure());
      if (!TypeReq->isSubstitutionFailure())
        VisitType(TypeReq->getType()->getType());
    } else if (auto *ExprReq = dyn_cast<concepts::ExprRequirement>(Req)) {
      ID.AddInteger(concepts::Requirement::RK_Compound);
      ID.AddBoolean(ExprReq->isExprSubstitutionFailure());
      if (!ExprReq->isExprSubstitutionFailure())
        Visit(ExprReq->getExpr());
      // C++2a [expr.prim.req.compound]p1 Example:
      //    [...] The compound-requirement in C1 requires that x++ is a valid
      //    expression. It is equivalent to the simple-requirement x++; [...]
      // We therefore do not profile isSimple() here.
      ID.AddBoolean(ExprReq->getNoexceptLoc().isValid());
      ID.AddBoolean(ExprReq->getNoexceptCondition() != nullptr);
      if (ExprReq->getNoexceptCondition())
        Visit(ExprReq->getNoexceptCondition());
      const concepts::ExprRequirement::ReturnTypeRequirement &RetReq =
          ExprReq->getReturnTypeRequirement();
      if (RetReq.isEmpty()) {
        ID.AddInteger(0);
      } else if (RetReq.isTypeConstraint()) {
        ID.AddInteger(1);
        Visit(RetReq.getTypeConstraint()->getImmediatelyDeclaredConstraint());
      } else {
        assert(RetReq.isSubstitutionFailure());
        ID.AddInteger(2);
      }
    } else {
      ID.AddInteger(concepts::Requirement::RK_Nested);
      auto *NestedReq = cast<concepts::NestedRequirement>(Req);
      ID.AddBoolean(NestedReq->hasInvalidConstraint());
      if (!NestedReq->hasInvalidConstraint())
        Visit(NestedReq->getConstraintExpr());
    }
  }
}

static Stmt::StmtClass DecodeOperatorCall(const CXXOperatorCallExpr *S,
                                          UnaryOperatorKind &UnaryOp,
                                          BinaryOperatorKind &BinaryOp,
                                          unsigned &NumArgs) {
  switch (S->getOperator()) {
  case OO_None:
  case OO_New:
  case OO_Delete:
  case OO_Array_New:
  case OO_Array_Delete:
  case OO_Arrow:
  case OO_Conditional:
  case NUM_OVERLOADED_OPERATORS:
    llvm_unreachable("Invalid operator call kind");

  case OO_Plus:
    if (NumArgs == 1) {
      UnaryOp = UO_Plus;
      return Stmt::UnaryOperatorClass;
    }

    BinaryOp = BO_Add;
    return Stmt::BinaryOperatorClass;

  case OO_Minus:
    if (NumArgs == 1) {
      UnaryOp = UO_Minus;
      return Stmt::UnaryOperatorClass;
    }

    BinaryOp = BO_Sub;
    return Stmt::BinaryOperatorClass;

  case OO_Star:
    if (NumArgs == 1) {
      UnaryOp = UO_Deref;
      return Stmt::UnaryOperatorClass;
    }

    BinaryOp = BO_Mul;
    return Stmt::BinaryOperatorClass;

  case OO_Slash:
    BinaryOp = BO_Div;
    return Stmt::BinaryOperatorClass;

  case OO_Percent:
    BinaryOp = BO_Rem;
    return Stmt::BinaryOperatorClass;

  case OO_Caret:
    BinaryOp = BO_Xor;
    return Stmt::BinaryOperatorClass;

  case OO_Amp:
    if (NumArgs == 1) {
      UnaryOp = UO_AddrOf;
      return Stmt::UnaryOperatorClass;
    }

    BinaryOp = BO_And;
    return Stmt::BinaryOperatorClass;

  case OO_Pipe:
    BinaryOp = BO_Or;
    return Stmt::BinaryOperatorClass;

  case OO_Tilde:
    UnaryOp = UO_Not;
    return Stmt::UnaryOperatorClass;

  case OO_Exclaim:
    UnaryOp = UO_LNot;
    return Stmt::UnaryOperatorClass;

  case OO_Equal:
    BinaryOp = BO_Assign;
    return Stmt::BinaryOperatorClass;

  case OO_Less:
    BinaryOp = BO_LT;
    return Stmt::BinaryOperatorClass;

  case OO_Greater:
    BinaryOp = BO_GT;
    return Stmt::BinaryOperatorClass;

  case OO_PlusEqual:
    BinaryOp = BO_AddAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_MinusEqual:
    BinaryOp = BO_SubAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_StarEqual:
    BinaryOp = BO_MulAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_SlashEqual:
    BinaryOp = BO_DivAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_PercentEqual:
    BinaryOp = BO_RemAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_CaretEqual:
    BinaryOp = BO_XorAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_AmpEqual:
    BinaryOp = BO_AndAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_PipeEqual:
    BinaryOp = BO_OrAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_LessLess:
    BinaryOp = BO_Shl;
    return Stmt::BinaryOperatorClass;

  case OO_GreaterGreater:
    BinaryOp = BO_Shr;
    return Stmt::BinaryOperatorClass;

  case OO_LessLessEqual:
    BinaryOp = BO_ShlAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_GreaterGreaterEqual:
    BinaryOp = BO_ShrAssign;
    return Stmt::CompoundAssignOperatorClass;

  case OO_EqualEqual:
    BinaryOp = BO_EQ;
    return Stmt::BinaryOperatorClass;

  case OO_ExclaimEqual:
    BinaryOp = BO_NE;
    return Stmt::BinaryOperatorClass;

  case OO_LessEqual:
    BinaryOp = BO_LE;
    return Stmt::BinaryOperatorClass;

  case OO_GreaterEqual:
    BinaryOp = BO_GE;
    return Stmt::BinaryOperatorClass;

  case OO_Spaceship:
    BinaryOp = BO_Cmp;
    return Stmt::BinaryOperatorClass;

  case OO_AmpAmp:
    BinaryOp = BO_LAnd;
    return Stmt::BinaryOperatorClass;

  case OO_PipePipe:
    BinaryOp = BO_LOr;
    return Stmt::BinaryOperatorClass;

  case OO_PlusPlus:
    UnaryOp = NumArgs == 1 ? UO_PreInc : UO_PostInc;
    NumArgs = 1;
    return Stmt::UnaryOperatorClass;

  case OO_MinusMinus:
    UnaryOp = NumArgs == 1 ? UO_PreDec : UO_PostDec;
    NumArgs = 1;
    return Stmt::UnaryOperatorClass;

  case OO_Comma:
    BinaryOp = BO_Comma;
    return Stmt::BinaryOperatorClass;

  case OO_ArrowStar:
    BinaryOp = BO_PtrMemI;
    return Stmt::BinaryOperatorClass;

  case OO_Subscript:
    return Stmt::ArraySubscriptExprClass;

  case OO_Call:
    return Stmt::CallExprClass;

  case OO_Coawait:
    UnaryOp = UO_Coawait;
    return Stmt::UnaryOperatorClass;
  }

  llvm_unreachable("Invalid overloaded operator expression");
}

#if defined(_MSC_VER) && !defined(__clang__)
#if _MSC_VER == 1911
// Work around https://developercommunity.visualstudio.com/content/problem/84002/clang-cl-when-built-with-vc-2017-crashes-cause-vc.html
// MSVC 2017 update 3 miscompiles this function, and a clang built with it
// will crash in stage 2 of a bootstrap build.
#pragma optimize("", off)
#endif
#endif

void StmtProfiler::VisitCXXOperatorCallExpr(const CXXOperatorCallExpr *S) {
  if (S->isTypeDependent() || Textual) {
    // Type-dependent operator calls are profiled like their underlying
    // syntactic operator.
    //
    // An operator call to operator-> is always implicit, so just skip it. The
    // enclosing MemberExpr will profile the actual member access.
    if (S->getOperator() == OO_Arrow)
      return Visit(S->getArg(0));

    UnaryOperatorKind UnaryOp = UO_Extension;
    BinaryOperatorKind BinaryOp = BO_Comma;
    unsigned NumArgs = S->getNumArgs();
    Stmt::StmtClass SC = DecodeOperatorCall(S, UnaryOp, BinaryOp, NumArgs);

    ID.AddInteger(SC);
    for (unsigned I = 0; I != NumArgs; ++I)
      Visit(S->getArg(I));
    // (As VisitStmt does for the syntactic operator.)
    if (!Textual)
      ID.AddInteger(NumArgs);
    if (SC == Stmt::UnaryOperatorClass)
      ID.AddInteger(UnaryOp);
    else if (SC == Stmt::BinaryOperatorClass ||
             SC == Stmt::CompoundAssignOperatorClass)
      ID.AddInteger(BinaryOp);
    else
      assert(SC == Stmt::ArraySubscriptExprClass || SC == Stmt::CallExprClass);

    if (Textual) {
      // The function that the operator calls is the one that the declarations
      // before the expression make it ('a + 1' is a call of 'operator+(A,
      // int)' where that is declared before it, and of 'operator+(A, long)'
      // where only that is): the same text is not the same expression where
      // the call is another. An operand of a type that the predicate declares
      // makes the call one that is not made yet where the specifier is parsed
      // with a function that is a template, and then the operator is no part
      // of what is written.
      //
      // The call of a lambda-expression that is written as the object of the
      // call ('[&] { ... }()') is no such choice: the function is the one of
      // the lambda. It is the same text where the closure type is dependent (a
      // function that is a template, or declared in one) and where it is not,
      // and the call is a call (CallExpr) of the lambda in the first and the
      // operator call in the second: the call has nothing to tell.
      if (S->getOperator() == OO_Call &&
          isa<LambdaExpr>(S->getArg(0)->IgnoreImplicit()))
        return;
      const FunctionDecl *Callee = S->getDirectCallee();
      bool Resolved = Callee && !S->isTypeDependent() &&
                      !mentionsTypeOfPredicateCode(S);
      ID.AddBoolean(Resolved);
      if (Resolved)
        VisitDecl(Callee);
    }
    return;
  }

  VisitCallExpr(S);
  ID.AddInteger(S->getOperator());
}

void StmtProfiler::VisitCXXRewrittenBinaryOperator(
    const CXXRewrittenBinaryOperator *S) {
  // If a rewritten operator were ever to be type-dependent, we should profile
  // it following its syntactic operator.
  assert(!S->isTypeDependent() &&
         "resolved rewritten operator should never be type-dependent");
  ID.AddBoolean(S->isReversed());
  VisitExpr(S->getSemanticForm());
}

#if defined(_MSC_VER) && !defined(__clang__)
#if _MSC_VER == 1911
#pragma optimize("", on)
#endif
#endif

void StmtProfiler::VisitCXXMemberCallExpr(const CXXMemberCallExpr *S) {
  VisitCallExpr(S);
}

void StmtProfiler::VisitCUDAKernelCallExpr(const CUDAKernelCallExpr *S) {
  VisitCallExpr(S);
}

void StmtProfiler::VisitAsTypeExpr(const AsTypeExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCXXNamedCastExpr(const CXXNamedCastExpr *S) {
  VisitExplicitCastExpr(S);
}

void StmtProfiler::VisitCXXStaticCastExpr(const CXXStaticCastExpr *S) {
  VisitCXXNamedCastExpr(S);
}

void StmtProfiler::VisitCXXDynamicCastExpr(const CXXDynamicCastExpr *S) {
  VisitCXXNamedCastExpr(S);
}

void
StmtProfiler::VisitCXXReinterpretCastExpr(const CXXReinterpretCastExpr *S) {
  VisitCXXNamedCastExpr(S);
}

void StmtProfiler::VisitCXXConstCastExpr(const CXXConstCastExpr *S) {
  VisitCXXNamedCastExpr(S);
}

void StmtProfiler::VisitBuiltinBitCastExpr(const BuiltinBitCastExpr *S) {
  VisitExpr(S);
  VisitType(S->getTypeInfoAsWritten()->getType());
}

void StmtProfiler::VisitCXXAddrspaceCastExpr(const CXXAddrspaceCastExpr *S) {
  VisitCXXNamedCastExpr(S);
}

void StmtProfiler::VisitUserDefinedLiteral(const UserDefinedLiteral *S) {
  VisitCallExpr(S);
}

void StmtProfiler::VisitCXXBoolLiteralExpr(const CXXBoolLiteralExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->getValue());
}

void StmtProfiler::VisitCXXNullPtrLiteralExpr(const CXXNullPtrLiteralExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCXXStdInitializerListExpr(
    const CXXStdInitializerListExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCXXTypeidExpr(const CXXTypeidExpr *S) {
  VisitExpr(S);
  if (S->isTypeOperand())
    VisitType(S->getTypeOperandSourceInfo()->getType());
}

void StmtProfiler::VisitCXXUuidofExpr(const CXXUuidofExpr *S) {
  VisitExpr(S);
  if (S->isTypeOperand())
    VisitType(S->getTypeOperandSourceInfo()->getType());
}

void StmtProfiler::VisitMSPropertyRefExpr(const MSPropertyRefExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getPropertyDecl());
}

void StmtProfiler::VisitMSPropertySubscriptExpr(
    const MSPropertySubscriptExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCXXThisExpr(const CXXThisExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->isImplicit());
  ID.AddBoolean(S->isCapturedByCopyInLambdaWithExplicitObjectParameter());
}

void StmtProfiler::VisitCXXThrowExpr(const CXXThrowExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCXXDefaultArgExpr(const CXXDefaultArgExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getParam());
}

void StmtProfiler::VisitCXXDefaultInitExpr(const CXXDefaultInitExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getField());
}

void StmtProfiler::VisitCXXBindTemporaryExpr(const CXXBindTemporaryExpr *S) {
  if (Textual) {
    Visit(S->getSubExpr());
    return;
  }
  VisitExpr(S);
  VisitDecl(
         const_cast<CXXDestructorDecl *>(S->getTemporary()->getDestructor()));
}

void StmtProfiler::VisitWrittenMemberAccess(const Expr *Base,
                                            DeclarationName Name, bool IsArrow,
                                            NestedNameSpecifier Qualifier) {
  HandleStmtClass(Stmt::MemberExprClass);
  Visit(Base);
  VisitName(Name);
  ID.AddBoolean(IsArrow);
  ID.AddBoolean(bool(Qualifier));
  if (Qualifier)
    VisitNestedNameSpecifier(Qualifier);
}

void StmtProfiler::VisitWrittenConstruction(const CXXConstructExpr *S,
                                            QualType Type) {
  bool List = S->isListInitialization();
  HandleStmtClass(Stmt::CXXUnresolvedConstructExprClass);
  if (List)
    HandleStmtClass(Stmt::InitListExprClass);
  for (unsigned I = 0, N = getNumWrittenArgs(S); I != N; ++I)
    Visit(S->getArg(I));
  VisitType(Type);
  ID.AddInteger(List);
}

void StmtProfiler::VisitCXXConstructExpr(const CXXConstructExpr *S) {
  // A construction that is not written (a conversion by a constructor, the copy
  // that initializes an object from another) is its argument; one that is
  // written in braces ('L l{a};') is the list that holds the arguments.
  if (Textual && S->getStmtClass() == Stmt::CXXConstructExprClass) {
    if (S->isListInitialization()) {
      HandleStmtClass(Stmt::InitListExprClass);
      for (unsigned I = 0, N = getNumWrittenArgs(S); I != N; ++I)
        Visit(S->getArg(I));
      return;
    }
    if (getNumWrittenArgs(S) == 1) {
      Visit(S->getArg(0));
      return;
    }
  }
  VisitExpr(S);
  VisitDecl(S->getConstructor());
  ID.AddBoolean(S->isElidable());
  if (tellsWholeCode())
    ID.AddBoolean(S->isListInitialization());
}

void StmtProfiler::VisitCXXInheritedCtorInitExpr(
    const CXXInheritedCtorInitExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getConstructor());
}

void StmtProfiler::VisitCXXFunctionalCastExpr(const CXXFunctionalCastExpr *S) {
  if (Textual) {
    // 'T(a)' and 'T{a}' are the type and the arguments that are written,
    // whether T is a type that depends on a template parameter or not.
    const Expr *Sub = S->getSubExprAsWritten();
    HandleStmtClass(Stmt::CXXUnresolvedConstructExprClass);
    if (S->isListInitialization() && !isa<InitListExpr>(Sub))
      HandleStmtClass(Stmt::InitListExprClass);
    Visit(Sub);
    VisitType(S->getTypeAsWritten());
    ID.AddInteger(S->isListInitialization());
    return;
  }
  VisitExplicitCastExpr(S);
}

void
StmtProfiler::VisitCXXTemporaryObjectExpr(const CXXTemporaryObjectExpr *S) {
  if (Textual) {
    VisitWrittenConstruction(S, S->getTypeSourceInfo()->getType());
    return;
  }
  VisitCXXConstructExpr(S);
}

void
StmtProfiler::VisitLambdaExpr(const LambdaExpr *S) {
  if (Structural) {
    // The same lambda-expression: its captures, its signature, and the code of
    // its body and of what its captures are initialized with.
    CodeRAII Code(*this, S);
    VisitStmtNoChildren(S);
    ID.AddInteger(llvm::to_underlying(S->getCaptureDefault()));
    ID.AddBoolean(S->isMutable());
    ID.AddBoolean(S->hasExplicitParameters());
    ID.AddBoolean(S->hasExplicitResultType());
    const CXXRecordDecl *Lambda = S->getLambdaClass();
    // What the captures are is what the lambda says (the capture default and
    // the captures that are written, with what they are initialized with), not
    // what it is made of when it is complete: an implicit capture is derived
    // from the body, and whether it is recorded depends on where the lambda is
    // parsed (the specifier of a member function template that is declared in
    // its class has none, the one of its out-of-line declaration has the
    // capture of the parameter), not on the text. Taking it into the profile
    // made the same text two predicates.
    for (const auto &Capture : Lambda->captures()) {
      if (Capture.isImplicit())
        continue;
      ID.AddInteger(Capture.getCaptureKind());
      if (Capture.capturesVariable())
        VisitDecl(Capture.getCapturedVar());
    }
    ODRHash Hasher;
    Hasher.setHashLambdaBodies();
    Hasher.setWrittenRange(getWrittenRange());
    for (auto *SubDecl : Lambda->decls()) {
      // The members that the compiler declares (the destructor, the conversion
      // to a pointer to function and its function) are not written, and are
      // declared when they are needed: the lambda of a function that is a
      // template has none of them until it is instantiated, and one that is
      // not has them as soon as it is used.
      if (SubDecl->isImplicit())
        continue;
      FunctionDecl *Call = nullptr;
      if (auto *FTD = dyn_cast<FunctionTemplateDecl>(SubDecl)) {
        Call = FTD->getTemplatedDecl();
        // The template-head: the parameters (a type or a value, deduced or
        // not, with a default argument or not) and its requires-clause, which
        // the signature of the call operator does not tell.
        const TemplateParameterList *Params = FTD->getTemplateParameters();
        Hasher.AddTemplateParameterList(Params);
        if (const Expr *Requires = Params->getRequiresClause())
          Visit(Requires);
        else
          ID.AddInteger(0);
      } else if (auto *FD = dyn_cast<FunctionDecl>(SubDecl))
        Call = FD;
      if (Call) {
        Hasher.AddFunctionDecl(Call, /*SkipBody=*/true);
        // The parameters in the order they are declared in, and the default
        // arguments (the hash of the function leaves them out).
        for (const ParmVarDecl *Parm : Call->parameters())
          VisitDeclaredParameter(Parm);
        // What the hash of a function leaves out and a lambda is told apart
        // by: the specifiers, the exception specification, the ellipsis, the
        // attributes, the requires-clause and the contract assertions of its
        // call operator.
        Hasher.AddFunctionSpecifiers(Call);
        if (const Expr *Requires = Call->getTrailingRequiresClause().ConstraintExpr)
          Visit(Requires);
        ID.AddInteger(Call->contracts().size());
        for (const ContractStmt *CS : Call->contracts())
          Visit(CS);
      }
    }
    ID.AddInteger(Hasher.CalculateHash());
    // The initializers of the captures that are written, and the body (the last
    // of the children).
    auto Init = S->capture_init_begin();
    for (const LambdaCapture &Capture : S->captures()) {
      const Stmt *Child = *Init++;
      if (Capture.isImplicit())
        continue;
      if (Child)
        Visit(Child);
      else
        ID.AddInteger(0);
    }
    Visit(S->getBody());
    return;
  }

  if (!ProfileLambdaExpr) {
    // Do not recursively visit the children of this expression. Profiling the
    // body would result in unnecessary work, and is not safe to do during
    // deserialization.
    VisitStmtNoChildren(S);

    // C++20 [temp.over.link]p5:
    //   Two lambda-expressions are never considered equivalent.
    VisitDecl(S->getLambdaClass());

    return;
  }

  CXXRecordDecl *Lambda = S->getLambdaClass();
  for (const auto &Capture : Lambda->captures()) {
    ID.AddInteger(Capture.getCaptureKind());
    if (Capture.capturesVariable())
      VisitDecl(Capture.getCapturedVar());
  }

  // Profiling the body of the lambda may be dangerous during deserialization.
  // So we'd like only to profile the signature here.
  ODRHash Hasher;
  // FIXME: We can't get the operator call easily by
  // `CXXRecordDecl::getLambdaCallOperator()` if we're in deserialization.
  // So we have to do something raw here.
  for (auto *SubDecl : Lambda->decls()) {
    FunctionDecl *Call = nullptr;
    if (auto *FTD = dyn_cast<FunctionTemplateDecl>(SubDecl))
      Call = FTD->getTemplatedDecl();
    else if (auto *FD = dyn_cast<FunctionDecl>(SubDecl))
      Call = FD;

    if (!Call)
      continue;

    Hasher.AddFunctionDecl(Call, /*SkipBody=*/true);
  }
  ID.AddInteger(Hasher.CalculateHash());
}

void
StmtProfiler::VisitCXXScalarValueInitExpr(const CXXScalarValueInitExpr *S) {
  VisitExpr(S);
  if (tellsWholeCode())
    VisitType(S->getType());
}

void StmtProfiler::VisitCXXDeleteExpr(const CXXDeleteExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->isGlobalDelete());
  ID.AddBoolean(S->isArrayForm());
  VisitDecl(S->getOperatorDelete());
}

void StmtProfiler::VisitCXXNewExpr(const CXXNewExpr *S) {
  VisitExpr(S);
  VisitType(S->getAllocatedType());
  VisitDecl(S->getOperatorNew());
  VisitDecl(S->getOperatorDelete());
  ID.AddBoolean(S->isArray());
  ID.AddInteger(S->getNumPlacementArgs());
  ID.AddBoolean(S->isGlobalNew());
  ID.AddBoolean(S->isParenTypeId());
  ID.AddInteger(llvm::to_underlying(S->getInitializationStyle()));
}

void
StmtProfiler::VisitCXXPseudoDestructorExpr(const CXXPseudoDestructorExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->isArrow());
  VisitNestedNameSpecifier(S->getQualifier());
  ID.AddBoolean(S->getScopeTypeInfo() != nullptr);
  if (S->getScopeTypeInfo())
    VisitType(S->getScopeTypeInfo()->getType());
  ID.AddBoolean(S->getDestroyedTypeInfo() != nullptr);
  if (S->getDestroyedTypeInfo())
    VisitType(S->getDestroyedType());
  else
    VisitIdentifierInfo(S->getDestroyedTypeIdentifier());
}

void StmtProfiler::VisitOverloadExpr(const OverloadExpr *S) {
  VisitExpr(S);
  bool DescribingDependentVarTemplate =
      S->getNumDecls() == 1 && isa<VarTemplateDecl>(*S->decls_begin());
  if (DescribingDependentVarTemplate) {
    VisitDecl(*S->decls_begin());
  } else {
    VisitNestedNameSpecifier(S->getQualifier());
    VisitName(S->getName(), /*TreatAsDecl*/ true);
  }
  ID.AddBoolean(S->hasExplicitTemplateArgs());
  if (S->hasExplicitTemplateArgs())
    VisitTemplateArguments(S->getTemplateArgs(), S->getNumTemplateArgs());
}

void
StmtProfiler::VisitUnresolvedLookupExpr(const UnresolvedLookupExpr *S) {
  VisitOverloadExpr(S);
}

void StmtProfiler::VisitTypeTraitExpr(const TypeTraitExpr *S) {
  VisitExpr(S);
  ID.AddInteger(S->getTrait());
  ID.AddInteger(S->getNumArgs());
  for (unsigned I = 0, N = S->getNumArgs(); I != N; ++I)
    VisitType(S->getArg(I)->getType());
}

void StmtProfiler::VisitArrayTypeTraitExpr(const ArrayTypeTraitExpr *S) {
  VisitExpr(S);
  ID.AddInteger(S->getTrait());
  VisitType(S->getQueriedType());
  if (tellsWholeCode() && S->getDimensionExpression())
    Visit(S->getDimensionExpression());
}

void StmtProfiler::VisitExpressionTraitExpr(const ExpressionTraitExpr *S) {
  VisitExpr(S);
  ID.AddInteger(S->getTrait());
  VisitExpr(S->getQueriedExpression());
}

void StmtProfiler::VisitDependentScopeDeclRefExpr(
    const DependentScopeDeclRefExpr *S) {
  VisitExpr(S);
  VisitName(S->getDeclName());
  VisitNestedNameSpecifier(S->getQualifier());
  ID.AddBoolean(S->hasExplicitTemplateArgs());
  if (S->hasExplicitTemplateArgs())
    VisitTemplateArguments(S->getTemplateArgs(), S->getNumTemplateArgs());
}

void StmtProfiler::VisitExprWithCleanups(const ExprWithCleanups *S) {
  if (Textual) {
    Visit(S->getSubExpr());
    return;
  }
  VisitExpr(S);
}

void StmtProfiler::VisitCXXUnresolvedConstructExpr(
    const CXXUnresolvedConstructExpr *S) {
  VisitExpr(S);
  VisitType(S->getTypeAsWritten());
  ID.AddInteger(S->isListInitialization());
}

void StmtProfiler::VisitDependentTemplateIdExpr(
    const DependentTemplateIdExpr *S) {
  VisitExpr(S);
  VisitTemplateName(S->getTemplateName());
  VisitTemplateArguments(S->template_arguments().data(),
                         S->getNumTemplateArgs());
}

void StmtProfiler::VisitCXXDependentScopeMemberExpr(
    const CXXDependentScopeMemberExpr *S) {
  // The access to a member of an object whose type depends on a template
  // parameter ('(a + b).v' where 'a' is of a class that the predicate declares
  // in a template) is the access that names the member (VisitMemberExpr).
  if (Textual && !S->isImplicitAccess() && !S->hasExplicitTemplateArgs()) {
    VisitWrittenMemberAccess(S->getBase(), S->getMember(), S->isArrow(),
                             S->getQualifier());
    return;
  }
  ID.AddBoolean(S->isImplicitAccess());
  if (!S->isImplicitAccess()) {
    VisitExpr(S);
    ID.AddBoolean(S->isArrow());
  }
  VisitNestedNameSpecifier(S->getQualifier());
  VisitName(S->getMember());
  ID.AddBoolean(S->hasExplicitTemplateArgs());
  if (S->hasExplicitTemplateArgs())
    VisitTemplateArguments(S->getTemplateArgs(), S->getNumTemplateArgs());
}

void StmtProfiler::VisitUnresolvedMemberExpr(const UnresolvedMemberExpr *S) {
  // The access to a member of a class that the predicate declares, where it
  // is made before the overload is chosen, is the access that names the member
  // (VisitMemberExpr).
  if (Textual && !S->isImplicitAccess() && !S->hasExplicitTemplateArgs() &&
      S->getNumDecls() != 0) {
    const auto *Method =
        dyn_cast<CXXMethodDecl>((*S->decls_begin())->getUnderlyingDecl());
    if (Method && !isLambdaClassOrMember(Method) &&
        isDeclaredByPredicateCode(Method)) {
      VisitWrittenMemberAccess(S->getBase(), S->getMemberName(), S->isArrow(),
                               S->getQualifier());
      return;
    }
  }
  ID.AddBoolean(S->isImplicitAccess());
  if (!S->isImplicitAccess()) {
    VisitExpr(S);
    ID.AddBoolean(S->isArrow());
  }
  VisitNestedNameSpecifier(S->getQualifier());
  VisitName(S->getMemberName());
  ID.AddBoolean(S->hasExplicitTemplateArgs());
  if (S->hasExplicitTemplateArgs())
    VisitTemplateArguments(S->getTemplateArgs(), S->getNumTemplateArgs());
}

void StmtProfiler::VisitCXXNoexceptExpr(const CXXNoexceptExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitPackExpansionExpr(const PackExpansionExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitSizeOfPackExpr(const SizeOfPackExpr *S) {
  VisitExpr(S);
  if (S->isPartiallySubstituted()) {
    auto Args = S->getPartialArguments();
    ID.AddInteger(Args.size());
    for (const auto &TA : Args)
      VisitTemplateArgument(TA);
  } else {
    VisitDecl(S->getPack());
    ID.AddInteger(0);
  }
}

void StmtProfiler::VisitPackIndexingExpr(const PackIndexingExpr *E) {
  VisitStmtNoChildren(E);
  Visit(E->getIndexExpr());

  if (E->expandsToEmptyPack() || E->getExpressions().size() != 0) {
    ID.AddInteger(E->getExpressions().size());
    for (const Expr *Sub : E->getExpressions())
      Visit(Sub);
  } else {
    Visit(E->getPackIdExpression());
  }
}

void StmtProfiler::VisitSubstNonTypeTemplateParmPackExpr(
    const SubstNonTypeTemplateParmPackExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getParameterPack());
  VisitTemplateArgument(S->getArgumentPack());
}

void StmtProfiler::VisitSubstNonTypeTemplateParmExpr(
    const SubstNonTypeTemplateParmExpr *E) {
  // Profile exactly as the replacement expression.
  Visit(E->getReplacement());
}

void StmtProfiler::VisitFunctionParmPackExpr(const FunctionParmPackExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getParameterPack());
  ID.AddInteger(S->getNumExpansions());
  for (FunctionParmPackExpr::iterator I = S->begin(), E = S->end(); I != E; ++I)
    VisitDecl(*I);
}

void StmtProfiler::VisitMaterializeTemporaryExpr(
                                           const MaterializeTemporaryExpr *S) {
  if (Textual) {
    Visit(S->getSubExpr());
    return;
  }
  VisitExpr(S);
}

void StmtProfiler::VisitCXXFoldExpr(const CXXFoldExpr *S) {
  VisitStmtNoChildren(S);
  // The callee sub-expression is not part of how the expression is written,
  // so it's not added to the profile.
  //
  // Example:
  // template <typename... T> requires ((sizeof(T) > 0) && ...) void f() {}
  // class A;
  // void operator&&(A, A);
  // template <typename... T> requires ((sizeof(T) > 0) && ...) void f() {}
  //
  // Both definitions have identically written fold expressions, but semantic
  // analysis adds the overloaded operator to the second one.
  if (S->getLHS())
    Visit(S->getLHS());
  else
    ID.AddInteger(0);
  if (S->getRHS())
    Visit(S->getRHS());
  else
    ID.AddInteger(0);
  ID.AddInteger(S->getOperator());
}

void StmtProfiler::VisitCXXParenListInitExpr(const CXXParenListInitExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCoroutineBodyStmt(const CoroutineBodyStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCoreturnStmt(const CoreturnStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitDoReturnStmt(const DoReturnStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCoawaitExpr(const CoawaitExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitDependentCoawaitExpr(const DependentCoawaitExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitCoyieldExpr(const CoyieldExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitContractStmt(const ContractStmt *S) {
  VisitStmt(S);
  ID.AddInteger(static_cast<unsigned>(S->getContractKind()));
  ID.AddBoolean(S->isTerminating());
}

void StmtProfiler::VisitOpaqueValueExpr(const OpaqueValueExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXReflectExpr(const CXXReflectExpr *E) {
  VisitExpr(E);

  if (E->hasDependentSubExpr()) {
    VisitExpr(E->getDependentSubExpr());
  } else {
    VisitReflectionValue(E->getReflection());
  }
}

void StmtProfiler::VisitCXXTokenSequenceExpr(const CXXTokenSequenceExpr *E) {
  VisitExpr(E);
  // The tokens by what they spell. (Not APValue::Profile: it keeps the
  // annotation values of interpolations by address, which differ from one
  // translation unit or module to the next for the same literal. An
  // interpolation's expression is a child, profiled with the others.)
  TokenSequenceData TSD = E->getTokenSequence();
  ID.AddInteger(TSD.size());
  for (const Token &Tok : TSD) {
    ID.AddInteger(Tok.getKind());
    if (Tok.isAnnotation())
      continue;
    if (Tok.isLiteral() && Tok.getLiteralData())
      ID.AddString(StringRef(Tok.getLiteralData(), Tok.getLength()));
    else if (Tok.is(tok::raw_identifier))
      ID.AddString(Tok.getRawIdentifier());
    else if (const IdentifierInfo *II = Tok.getIdentifierInfo())
      ID.AddString(II->getName());
  }
  // The tokens that name a parameter: which token, which parameter.
  ID.AddInteger(E->getParamBindings().size());
  for (const TokenSequenceParamBinding &B : E->getParamBindings()) {
    ID.AddInteger(B.TokenIndex);
    VisitDecl(B.Param);
  }
}

void StmtProfiler::VisitCXXMetafunctionExpr(const CXXMetafunctionExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXBuiltinInjectExpr(const CXXBuiltinInjectExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXBuiltinReportTokensExpr(
    const CXXBuiltinReportTokensExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXTokenInterpolationListExpr(
    const CXXTokenInterpolationListExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXBuiltinIdExpr(const CXXBuiltinIdExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXBuiltinStrLiteralExpr(
    const CXXBuiltinStrLiteralExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXBuiltinTokenizeExpr(
    const CXXBuiltinTokenizeExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXBuiltinStringizeExpr(
    const CXXBuiltinStringizeExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXMacroInvocationExpr(
    const CXXMacroInvocationExpr *E) {
  VisitExpr(E);
  ID.AddBoolean(E->isResolved());
  ID.AddBoolean(E->areArgsUnparsed());
  if (E->isMemberInvocation()) {
    ID.AddBoolean(E->isArrow());
    VisitName(E->getMemberNameInfo().getName());
  }
}

void StmtProfiler::VisitCXXSpliceExpr(const CXXSpliceExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXDependentMemberSpliceExpr(
                                        const CXXDependentMemberSpliceExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitStackLocationExpr(const StackLocationExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitExtractLValueExpr(const ExtractLValueExpr *E) {
  VisitDecl(E->getValueDecl());
}

void StmtProfiler::VisitExplDependentCallExpr(const ExplDependentCallExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXIndeterminateExpansionStmt(
                                       const CXXIndeterminateExpansionStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCXXIterableExpansionStmt(
                                            const CXXIterableExpansionStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCXXDestructurableExpansionStmt(
                                      const CXXDestructurableExpansionStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCXXInitListExpansionStmt(
                                            const CXXInitListExpansionStmt *S) {
  VisitStmt(S);
}

void StmtProfiler::VisitCXXIndeterminateExpansionSelectExpr(
                                 const CXXIndeterminateExpansionSelectExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXIterableExpansionSelectExpr(
                                      const CXXIterableExpansionSelectExpr *E) {
  VisitExpr(E);
  // (The range is not a child: it is the initializer of a variable.)
  if (InCode)
    Visit(E->getRangeVar()->getInit());
}

void StmtProfiler::VisitCXXDestructurableExpansionSelectExpr(
                                const CXXDestructurableExpansionSelectExpr *E) {
  VisitExpr(E);
  if (InCode)
    Visit(E->getDecompositionDecl()->getInit());
}

void StmtProfiler::VisitCXXExpansionInitListSelectExpr(
                                      const CXXExpansionInitListSelectExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitCXXExpansionInitListExpr(
                                            const CXXExpansionInitListExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitSourceLocExpr(const SourceLocExpr *E) {
  VisitExpr(E);
  if (tellsWholeCode())
    ID.AddInteger(llvm::to_underlying(E->getIdentKind()));
}

void StmtProfiler::VisitEmbedExpr(const EmbedExpr *E) { VisitExpr(E); }

void StmtProfiler::VisitRecoveryExpr(const RecoveryExpr *E) { VisitExpr(E); }

void StmtProfiler::VisitObjCStringLiteral(const ObjCStringLiteral *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitObjCBoxedExpr(const ObjCBoxedExpr *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitObjCArrayLiteral(const ObjCArrayLiteral *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitObjCDictionaryLiteral(const ObjCDictionaryLiteral *E) {
  VisitExpr(E);
}

void StmtProfiler::VisitObjCEncodeExpr(const ObjCEncodeExpr *S) {
  VisitExpr(S);
  VisitType(S->getEncodedType());
}

void StmtProfiler::VisitObjCSelectorExpr(const ObjCSelectorExpr *S) {
  VisitExpr(S);
  VisitName(S->getSelector());
}

void StmtProfiler::VisitObjCProtocolExpr(const ObjCProtocolExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getProtocol());
}

void StmtProfiler::VisitObjCIvarRefExpr(const ObjCIvarRefExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getDecl());
  ID.AddBoolean(S->isArrow());
  ID.AddBoolean(S->isFreeIvar());
}

void StmtProfiler::VisitObjCPropertyRefExpr(const ObjCPropertyRefExpr *S) {
  VisitExpr(S);
  if (S->isImplicitProperty()) {
    VisitDecl(S->getImplicitPropertyGetter());
    VisitDecl(S->getImplicitPropertySetter());
  } else {
    VisitDecl(S->getExplicitProperty());
  }
  if (S->isSuperReceiver()) {
    ID.AddBoolean(S->isSuperReceiver());
    VisitType(S->getSuperReceiverType());
  }
}

void StmtProfiler::VisitObjCSubscriptRefExpr(const ObjCSubscriptRefExpr *S) {
  VisitExpr(S);
  VisitDecl(S->getAtIndexMethodDecl());
  VisitDecl(S->setAtIndexMethodDecl());
}

void StmtProfiler::VisitObjCMessageExpr(const ObjCMessageExpr *S) {
  VisitExpr(S);
  VisitName(S->getSelector());
  VisitDecl(S->getMethodDecl());
}

void StmtProfiler::VisitObjCIsaExpr(const ObjCIsaExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->isArrow());
}

void StmtProfiler::VisitObjCBoolLiteralExpr(const ObjCBoolLiteralExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->getValue());
}

void StmtProfiler::VisitObjCIndirectCopyRestoreExpr(
    const ObjCIndirectCopyRestoreExpr *S) {
  VisitExpr(S);
  ID.AddBoolean(S->shouldCopy());
}

void StmtProfiler::VisitObjCBridgedCastExpr(const ObjCBridgedCastExpr *S) {
  VisitExplicitCastExpr(S);
  ID.AddBoolean(S->getBridgeKind());
}

void StmtProfiler::VisitObjCAvailabilityCheckExpr(
    const ObjCAvailabilityCheckExpr *S) {
  VisitExpr(S);
}

void StmtProfiler::VisitTemplateArguments(const TemplateArgumentLoc *Args,
                                          unsigned NumArgs) {
  ID.AddInteger(NumArgs);
  for (unsigned I = 0; I != NumArgs; ++I)
    VisitTemplateArgument(Args[I].getArgument());
}

void StmtProfiler::VisitTemplateArgument(const TemplateArgument &Arg) {
  // Mostly repetitive with TemplateArgument::Profile!
  ID.AddInteger(Arg.getKind());
  switch (Arg.getKind()) {
  case TemplateArgument::Null:
    break;

  case TemplateArgument::Type:
    VisitType(Arg.getAsType());
    break;

  case TemplateArgument::Template:
  case TemplateArgument::TemplateExpansion:
    VisitTemplateName(Arg.getAsTemplateOrTemplatePattern());
    break;

  case TemplateArgument::Declaration:
    VisitType(Arg.getParamTypeForDecl());
    // FIXME: Do we need to recursively decompose template parameter objects?
    VisitDecl(Arg.getAsDecl());
    break;

  case TemplateArgument::NullPtr:
    VisitType(Arg.getNullPtrType());
    break;

  case TemplateArgument::Integral:
    VisitType(Arg.getIntegralType());
    Arg.getAsIntegral().Profile(ID);
    break;

  case TemplateArgument::StructuralValue:
    VisitType(Arg.getStructuralValueType());
    // FIXME: Do we need to recursively decompose this ourselves?
    VisitStructuralValue(Arg.getAsStructuralValue());
    break;

  case TemplateArgument::Expression:
    Visit(Arg.getAsExpr());
    break;

  case TemplateArgument::Pack:
    for (const auto &P : Arg.pack_elements())
      VisitTemplateArgument(P);
    break;
  }
}

void StmtProfiler::VisitMatchTestExpr(const MatchTestExpr *S) {
  CodeRAII Code(*this, S);
  VisitStmt(S);
  Visit(S->getHoldingVar() && S->getHoldingVar()->getInit()
            ? S->getHoldingVar()->getInit()
            : S->getSubject());
  VisitMatchPattern(S->getPattern());
  const MatchGuard &Guard = S->getGuard();
  ID.AddBoolean(Guard.Init);
  if (Guard.Init)
    Visit(Guard.Init);
  VisitDecl(Guard.ConditionVariable);
  ID.AddBoolean(Guard.Condition);
  if (Guard.Condition)
    Visit(Guard.Condition);
  ID.AddBoolean(S->needsCaseInstantiation());
  ID.AddBoolean(S->hasSemanticInstantiations());
  ID.AddBoolean(S->hasSubjectProduct());
  // The candidates of a case condition that was expanded (C++29): the rest of
  // the condition after its `and`, the handler and the increment of a for
  // statement are not children of the statement that holds the condition (the
  // statement keeps an empty compound statement where the handler was written),
  // and two statements that differ in them are not the same statement (for
  // the ODR hash as well: two definitions of a function that differ in the
  // handler of an or-pattern are not the same definition).
  ID.AddInteger(S->getInstantiations().size());
  for (const MatchTestInstantiation &Instantiation : S->getInstantiations()) {
    ID.AddBoolean(Instantiation.Condition);
    if (Instantiation.Condition)
      Visit(Instantiation.Condition);
    ID.AddBoolean(Instantiation.Handler);
    if (Instantiation.Handler)
      Visit(Instantiation.Handler);
    ID.AddBoolean(Instantiation.Increment);
    if (Instantiation.Increment)
      Visit(Instantiation.Increment);
  }
}

void StmtProfiler::VisitCaseConditionExpr(const CaseConditionExpr *S) {
  VisitMatchTestExpr(S);
}

void StmtProfiler::VisitMatchSelectExpr(const MatchSelectExpr *S) {
  CodeRAII Code(*this, S);
  VisitStmt(S);
  ID.AddBoolean(S->getInitStmt());
  if (S->getInitStmt())
    Visit(S->getInitStmt());
  Visit(S->getHoldingVar() && S->getHoldingVar()->getInit()
            ? S->getHoldingVar()->getInit()
            : S->getSubject());
  VisitType(S->getType());
  // (The type of a match that depends on a template parameter does not tell
  // `-> auto` from `-> decltype(auto)`.)
  if (TypeLoc Written = S->getOrigResultType())
    if (const AutoType *Auto = Written.getType()->getContainedAutoType())
      ID.AddBoolean(Auto->isDecltypeAuto());
  ID.AddBoolean(S->isConstexpr());
  ID.AddBoolean(S->isStatement());
  ID.AddInteger(S->getNumPreambleStatements());
  for (const Stmt *Statement : S->getPreamble())
    Visit(Statement);
  ID.AddInteger(S->getNumCases());
  for (const MatchCase &Case : S->getCases()) {
    VisitMatchPattern(Case.Pattern);
    ID.AddBoolean(Case.Guard.Init);
    if (Case.Guard.Init)
      Visit(Case.Guard.Init);
    VisitDecl(Case.Guard.ConditionVariable);
    ID.AddBoolean(Case.Guard.Condition);
    if (Case.Guard.Condition)
      Visit(Case.Guard.Condition);
    ID.AddBoolean(Case.isNonReturning());
    // The likelihood of a case ([[likely]], [[unlikely]]) is not part of its
    // pattern or its handler: it has to be told apart from the case that has
    // none.
    for (const Attr *A : Case.Attributes)
      ID.AddInteger(A->getKind());
    Visit(Case.Handler);
  }
}

namespace {
class OpenACCClauseProfiler
    : public OpenACCClauseVisitor<OpenACCClauseProfiler> {
  StmtProfiler &Profiler;

public:
  OpenACCClauseProfiler(StmtProfiler &P) : Profiler(P) {}

  void VisitOpenACCClauseList(ArrayRef<const OpenACCClause *> Clauses) {
    for (const OpenACCClause *Clause : Clauses) {
      // TODO OpenACC: When we have clauses with expressions, we should
      // profile them too.
      Visit(Clause);
    }
  }

  void VisitClauseWithVarList(const OpenACCClauseWithVarList &Clause) {
    for (auto *E : Clause.getVarList())
      Profiler.VisitStmt(E);
  }

#define VISIT_CLAUSE(CLAUSE_NAME)                                              \
  void Visit##CLAUSE_NAME##Clause(const OpenACC##CLAUSE_NAME##Clause &Clause);

#include "clang/Basic/OpenACCClauses.def"
};

/// Nothing to do here, there are no sub-statements.
void OpenACCClauseProfiler::VisitDefaultClause(
    const OpenACCDefaultClause &Clause) {}

void OpenACCClauseProfiler::VisitIfClause(const OpenACCIfClause &Clause) {
  assert(Clause.hasConditionExpr() &&
         "if clause requires a valid condition expr");
  Profiler.VisitStmt(Clause.getConditionExpr());
}

void OpenACCClauseProfiler::VisitCopyClause(const OpenACCCopyClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitLinkClause(const OpenACCLinkClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitDeviceResidentClause(
    const OpenACCDeviceResidentClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitCopyInClause(
    const OpenACCCopyInClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitCopyOutClause(
    const OpenACCCopyOutClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitCreateClause(
    const OpenACCCreateClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitHostClause(const OpenACCHostClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitDeviceClause(
    const OpenACCDeviceClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitSelfClause(const OpenACCSelfClause &Clause) {
  if (Clause.isConditionExprClause()) {
    if (Clause.hasConditionExpr())
      Profiler.VisitStmt(Clause.getConditionExpr());
  } else {
    for (auto *E : Clause.getVarList())
      Profiler.VisitStmt(E);
  }
}

void OpenACCClauseProfiler::VisitFinalizeClause(
    const OpenACCFinalizeClause &Clause) {}

void OpenACCClauseProfiler::VisitIfPresentClause(
    const OpenACCIfPresentClause &Clause) {}

void OpenACCClauseProfiler::VisitNumGangsClause(
    const OpenACCNumGangsClause &Clause) {
  for (auto *E : Clause.getIntExprs())
    Profiler.VisitStmt(E);
}

void OpenACCClauseProfiler::VisitTileClause(const OpenACCTileClause &Clause) {
  for (auto *E : Clause.getSizeExprs())
    Profiler.VisitStmt(E);
}

void OpenACCClauseProfiler::VisitNumWorkersClause(
    const OpenACCNumWorkersClause &Clause) {
  assert(Clause.hasIntExpr() && "num_workers clause requires a valid int expr");
  Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitCollapseClause(
    const OpenACCCollapseClause &Clause) {
  assert(Clause.getLoopCount() && "collapse clause requires a valid int expr");
  Profiler.VisitStmt(Clause.getLoopCount());
}

void OpenACCClauseProfiler::VisitPrivateClause(
    const OpenACCPrivateClause &Clause) {
  VisitClauseWithVarList(Clause);

  for (auto &Recipe : Clause.getInitRecipes()) {
    Profiler.VisitDecl(Recipe.AllocaDecl);
  }
}

void OpenACCClauseProfiler::VisitFirstPrivateClause(
    const OpenACCFirstPrivateClause &Clause) {
  VisitClauseWithVarList(Clause);

  for (auto &Recipe : Clause.getInitRecipes()) {
    Profiler.VisitDecl(Recipe.AllocaDecl);
    Profiler.VisitDecl(Recipe.InitFromTemporary);
  }
}

void OpenACCClauseProfiler::VisitAttachClause(
    const OpenACCAttachClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitDetachClause(
    const OpenACCDetachClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitDeleteClause(
    const OpenACCDeleteClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitDevicePtrClause(
    const OpenACCDevicePtrClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitNoCreateClause(
    const OpenACCNoCreateClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitPresentClause(
    const OpenACCPresentClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitUseDeviceClause(
    const OpenACCUseDeviceClause &Clause) {
  VisitClauseWithVarList(Clause);
}

void OpenACCClauseProfiler::VisitVectorLengthClause(
    const OpenACCVectorLengthClause &Clause) {
  assert(Clause.hasIntExpr() &&
         "vector_length clause requires a valid int expr");
  Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitAsyncClause(const OpenACCAsyncClause &Clause) {
  if (Clause.hasIntExpr())
    Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitDeviceNumClause(
    const OpenACCDeviceNumClause &Clause) {
  Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitDefaultAsyncClause(
    const OpenACCDefaultAsyncClause &Clause) {
  Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitWorkerClause(
    const OpenACCWorkerClause &Clause) {
  if (Clause.hasIntExpr())
    Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitVectorClause(
    const OpenACCVectorClause &Clause) {
  if (Clause.hasIntExpr())
    Profiler.VisitStmt(Clause.getIntExpr());
}

void OpenACCClauseProfiler::VisitWaitClause(const OpenACCWaitClause &Clause) {
  if (Clause.hasDevNumExpr())
    Profiler.VisitStmt(Clause.getDevNumExpr());
  for (auto *E : Clause.getQueueIdExprs())
    Profiler.VisitStmt(E);
}

/// Nothing to do here, there are no sub-statements.
void OpenACCClauseProfiler::VisitDeviceTypeClause(
    const OpenACCDeviceTypeClause &Clause) {}

void OpenACCClauseProfiler::VisitAutoClause(const OpenACCAutoClause &Clause) {}

void OpenACCClauseProfiler::VisitIndependentClause(
    const OpenACCIndependentClause &Clause) {}

void OpenACCClauseProfiler::VisitSeqClause(const OpenACCSeqClause &Clause) {}
void OpenACCClauseProfiler::VisitNoHostClause(
    const OpenACCNoHostClause &Clause) {}

void OpenACCClauseProfiler::VisitGangClause(const OpenACCGangClause &Clause) {
  for (unsigned I = 0; I < Clause.getNumExprs(); ++I) {
    Profiler.VisitStmt(Clause.getExpr(I).second);
  }
}

void OpenACCClauseProfiler::VisitReductionClause(
    const OpenACCReductionClause &Clause) {
  VisitClauseWithVarList(Clause);

  for (auto &Recipe : Clause.getRecipes()) {
    Profiler.VisitDecl(Recipe.AllocaDecl);

    // TODO: OpenACC: Make sure we remember to update this when we figure out
    // what we're adding for the operation recipe, in the meantime, a static
    // assert will make sure we don't add something.
    static_assert(sizeof(OpenACCReductionRecipe::CombinerRecipe) ==
                  3 * sizeof(int *));
    for (auto &CombinerRecipe : Recipe.CombinerRecipes) {
      if (CombinerRecipe.Op) {
        Profiler.VisitDecl(CombinerRecipe.LHS);
        Profiler.VisitDecl(CombinerRecipe.RHS);
        Profiler.VisitStmt(CombinerRecipe.Op);
      }
    }
  }
}

void OpenACCClauseProfiler::VisitBindClause(const OpenACCBindClause &Clause) {
  assert(false && "not implemented... what can we do about our expr?");
}
} // namespace

void StmtProfiler::VisitOpenACCComputeConstruct(
    const OpenACCComputeConstruct *S) {
  // VisitStmt handles children, so the AssociatedStmt is handled.
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCLoopConstruct(const OpenACCLoopConstruct *S) {
  // VisitStmt handles children, so the Loop is handled.
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCCombinedConstruct(
    const OpenACCCombinedConstruct *S) {
  // VisitStmt handles children, so the Loop is handled.
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCDataConstruct(const OpenACCDataConstruct *S) {
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCEnterDataConstruct(
    const OpenACCEnterDataConstruct *S) {
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCExitDataConstruct(
    const OpenACCExitDataConstruct *S) {
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCHostDataConstruct(
    const OpenACCHostDataConstruct *S) {
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCWaitConstruct(const OpenACCWaitConstruct *S) {
  // VisitStmt covers 'children', so the exprs inside of it are covered.
  VisitStmt(S);

  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCCacheConstruct(const OpenACCCacheConstruct *S) {
  // VisitStmt covers 'children', so the exprs inside of it are covered.
  VisitStmt(S);
}

void StmtProfiler::VisitOpenACCInitConstruct(const OpenACCInitConstruct *S) {
  VisitStmt(S);
  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCShutdownConstruct(
    const OpenACCShutdownConstruct *S) {
  VisitStmt(S);
  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCSetConstruct(const OpenACCSetConstruct *S) {
  VisitStmt(S);
  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCUpdateConstruct(
    const OpenACCUpdateConstruct *S) {
  VisitStmt(S);
  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitOpenACCAtomicConstruct(
    const OpenACCAtomicConstruct *S) {
  VisitStmt(S);
  OpenACCClauseProfiler P{*this};
  P.VisitOpenACCClauseList(S->clauses());
}

void StmtProfiler::VisitHLSLOutArgExpr(const HLSLOutArgExpr *S) {
  VisitStmt(S);
}

void Stmt::Profile(llvm::FoldingSetNodeID &ID, const ASTContext &Context,
                   bool Canonical, bool ProfileLambdaExpr) const {
  StmtProfilerWithPointers Profiler(ID, Context, Canonical, ProfileLambdaExpr);
  Profiler.Visit(this);
}

namespace {
/// Finds the lambda-expressions of a predicate that are written in a type or in
/// a template argument ('decltype([] { return true; }){}()'): what the
/// predicate is made of has their closure types only.
class LambdasInTypes : public RecursiveASTVisitor<LambdasInTypes> {
  using Base = RecursiveASTVisitor<LambdasInTypes>;
  bool InType = false;

public:
  SmallVector<const LambdaExpr *, 2> Lambdas;

  bool TraverseTypeLoc(TypeLoc TL, bool TraverseQualifier = true) {
    llvm::SaveAndRestore Restore(InType, true);
    return Base::TraverseTypeLoc(TL, TraverseQualifier);
  }
  bool TraverseTemplateArgumentLoc(const TemplateArgumentLoc &Arg) {
    llvm::SaveAndRestore Restore(InType, true);
    return Base::TraverseTemplateArgumentLoc(Arg);
  }
  bool TraverseLambdaExpr(LambdaExpr *E) {
    if (InType)
      Lambdas.push_back(E);
    llvm::SaveAndRestore Restore(InType, false);
    return Base::TraverseLambdaExpr(E);
  }
};
} // namespace

bool clang::hasSameContractPredicate(const ASTContext &Context, const Expr *X,
                                      const Expr *Y) {
  if (X == Y)
    return true;
  if (!X || !Y)
    return false;
  llvm::FoldingSetNodeID IDX, IDY;
  for (auto [ID, E] : {std::pair<llvm::FoldingSetNodeID &, const Expr *>(IDX, X),
                       std::pair<llvm::FoldingSetNodeID &, const Expr *>(IDY, Y)}) {
    StmtProfilerWithPointers Profiler(ID, Context, /*Canonical=*/true,
                                      /*ProfileLambdaExpr=*/false,
                                      /*Structural=*/true);
    Profiler.Textual = true;
    Profiler.Written = E->getSourceRange();
    Profiler.Visit(E);
    LambdasInTypes Finder;
    Finder.TraverseStmt(const_cast<Expr *>(E));
    for (const LambdaExpr *Lambda : Finder.Lambdas)
      Profiler.Visit(Lambda);
  }
  return IDX == IDY;
}

void Stmt::ProcessODRHash(llvm::FoldingSetNodeID &ID,
                          class ODRHash &Hash) const {
  StmtProfilerWithoutPointers Profiler(ID, Hash);
  Profiler.Visit(this);
}
