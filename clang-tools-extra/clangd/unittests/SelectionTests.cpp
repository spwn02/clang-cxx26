//===-- SelectionTests.cpp - ----------------------------------------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#include "Annotations.h"
#include "Selection.h"
#include "SourceCode.h"
#include "TestTU.h"
#include "support/TestTracer.h"
#include "clang/AST/ASTConcept.h"
#include "clang/AST/Decl.h"
#include "llvm/Support/Casting.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

namespace clang {
namespace clangd {
namespace {
using ::testing::ElementsAreArray;
using ::testing::UnorderedElementsAreArray;

// Create a selection tree corresponding to a point or pair of points.
// This uses the precisely-defined createRight semantics. The fuzzier
// createEach is tested separately.
SelectionTree makeSelectionTree(const StringRef MarkedCode, ParsedAST &AST) {
  Annotations Test(MarkedCode);
  switch (Test.points().size()) {
  case 1: { // Point selection.
    unsigned Offset = cantFail(positionToOffset(Test.code(), Test.point()));
    return SelectionTree::createRight(AST.getASTContext(), AST.getTokens(),
                                      Offset, Offset);
  }
  case 2: // Range selection.
    return SelectionTree::createRight(
        AST.getASTContext(), AST.getTokens(),
        cantFail(positionToOffset(Test.code(), Test.points()[0])),
        cantFail(positionToOffset(Test.code(), Test.points()[1])));
  default:
    ADD_FAILURE() << "Expected 1-2 points for selection.\n" << MarkedCode;
    return SelectionTree::createRight(AST.getASTContext(), AST.getTokens(), 0u,
                                      0u);
  }
}

Range nodeRange(const SelectionTree::Node *N, ParsedAST &AST) {
  if (!N)
    return Range{};
  const SourceManager &SM = AST.getSourceManager();
  const LangOptions &LangOpts = AST.getLangOpts();
  StringRef Buffer = SM.getBufferData(SM.getMainFileID());
  if (llvm::isa_and_nonnull<TranslationUnitDecl>(N->ASTNode.get<Decl>()))
    return Range{Position{}, offsetToPosition(Buffer, Buffer.size())};
  auto FileRange =
      toHalfOpenFileRange(SM, LangOpts, N->ASTNode.getSourceRange());
  assert(FileRange && "We should be able to get the File Range");
  return Range{
      offsetToPosition(Buffer, SM.getFileOffset(FileRange->getBegin())),
      offsetToPosition(Buffer, SM.getFileOffset(FileRange->getEnd()))};
}

std::string nodeKind(const SelectionTree::Node *N) {
  return N ? N->kind() : "<null>";
}

std::vector<const SelectionTree::Node *> allNodes(const SelectionTree &T) {
  std::vector<const SelectionTree::Node *> Result = {&T.root()};
  for (unsigned I = 0; I < Result.size(); ++I) {
    const SelectionTree::Node *N = Result[I];
    Result.insert(Result.end(), N->Children.begin(), N->Children.end());
  }
  return Result;
}

// Returns true if Common is a descendent of Root.
// Verifies nothing is selected above Common.
bool verifyCommonAncestor(const SelectionTree::Node &Root,
                          const SelectionTree::Node *Common,
                          StringRef MarkedCode) {
  if (&Root == Common)
    return true;
  if (Root.Selected)
    ADD_FAILURE() << "Selected nodes outside common ancestor\n" << MarkedCode;
  bool Seen = false;
  for (const SelectionTree::Node *Child : Root.Children)
    if (verifyCommonAncestor(*Child, Common, MarkedCode)) {
      if (Seen)
        ADD_FAILURE() << "Saw common ancestor twice\n" << MarkedCode;
      Seen = true;
    }
  return Seen;
}

TEST(SelectionTest, CommonAncestor) {
  struct Case {
    // Selection is between ^marks^.
    // common ancestor marked with a [[range]].
    const char *Code;
    const char *CommonAncestorKind;
  };
  Case Cases[] = {
      {
          R"cpp(
            template <typename T>
            int x = T::[[^U]]::ccc();
          )cpp",
          "DependentNameTypeLoc",
      },
      {
          R"cpp(
            struct AAA { struct BBB { static int ccc(); };};
            int x = AAA::[[B^B^B]]::ccc();
          )cpp",
          "RecordTypeLoc",
      },
      {
          R"cpp(
            struct AAA { struct BBB { static int ccc(); };};
            int x = AAA::[[B^BB^]]::ccc();
          )cpp",
          "RecordTypeLoc",
      },
      {
          R"cpp(
            struct AAA { struct BBB { static int ccc(); };};
            int x = [[AAA::BBB::c^c^c]]();
          )cpp",
          "DeclRefExpr",
      },
      {
          R"cpp(
            struct AAA { struct BBB { static int ccc(); };};
            int x = [[AAA::BBB::cc^c(^)]];
          )cpp",
          "CallExpr",
      },

      {
          R"cpp(
            void foo() { [[if (1^11) { return; } else {^ }]] }
          )cpp",
          "IfStmt",
      },
      {
          R"cpp(
            int x(int);
            #define M(foo) x(foo)
            int a = 42;
            int b = M([[^a]]);
          )cpp",
          "DeclRefExpr",
      },
      {
          R"cpp(
            void foo();
            #define CALL_FUNCTION(X) X()
            void bar() { CALL_FUNCTION([[f^o^o]]); }
          )cpp",
          "DeclRefExpr",
      },
      {
          R"cpp(
            void foo();
            #define CALL_FUNCTION(X) X()
            void bar() { [[CALL_FUNC^TION(fo^o)]]; }
          )cpp",
          "CallExpr",
      },
      {
          R"cpp(
            void foo();
            #define CALL_FUNCTION(X) X()
            void bar() { [[C^ALL_FUNC^TION(foo)]]; }
          )cpp",
          "CallExpr",
      },
      {
          R"cpp(
            void foo();
            #^define CALL_FUNCTION(X) X(^)
            void bar() { CALL_FUNCTION(foo); }
          )cpp",
          nullptr,
      },
      {
          R"cpp(
            void foo();
            #define CALL_FUNCTION(X) X()
            void bar() { CALL_FUNCTION(foo^)^; }
          )cpp",
          nullptr,
      },
      {
          R"cpp(
            namespace ns {
            #if 0
            void fo^o() {}
            #endif
            }
          )cpp",
          nullptr,
      },
      {
          R"cpp(
            #define TARGET void foo()
            [[TAR^GET{ return; }]]
          )cpp",
          "FunctionDecl",
      },
      {
          R"cpp(
            struct S { S(const char*); };
            [[S s ^= "foo"]];
          )cpp",
          // The AST says a CXXConstructExpr covers the = sign in C++14.
          // But we consider CXXConstructExpr to only own brackets.
          // (It's not the interesting constructor anyway, just S(&&)).
          "VarDecl",
      },
      {
          R"cpp(
            struct S { S(const char*); };
            [[S ^s = "foo"]];
          )cpp",
          "VarDecl",
      },
      {
          R"cpp(
            [[^void]] (*S)(int) = nullptr;
          )cpp",
          "BuiltinTypeLoc",
      },
      {
          R"cpp(
            [[void (*S)^(int)]] = nullptr;
          )cpp",
          "FunctionProtoTypeLoc",
      },
      {
          R"cpp(
            [[void (^*S)(int)]] = nullptr;
          )cpp",
          "PointerTypeLoc",
      },
      {
          R"cpp(
            [[void (*^S)(int) = nullptr]];
          )cpp",
          "VarDecl",
      },
      {
          R"cpp(
            [[void ^(*S)(int)]] = nullptr;
          )cpp",
          "ParenTypeLoc",
      },
      {
          R"cpp(
            struct S {
              int foo() const;
              int bar() { return [[f^oo]](); }
            };
          )cpp",
          "MemberExpr", // Not implicit CXXThisExpr, or its implicit cast!
      },
      {
          R"cpp(
            auto lambda = [](const char*){ return 0; };
            int x = lambda([["y^"]]);
          )cpp",
          "StringLiteral", // Not DeclRefExpr to operator()!
      },
      {
          R"cpp(
            struct Foo {};
            struct Bar : [[v^ir^tual private Foo]] {};
          )cpp",
          "CXXBaseSpecifier",
      },
      {
          R"cpp(
            struct Foo {};
            struct Bar : private [[Fo^o]] {};
          )cpp",
          "RecordTypeLoc",
      },
      {
          R"cpp(
            struct Foo {};
            struct Bar : [[Fo^o]] {};
          )cpp",
          "RecordTypeLoc",
      },

      // Point selections.
      {"void foo() { [[^foo]](); }", "DeclRefExpr"},
      {"void foo() { [[f^oo]](); }", "DeclRefExpr"},
      {"void foo() { [[fo^o]](); }", "DeclRefExpr"},
      {"void foo() { [[foo^()]]; }", "CallExpr"},
      {"void foo() { [[foo^]] (); }", "DeclRefExpr"},
      {"int bar; void foo() [[{ foo (); }]]^", "CompoundStmt"},
      {"int x = [[42]]^;", "IntegerLiteral"},

      // Ignores whitespace, comments, and semicolons in the selection.
      {"void foo() { [[foo^()]]; /*comment*/^}", "CallExpr"},

      // Tricky case: FunctionTypeLoc in FunctionDecl has a hole in it.
      {"[[^void]] foo();", "BuiltinTypeLoc"},
      {"[[void foo^()]];", "FunctionProtoTypeLoc"},
      {"[[^void foo^()]];", "FunctionDecl"},
      {"[[void ^foo()]];", "FunctionDecl"},
      // Tricky case: with function attributes, the AttributedTypeLoc's range
      // includes the function name, but we want the name to be associated with
      // the CXXMethodDecl.
      {"struct X { [[const int* ^Get() const <:[clang::lifetimebound]:> "
       "{return nullptr;}]]; };",
       "CXXMethodDecl"},
      // When the cursor is on the attribute itself, we should select the
      // AttributedTypeLoc. Note: Due to a bug or deliberate quirk in the AST
      // modeling of AttributedTypeLoc, its range ends at the attribute name
      // token, not including the closing brackets ":>:>".
      {"struct X { const [[int* Foo() const <:<:clang::life^timebound]]:>:> "
       "{return nullptr;}; };",
       "AttributedTypeLoc"},
      // Tricky case: two VarDecls share a specifier.
      {"[[int ^a]], b;", "VarDecl"},
      {"[[int a, ^b]];", "VarDecl"},
      // Tricky case: CXXConstructExpr wants to claim the whole init range.
      {
          R"cpp(
            struct X { X(int); };
            class Y {
              X x;
              Y() : [[^x(4)]] {}
            };
          )cpp",
          "CXXCtorInitializer", // Not the CXXConstructExpr!
      },
      // Tricky case: anonymous struct is a sibling of the VarDecl.
      {"[[st^ruct {int x;}]] y;", "CXXRecordDecl"},
      {"[[struct {int x;} ^y]];", "VarDecl"},
      {"struct {[[int ^x]];} y;", "FieldDecl"},

      // Tricky case: nested ArrayTypeLocs have the same token range.
      {"const int x = 1, y = 2; int array[^[[x]]][10][y];", "DeclRefExpr"},
      {"const int x = 1, y = 2; int array[x][10][^[[y]]];", "DeclRefExpr"},
      {"const int x = 1, y = 2; int array[x][^[[10]]][y];", "IntegerLiteral"},
      {"const int x = 1, y = 2; [[i^nt]] array[x][10][y];", "BuiltinTypeLoc"},
      {"void func(int x) { int v_array[^[[x]]][10]; }", "DeclRefExpr"},

      {"int (*getFunc([[do^uble]]))(int);", "BuiltinTypeLoc"},

      // Member pointers and pack expansion use declarator syntax, but are
      // restricted so they don't need special casing.
      {"class X{}; [[int X::^*]]y[10];", "MemberPointerTypeLoc"},
      {"template<typename ...T> void foo([[T*^...]]x);",
       "PackExpansionTypeLoc"},
      {"template<typename ...T> void foo([[^T]]*...x);",
       "TemplateTypeParmTypeLoc"},

      // FIXME: the AST has no location info for qualifiers.
      {"const [[a^uto]] x = 42;", "AutoTypeLoc"},
      {"co^nst auto x = 42;", nullptr},

      {"^", nullptr},
      {"void foo() { [[foo^^]] (); }", "DeclRefExpr"},

      // FIXME: Ideally we'd get a declstmt or the VarDecl itself here.
      // This doesn't happen now; the RAV doesn't traverse a node containing ;.
      {"int x = 42;^", nullptr},

      // Common ancestor is logically TUDecl, but we never return that.
      {"^int x; int y;^", nullptr},

      // Node types that have caused problems in the past.
      {"template <typename T> void foo() { [[^T]] t; }",
       "TemplateTypeParmTypeLoc"},

      // No crash
      {
          R"cpp(
            template <class T> struct Foo {};
            template <[[template<class> class /*cursor here*/^U]]>
             struct Foo<U<int>*> {};
          )cpp",
          "TemplateTemplateParmDecl"},

      // Foreach has a weird AST, ensure we can select parts of the range init.
      // This used to fail, because the DeclStmt for C claimed the whole range.
      {
          R"cpp(
            struct Str {
              const char *begin();
              const char *end();
            };
            Str makeStr(const char*);
            void loop() {
              for (const char C : [[mak^eStr("foo"^)]])
                ;
            }
          )cpp",
          "CallExpr"},

      // User-defined literals are tricky: is 12_i one token or two?
      // For now we treat it as one, and the UserDefinedLiteral as a leaf.
      {
          R"cpp(
            struct Foo{};
            Foo operator""_ud(unsigned long long);
            Foo x = [[^12_ud]];
          )cpp",
          "UserDefinedLiteral"},

      {
          R"cpp(
        int a;
        decltype([[^a]] + a) b;
        )cpp",
          "DeclRefExpr"},
      {"[[decltype^(1)]] b;", "DecltypeTypeLoc"}, // Not the VarDecl.
      // decltype(auto) is an AutoTypeLoc!
      {"[[de^cltype(a^uto)]] a = 1;", "AutoTypeLoc"},

      // Objective-C nullability attributes.
      {
          R"cpp(
            @interface I{}
            @property(nullable) [[^I]] *x;
            @end
          )cpp",
          "ObjCInterfaceTypeLoc"},
      {
          R"cpp(
            @interface I{}
            - (void)doSomething:(nonnull [[i^d]])argument;
            @end
          )cpp",
          "TypedefTypeLoc"},

      // Objective-C OpaqueValueExpr/PseudoObjectExpr has weird ASTs.
      // Need to traverse the contents of the OpaqueValueExpr to the POE,
      // and ensure we traverse only the syntactic form of the PseudoObjectExpr.
      {
          R"cpp(
            @interface I{}
            @property(retain) I*x;
            @property(retain) I*y;
            @end
            void test(I *f) { [[^f]].x.y = 0; }
          )cpp",
          "DeclRefExpr"},
      {
          R"cpp(
            @interface I{}
            @property(retain) I*x;
            @property(retain) I*y;
            @end
            void test(I *f) { [[f.^x]].y = 0; }
          )cpp",
          "ObjCPropertyRefExpr"},
      // Examples with implicit properties.
      {
          R"cpp(
            @interface I{}
            -(int)foo;
            @end
            int test(I *f) { return 42 + [[^f]].foo; }
          )cpp",
          "DeclRefExpr"},
      {
          R"cpp(
            @interface I{}
            -(int)foo;
            @end
            int test(I *f) { return 42 + [[f.^foo]]; }
          )cpp",
          "ObjCPropertyRefExpr"},
      {"struct foo { [[int has^h<:32:>]]; };", "FieldDecl"},
      {"struct foo { [[op^erator int()]]; };", "CXXConversionDecl"},
      {"struct foo { [[^~foo()]]; };", "CXXDestructorDecl"},
      {"struct foo { [[~^foo()]]; };", "CXXDestructorDecl"},
      {"template <class T> struct foo { ~foo<[[^T]]>(){} };",
       "TemplateTypeParmTypeLoc"},
      {"struct foo {}; void bar(foo *f) { [[f->~^foo]](); }", "MemberExpr"},
      {"struct foo { [[fo^o(){}]] };", "CXXConstructorDecl"},

      {R"cpp(
        struct S1 { void f(); };
        struct S2 { S1 * operator->(); };
        void test(S2 s2) {
          s2[[-^>]]f();
        }
      )cpp",
       "DeclRefExpr"}, // DeclRefExpr to the "operator->" method.

      // Template template argument.
      {R"cpp(
        template <typename> class Vector {};
        template <template <typename> class Container> class A {};
        A<[[V^ector]]> a;
      )cpp",
       "TemplateArgumentLoc"},

      // Attributes
      {R"cpp(
        void f(int * __attribute__(([[no^nnull]])) );
      )cpp",
       "NonNullAttr"},

      {R"cpp(
        // Digraph syntax for attributes to avoid accidental annotations.
        class <:[gsl::Owner([[in^t]])]:> X{};
      )cpp",
       "BuiltinTypeLoc"},

      // This case used to crash - AST has a null Attr
      {R"cpp(
        @interface I
        [[@property(retain, nonnull) <:[My^Object2]:> *x]]; // error-ok
        @end
      )cpp",
       "ObjCPropertyDecl"},

      {R"cpp(
        typedef int Foo;
        enum Bar : [[Fo^o]] {};
      )cpp",
       "TypedefTypeLoc"},
      {R"cpp(
        typedef int Foo;
        enum Bar : [[Fo^o]];
      )cpp",
       "TypedefTypeLoc"},

      // lambda captured var-decl
      {R"cpp(
        void test(int bar) {
          auto l = [^[[foo = bar]]] { };
        })cpp",
       "VarDecl"},
      {R"cpp(
        /*error-ok*/
        void func() [[{^]])cpp",
       "CompoundStmt"},
      {R"cpp(
        void func() { [[__^func__]]; }
        )cpp",
       "PredefinedExpr"},

      // using enum
      {R"cpp(
        namespace ns { enum class A {}; };
        using enum ns::[[^A]];
        )cpp",
       "EnumTypeLoc"},
      {R"cpp(
        namespace ns { enum class A {}; using B = A; };
        using enum ns::[[^B]];
        )cpp",
       "TypedefTypeLoc"},
      {R"cpp(
        namespace ns { enum class A {}; };
        using enum [[^ns::]]A;
        )cpp",
       "NestedNameSpecifierLoc"},
      {R"cpp(
        namespace ns { enum class A {}; };
        [[using ^enum ns::A]];
        )cpp",
       "UsingEnumDecl"},
      {R"cpp(
        namespace ns { enum class A {}; };
        [[^using enum ns::A]];
        )cpp",
       "UsingEnumDecl"},

      // concepts
      {R"cpp(
        template <class> concept C = true;
        auto x = [[^C<int>]];
      )cpp",
       "ConceptReference"},
      {R"cpp(
        template <class> concept C = true;
        [[^C]] auto x = 0;
      )cpp",
       "ConceptReference"},
      {R"cpp(
        template <class> concept C = true;
        void foo([[^C]] auto x) {}
      )cpp",
       "ConceptReference"},
      {R"cpp(
        template <class> concept C = true;
        template <[[^C]] x> int i = 0;
      )cpp",
       "ConceptReference"},
      {R"cpp(
        namespace ns { template <class> concept C = true; }
        auto x = [[ns::^C<int>]];
      )cpp",
       "ConceptReference"},
      {R"cpp(
        template <typename T, typename K>
        concept D = true;
        template <typename T> void g(D<[[^T]]> auto abc) {}
      )cpp",
       "TemplateTypeParmTypeLoc"},
  };

  for (const Case &C : Cases) {
    trace::TestTracer Tracer;
    Annotations Test(C.Code);

    TestTU TU;
    TU.Code = std::string(Test.code());

    TU.ExtraArgs.push_back("-xobjective-c++");
    TU.ExtraArgs.push_back("-std=c++20");

    auto AST = TU.build();
    auto T = makeSelectionTree(C.Code, AST);
    EXPECT_EQ("TranslationUnitDecl", nodeKind(&T.root())) << C.Code;

    if (Test.ranges().empty()) {
      // If no [[range]] is marked in the example, there should be no selection.
      EXPECT_FALSE(T.commonAncestor()) << C.Code << "\n" << T;
      EXPECT_THAT(Tracer.takeMetric("selection_recovery", "C++"),
                  testing::IsEmpty());
    } else {
      // If there is an expected selection, common ancestor should exist
      // with the appropriate node type.
      EXPECT_EQ(C.CommonAncestorKind, nodeKind(T.commonAncestor()))
          << C.Code << "\n"
          << T;
      // Convert the reported common ancestor to a range and verify it.
      EXPECT_EQ(nodeRange(T.commonAncestor(), AST), Test.range())
          << C.Code << "\n"
          << T;

      // Check that common ancestor is reachable on exactly one path from root,
      // and no nodes outside it are selected.
      EXPECT_TRUE(verifyCommonAncestor(T.root(), T.commonAncestor(), C.Code))
          << C.Code;
      EXPECT_THAT(Tracer.takeMetric("selection_recovery", "C++"),
                  ElementsAreArray({0}));
    }
  }
}

TEST(SelectionTest, DeclMacroRawArgumentSelectsDeclaration) {
  const char *MarkedCode = R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &)
      -> token_sequence;
  friend consteval bool operator==(const token_sequence &,
                                   const token_sequence &);
};
} // namespace std::meta
using std::meta::token_sequence;
__macro declare_it(token_sequence name) { return @@{ int \(name) = 1; }; }
declare_it!(z^z);
int use_zz() { return zz; }
  )cpp";
  Annotations Code(MarkedCode);
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  SelectionTree ST = makeSelectionTree(MarkedCode, AST);
  bool SelectsDeclaredZZ = llvm::any_of(
      allNodes(ST), [](const SelectionTree::Node *N) {
    const auto *VD = N->ASTNode.get<VarDecl>();
    return VD && VD->getName() == "zz" && N->Selected;
  });
  EXPECT_TRUE(SelectsDeclaredZZ);
}

// The name of a declaration that a macro makes in a function body, and of one
// that a macro makes through another macro, is the argument token.
TEST(SelectionTest, DeclMacroRawArgumentInBodyAndNested) {
  const llvm::StringRef Prelude = R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
};
} // namespace std::meta
using std::meta::token_sequence;
__macro fin(token_sequence m) { return @@{ struct \(m) final { int v; }; }; }
__macro cls(token_sequence m) { return @@{ struct \(m) { int v; }; }; }
__macro var(token_sequence m) { return @@{ int \(m) = 5; }; }
__macro enu(token_sequence m) { return @@{ enum \(m) { aa }; }; }
__macro fld(token_sequence m) { return @@{ struct Q { int \(m); }; }; }
__macro init(token_sequence m, token_sequence e) { return @@{ int \(m) = \(e); }; }
__macro typed(token_sequence m, int x) { return @@{ int \(m) = \(x); }; }
__macro type(token_sequence m, token_sequence t) { return @@{ \(t) \(m) = 5; }; }
__macro one(token_sequence m) { return @@{ enum { \(m) }; }; }
__macro bind(token_sequence m) { return @@{ int a[2]{}; auto [\(m), y] = a; }; }
__macro ifs(token_sequence m) { return @@{ if (true) { int \(m) = 1; } }; }
__macro par(token_sequence m) { return @@{ int g(int \(m)); }; }
__macro body(token_sequence b) { return b; }
__macro wrap(token_sequence m) { return @@{ fin!(\(m)); }; }
__macro wrap2(token_sequence m) { return @@{ wrap!(\(m)); }; }
)cpp";
  struct Case {
    const char *Code;
    const char *Kind;
  };
  for (const Case &C : {
           Case{"void f() { fin!(^Name); Name n; }", "CXXRecordDecl"},
           Case{"void f() { cls!(^Name); Name n; }", "CXXRecordDecl"},
           Case{"int f() { var!(^Name); return Name; }", "VarDecl"},
           Case{"void f() { enu!(^Name); Name n; }", "EnumDecl"},
           Case{"void f() { fld!(^Name); Q q; }", "FieldDecl"},
           Case{"void f() { f^in!(Name); Name n; }", "CXXMacroInvocationExpr"},
           Case{"int f() { init!(^Name, 3); return Name; }", "VarDecl"},
           Case{"int f() { init!(Name, ^3); return Name; }", "IntegerLiteral"},
           Case{"int f(int p) { init!(n, ^p); return n; }", "DeclRefExpr"},
           Case{"int f() { typed!(^Name, 3); return Name; }", "VarDecl"},
           Case{"int f() { type!(^Name, long); return Name; }", "VarDecl"},
           Case{"int f() { one!(^Name); return Name; }", "EnumConstantDecl"},
           Case{"int f() { bind!(^Name); return Name; }", "BindingDecl"},
           Case{"void f() { ifs!(^Name); }", "VarDecl"},
           Case{"void f() { par!(^Name); }", "ParmVarDecl"},
           Case{"int f() { body!(int ^Name = 1;); return Name; }", "VarDecl"},
           Case{"void f(int p) { body!({ ^p += 1; }); }", "DeclRefExpr"},
           Case{"void f(int p) { body!({ p += 1; }^); }",
                "CXXMacroInvocationExpr"},
           Case{"wrap!(^Name); Name n;", "CXXRecordDecl"},
           Case{"wrap2!(^Name); Name n;", "CXXRecordDecl"},
           Case{"namespace n { wrap!(^Name); }", "CXXRecordDecl"},
           Case{"void f() { wrap!(^Name); Name n; }", "CXXRecordDecl"},
       }) {
    std::string Marked = (Prelude + C.Code).str();
    TestTU TU =
        TestTU::withCode(withReflectionOperator(Annotations(Marked).code()));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    auto T = makeSelectionTree(Marked, AST);
    ASSERT_NE(T.commonAncestor(), nullptr) << C.Code << "\n" << T;
    const SelectionTree::Node *Common = T.commonAncestor();
    if (Common->ASTNode.get<UnresolvedLookupExpr>())
      Common = Common->Parent;
    EXPECT_EQ(C.Kind, nodeKind(Common)) << C.Code << "\n" << T;
  }
}

// A class with an attribute, such as 'final', is visited wherever the cursor
// is. When the cursor is on no token (in a comment or on an empty line), the
// name of such a class, a raw macro argument, was tested against an empty
// selection.
TEST(SelectionTest, DeclMacroRawArgumentNothingSelected) {
  TestTU TU;
  TU.Code = R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
};
} // namespace std::meta
using std::meta::token_sequence;

__macro make(token_sequence name) {
  return ^^{
    struct \(name) final {
      struct alignas(8) Inner final {};
    };
  };
}

// A comment.
make!(Status);

/* another
   comment */
namespace n {
  make!(Other);  // NOLINT

}
Status s;
)cpp";
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  EXPECT_THAT(AST.getDiagnostics(), testing::IsEmpty());
  // Every position, on tokens and between them.
  for (unsigned Offset = 0; Offset <= TU.Code.size(); ++Offset) {
    SelectionTree::createEach(AST.getASTContext(), AST.getTokens(), Offset,
                              Offset, [&](SelectionTree T) { return false; });
    SelectionTree::createRight(AST.getASTContext(), AST.getTokens(), Offset,
                               Offset);
  }
  unsigned Comment = TU.Code.find("A comment");
  SelectionTree T = SelectionTree::createRight(
      AST.getASTContext(), AST.getTokens(), Comment, Comment + 1);
  EXPECT_EQ(T.commonAncestor(), nullptr);
  unsigned Name = TU.Code.find("Status");
  T = SelectionTree::createRight(AST.getASTContext(), AST.getTokens(), Name,
                                 Name);
  ASSERT_NE(T.commonAncestor(), nullptr);
  EXPECT_EQ(T.commonAncestor()->kind(), "CXXRecordDecl");
}

// The marker of a declaration macro invocation claims only the tokens of the
// invocation itself, the callee through '(' and ')': the user's token that
// names a declaration the macro makes is claimed by that declaration (#570).
// A constructor the macro declares at the same token gives way to its class,
// and a forward declaration at the same token to the definition.
TEST(SelectionTest, DeclMacroRawArgumentClassNotMarker) {
  const char *Prefix = R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &)
      -> token_sequence;
};
} // namespace std::meta
using std::meta::token_sequence;
__macro mk_struct(token_sequence name) {
  return @@{ struct \(name) { \(name)() = default; int x; }; };
}
__macro mk_ctor(token_sequence name) {
  return @@{ struct \(name) { constexpr \(name)() = default; int x; }; };
}
__macro mk_fwd(token_sequence name) {
  return @@{ struct \(name); struct \(name) { int x; }; };
}
__macro mk_ns_fwd(token_sequence name) {
  return @@{ namespace holder { struct \(name); struct \(name) { int x; }; } };
}
__macro mk_second(token_sequence unused, token_sequence name) {
  return @@{ struct \(name); };
}
)cpp";
  auto IsMarker = [](const SelectionTree::Node *N) {
    return N->ASTNode.get<ConstevalBlockDecl>() ||
           N->ASTNode.get<CXXMacroInvocationExpr>();
  };
  for (llvm::StringRef Call : {"mk_struct!(a^a);", "mk_ctor!(a^a);",
                               "mk_fwd!(a^a);", "mk_ns_fwd!(a^a);"}) {
    std::string MarkedCode = std::string(Prefix) + Call.str();
    Annotations Code(MarkedCode);
    TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    SelectionTree ST = makeSelectionTree(MarkedCode, AST);
    const SelectionTree::Node *Common = ST.commonAncestor();
    const auto *RD = Common ? Common->ASTNode.get<CXXRecordDecl>() : nullptr;
    if (!RD) {
      ADD_FAILURE() << "no class selected: " << Call << "\n" << ST;
      continue;
    }
    EXPECT_EQ(RD->getName(), "aa") << Call;
    EXPECT_TRUE(RD->isThisDeclarationADefinition()) << Call;
    EXPECT_FALSE(llvm::any_of(allNodes(ST),
                              [&](const SelectionTree::Node *N) {
                                return N->Selected && IsMarker(N);
                              }))
        << Call << "\n"
        << ST;
  }
  // The tokens of the invocation itself still select the marker.
  for (llvm::StringRef Call : {"mk_str^uct!(aa);", "mk_struct^!(aa);",
                               "mk_struct!^(aa);", "mk_struct!(aa^);"}) {
    std::string MarkedCode = std::string(Prefix) + Call.str();
    Annotations Code(MarkedCode);
    TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    // A point prefers the token on its right: '!', '(' and ')'.
    SelectionTree At = makeSelectionTree(MarkedCode, AST);
    const SelectionTree::Node *Common = At.commonAncestor();
    ASSERT_NE(Common, nullptr) << Call << "\n" << At;
    bool UnderMarker = false;
    for (const SelectionTree::Node *N = Common; N; N = N->Parent)
      UnderMarker |= IsMarker(N);
    EXPECT_TRUE(UnderMarker) << Call << "\n" << At;
  }
  // An argument token that names nothing the macro makes selects nothing:
  // the forward declaration, whose range runs from a token the macro made to
  // the user's name, claims only its name, and the namespace or class around
  // the invocation does not take the token either.
  for (llvm::StringRef Call : {
           "mk_second!(un^used, aa);",
           "namespace n { mk_second!(un^used, aa); }",
           "struct S { mk_second!(un^used, aa); };",
       }) {
    std::string MarkedCode = std::string(Prefix) + Call.str();
    Annotations Code(MarkedCode);
    TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    SelectionTree ST = makeSelectionTree(MarkedCode, AST);
    EXPECT_FALSE(llvm::any_of(
        allNodes(ST), [](const SelectionTree::Node *N) { return N->Selected; }))
        << Call << "\n"
        << ST;
  }
}

TEST(SelectionTest, DeclMacroRawArgumentEdgeCases) {
  const char *Prefix = R"cpp(
namespace std::meta {
/*error-ok*/
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &)
      -> token_sequence;
};
} // namespace std::meta
using std::meta::token_sequence;
__macro declare_it(token_sequence name) { return @@{ int \(name) = 1; }; }
__macro nested(token_sequence name) { return name; }
)cpp";
  for (llvm::StringRef Call : {
           "^declare_it!(zz);",       // macro name
           "declare_it^!(zz);",       // !
           "declare_it!^(zz);",       // (
           "declare_it!(a^ b);",      // several raw tokens
           "declare_it!(^);",          // empty raw argument
           "declare_it!(nested^!(zz));", // nested macro invocation
       }) {
    std::string MarkedCode = std::string(Prefix) + Call.str();
    Annotations Code(MarkedCode);
    TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    SelectionTree ST = makeSelectionTree(MarkedCode, AST);
    EXPECT_NE(&ST.root(), nullptr) << Call;
  }
}

// Exercise SelectionTree at every token boundary of injected-code macro
// invocations. Punctuation does not necessarily select an AST node, but any
// resulting selection must form one valid ancestor path; in particular, the
// macro's body-expansion locations must not select unrelated sibling nodes.
TEST(SelectionTest, InjectedMacroInvocationTokenPositions) {
  llvm::StringRef Prelude = R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &)
      -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &)
      -> token_sequence;
};
} // namespace std::meta
using std::meta::token_sequence;
int g;
)cpp";
  struct Case {
    llvm::StringRef Name;
    llvm::StringRef Before;
    llvm::StringRef Invocation;
    llvm::StringRef MacroName;
    llvm::StringRef After;
  };
  const Case Cases[] = {
      {"expression typed", R"cpp(
__macro add(int x) { return @@{ (\(x) + 1) }; }
int f() { return )cpp",
       "add!(1 + 2);", "add", " }"},
      {"expression raw", R"cpp(
__macro identity(token_sequence x) { return x; }
int f() { return )cpp",
       "identity!(1 + 2);", "identity", " }"},
      {"statement typed", R"cpp(
__macro update(bool x) { return @@{ if (\(x)) ++g; }; }
void f() { )cpp",
       "update!(true);", "update", " }"},
      {"statement raw", R"cpp(
__macro statements(token_sequence body) { return body; }
void f() { int value = 0; )cpp",
       "statements!({ value += 1; value += 2; });", "statements", " }"},
      {"declaration typed", R"cpp(
__macro declare(int x) { return @@{ int generated = \(x); }; }
void f() { )cpp",
       "declare!(1 + 2);", "declare", " }"},
      {"declaration raw", R"cpp(
__macro declare(token_sequence name) { return @@{ int \(name) = 1; }; }
int f() { )cpp",
       "declare!(generated);", "declare", " return generated; }"},
      {"mem-initializer typed", R"cpp(
__macro initialize(int x) { return @@{ value(\(x)) }; }
struct S { int value; S() : )cpp",
       "initialize!(1 + 2)", "initialize", " {} };"},
      {"mem-initializer raw", R"cpp(
__macro initialize(token_sequence init) { return init; }
struct S { int value; S() : )cpp",
       "initialize!(value(1 + 2))", "initialize", " {} };"},
      {"nested", R"cpp(
__macro inner(int x) { return @@{ (\(x) + 1) }; }
__macro outer(int x) { return @@{ inner!(\(x)) }; }
int f() { return )cpp",
       "outer!(1 + 2);", "outer", " }"},
      {"template instantiated later", R"cpp(
__macro add(token_sequence x) { return @@{ (\(x) + 1) }; }
template <class T> int f(T value) { return )cpp",
       "add!(value + 2);", "add", " }\nint use() { return f(1); }"},
      {"explicit-object member", R"cpp(
struct S {
  int value;
  __macro get(this S const &self, int n) {
    return @@{ (\(self).value + \(n)) };
  }
};
int f(S object) { return )cpp",
       "object.get!(1 + 2);", "get", " }"},
  };

  auto IsIdent = [](char C) {
    return (C >= 'a' && C <= 'z') || (C >= 'A' && C <= 'Z') ||
           (C >= '0' && C <= '9') || C == '_';
  };
  for (const Case &C : Cases) {
    std::string Source =
        Prelude.str() + C.Before.str() + C.Invocation.str() + C.After.str();
    TestTU TU = TestTU::withCode(withReflectionOperator(Source));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();

    // Probe the macro-name-through-terminator token starts, including nested
    // argument tokens, then one byte immediately after the invocation.
    size_t Begin = C.Invocation.find(C.MacroName);
    ASSERT_NE(Begin, std::string::npos) << C.Name;
    size_t Open = C.Invocation.find('(', C.Invocation.find('!', Begin));
    ASSERT_NE(Open, std::string::npos) << C.Name;
    size_t End = Open + 1;
    unsigned ParenDepth = 1;
    for (; End < C.Invocation.size() && ParenDepth; ++End) {
      if (C.Invocation[End] == '(')
        ++ParenDepth;
      else if (C.Invocation[End] == ')')
        --ParenDepth;
    }
    ASSERT_EQ(ParenDepth, 0u) << C.Name;
    // Include a terminator where the surrounding syntax spells one. A
    // mem-initializer invocation is followed by the constructor body instead.
    if (End < C.Invocation.size() && C.Invocation[End] == ';')
      ++End;
    std::vector<size_t> Positions;
    for (size_t I = Begin; I < End;) {
      if (C.Invocation[I] == ' ' || C.Invocation[I] == '\t' ||
          C.Invocation[I] == '\n' || C.Invocation[I] == '\r') {
        ++I;
        continue;
      }
      Positions.push_back(I);
      if (IsIdent(C.Invocation[I])) {
        do {
          ++I;
        } while (I < End && IsIdent(C.Invocation[I]));
      } else {
        ++I;
      }
    }
    Positions.push_back(C.Invocation.size()); // Immediately after invocation.

    const size_t InvocationOffset = Prelude.size() + C.Before.size();
    for (size_t Position : Positions) {
      SelectionTree ST = SelectionTree::createRight(
          AST.getASTContext(), AST.getTokens(), InvocationOffset + Position,
          InvocationOffset + Position);
      ASSERT_EQ("TranslationUnitDecl", nodeKind(&ST.root())) << C.Name;
      if (const SelectionTree::Node *Common = ST.commonAncestor()) {
        EXPECT_TRUE(verifyCommonAncestor(ST.root(), Common, C.Invocation))
            << C.Name << " at invocation offset " << Position << "\n"
            << ST;
      } else {
        EXPECT_FALSE(llvm::any_of(allNodes(ST),
                                  [](const auto *N) { return N->Selected; }))
            << C.Name << " at invocation offset " << Position << "\n"
            << ST;
      }
    }
  }
}

// The raw-macro-argument rule must not change how ordinary preprocessor macros
// are selected: a declaration whose name is a file-located token between macro
// locations (the shape the rule looks for) is selected exactly as before.
TEST(SelectionTest, PreprocessorMacroDeclarationIsUnaffectedByRawArgumentRule) {
  struct Case {
    const char *Code;
    const char *Kind;
  };
  for (const Case &C : {
           Case{"#define INT int\n#define ONE 1\nINT ^x = ONE;", "VarDecl"},
           Case{"#define DECL(T, N) T N = 1;\nDECL(int, v^v)", "VarDecl"},
           Case{"#define STRUCT struct\nSTRUCT ^Foo {};", "CXXRecordDecl"},
           Case{"#define STRUCT struct\nSTRUCT ^Foo;", "CXXRecordDecl"},
           Case{"#define INT int\nstruct S { INT ^f; };", "FieldDecl"},
           Case{"#define NS namespace\nNS ^n {}", "NamespaceDecl"},
           Case{"#define DECL(N) struct N {};\nDECL(F^oo)", "CXXRecordDecl"},
           Case{"#define TEMPLATE template <class T>\nTEMPLATE struct ^X {};",
                "CXXRecordDecl"},
           Case{"#define TEMPLATE template <class T>\nTEMPLATE void ^f();",
                "FunctionDecl"},
       }) {
    auto AST = TestTU::withCode(Annotations(C.Code).code()).build();
    auto T = makeSelectionTree(C.Code, AST);
    ASSERT_NE(T.commonAncestor(), nullptr) << C.Code;
    EXPECT_EQ(C.Kind, nodeKind(T.commonAncestor())) << C.Code << "\n" << T;
  }
  // A range selection over declarations a preprocessor macro begins has the
  // common ancestor that the same code without the macro has.
  struct RangeCase {
    const char *WithMacro;
    const char *Plain;
  };
  for (const RangeCase &C : {
           RangeCase{"#define INT int\n^INT a; int^ b;", "^int a; int^ b;"},
           RangeCase{"#define STRUCT struct\n^STRUCT X; STRUCT^ X;",
                     "^struct X; struct^ X;"},
           RangeCase{"#define STRUCT struct\n^STRUCT X; STRUCT X;^",
                     "^struct X; struct X;^"},
       }) {
    auto MacroAST = TestTU::withCode(Annotations(C.WithMacro).code()).build();
    auto MacroTree = makeSelectionTree(C.WithMacro, MacroAST);
    auto PlainAST = TestTU::withCode(Annotations(C.Plain).code()).build();
    auto PlainTree = makeSelectionTree(C.Plain, PlainAST);
    EXPECT_EQ(nodeKind(PlainTree.commonAncestor()),
              nodeKind(MacroTree.commonAncestor()))
        << C.WithMacro << "\n"
        << MacroTree;
  }
  // A declaration whose range begins and ends in preprocessor macros, while
  // its name is in the file, keeps the selection it had under the rule for raw
  // argument names that predates declaration macros: one such declaration is
  // selected, two redeclarations select nothing at the top level and the
  // namespace within one.
  for (const Case &C : {
           Case{"#define INT int\n#define ONE 1\n^INT x = ONE; int^ b;",
                "VarDecl"},
           Case{"#define EXT extern int\n#define DIM [3]\n"
                "^EXT x DIM; EXT x DIM;^",
                "<null>"},
           Case{"#define EXT extern int\n#define DIM [3]\n"
                "namespace n { ^EXT y DIM; EXT y DIM;^ }",
                "NamespaceDecl"},
       }) {
    auto AST = TestTU::withCode(Annotations(C.Code).code()).build();
    auto T = makeSelectionTree(C.Code, AST);
    EXPECT_EQ(C.Kind, nodeKind(T.commonAncestor())) << C.Code << "\n" << T;
  }
}

// Regression test: this used to match the injected X, not the outer X.
TEST(SelectionTest, InjectedClassName) {
  const char *Code = "struct ^X { int x; };";
  auto AST = TestTU::withCode(Annotations(Code).code()).build();
  auto T = makeSelectionTree(Code, AST);
  ASSERT_EQ("CXXRecordDecl", nodeKind(T.commonAncestor())) << T;
  auto *D = dyn_cast<CXXRecordDecl>(T.commonAncestor()->ASTNode.get<Decl>());
  EXPECT_FALSE(D->isInjectedClassName());
}

TEST(SelectionTree, Metrics) {
  const char *Code = R"cpp(
    // error-ok: testing behavior on recovery expression
    int foo();
    int foo(int, int);
    int x = fo^o(42);
  )cpp";
  auto AST = TestTU::withCode(Annotations(Code).code()).build();
  trace::TestTracer Tracer;
  auto T = makeSelectionTree(Code, AST);
  EXPECT_THAT(Tracer.takeMetric("selection_recovery", "C++"),
              ElementsAreArray({1}));
  EXPECT_THAT(Tracer.takeMetric("selection_recovery_type", "C++"),
              ElementsAreArray({1}));
}

// FIXME: Doesn't select the binary operator node in
//          #define FOO(X) X + 1
//          int a, b = [[FOO(a)]];
TEST(SelectionTest, Selected) {
  // Selection with ^marks^.
  // Partially selected nodes marked with a [[range]].
  // Completely selected nodes marked with a $C[[range]].
  const char *Cases[] = {
      R"cpp( int abc, xyz = [[^ab^c]]; )cpp",
      R"cpp( int abc, xyz = [[a^bc^]]; )cpp",
      R"cpp( int abc, xyz = $C[[^abc^]]; )cpp",
      R"cpp(
        void foo() {
          [[if ([[1^11]]) $C[[{
            $C[[return]];
          }]] else [[{^
          }]]]]
          char z;
        }
      )cpp",
      R"cpp(
          template <class T>
          struct unique_ptr {};
          void foo(^$C[[unique_ptr<$C[[unique_ptr<$C[[int]]>]]>]]^ a) {}
      )cpp",
      R"cpp(int a = [[5 >^> 1]];)cpp",
      R"cpp(
        #define ECHO(X) X
        ECHO(EC^HO($C[[int]]) EC^HO(a));
      )cpp",
      R"cpp( $C[[^$C[[int]] a^]]; )cpp",
      R"cpp( $C[[^$C[[int]] a = $C[[5]]^]]; )cpp",
  };
  for (const char *C : Cases) {
    Annotations Test(C);
    auto AST = TestTU::withCode(Test.code()).build();
    auto T = makeSelectionTree(C, AST);

    std::vector<Range> Complete, Partial;
    for (const SelectionTree::Node *N : allNodes(T))
      if (N->Selected == SelectionTree::Complete)
        Complete.push_back(nodeRange(N, AST));
      else if (N->Selected == SelectionTree::Partial)
        Partial.push_back(nodeRange(N, AST));
    EXPECT_THAT(Complete, UnorderedElementsAreArray(Test.ranges("C"))) << C;
    EXPECT_THAT(Partial, UnorderedElementsAreArray(Test.ranges())) << C;
  }
}

TEST(SelectionTest, PathologicalPreprocessor) {
  const char *Case = R"cpp(
#define MACRO while(1)
    void test() {
#include "Expand.inc"
        br^eak;
    }
  )cpp";
  Annotations Test(Case);
  auto TU = TestTU::withCode(Test.code());
  TU.AdditionalFiles["Expand.inc"] = "MACRO\n";
  auto AST = TU.build();
  EXPECT_THAT(AST.getDiagnostics(), ::testing::IsEmpty());
  auto T = makeSelectionTree(Case, AST);

  EXPECT_EQ("BreakStmt", T.commonAncestor()->kind());
  EXPECT_EQ("WhileStmt", T.commonAncestor()->Parent->kind());
}

TEST(SelectionTest, IncludedFile) {
  const char *Case = R"cpp(
    void test() {
#include "Exp^and.inc"
        break;
    }
  )cpp";
  Annotations Test(Case);
  auto TU = TestTU::withCode(Test.code());
  TU.AdditionalFiles["Expand.inc"] = "while(1)\n";
  auto AST = TU.build();
  auto T = makeSelectionTree(Case, AST);

  EXPECT_EQ(nullptr, T.commonAncestor());
}

TEST(SelectionTest, MacroArgExpansion) {
  // If a macro arg is expanded several times, we only consider the first one
  // selected.
  const char *Case = R"cpp(
    int mul(int, int);
    #define SQUARE(X) mul(X, X);
    int nine = SQUARE(^3);
  )cpp";
  Annotations Test(Case);
  auto AST = TestTU::withCode(Test.code()).build();
  auto T = makeSelectionTree(Case, AST);
  EXPECT_EQ("IntegerLiteral", T.commonAncestor()->kind());
  EXPECT_TRUE(T.commonAncestor()->Selected);

  // Verify that the common assert() macro doesn't suffer from this.
  // (This is because we don't associate the stringified token with the arg).
  Case = R"cpp(
    void die(const char*);
    #define assert(x) (x ? (void)0 : die(#x))
    void foo() { assert(^42); }
  )cpp";
  Test = Annotations(Case);
  AST = TestTU::withCode(Test.code()).build();
  T = makeSelectionTree(Case, AST);
  EXPECT_EQ("IntegerLiteral", T.commonAncestor()->kind());

  // Reduced from private bug involving RETURN_IF_ERROR.
  // Due to >>-splitting and a bug in isBeforeInTranslationUnit, the inner
  // S<int> would claim way too many tokens.
  Case = R"cpp(
    #define ID(x) x
    template <typename T> class S {};
    ID(
      ID(S<S<int>> x);
      int ^y;
    )
  )cpp";
  Test = Annotations(Case);
  AST = TestTU::withCode(Test.code()).build();
  T = makeSelectionTree(Case, AST);
  // not TemplateSpecializationTypeLoc!
  EXPECT_EQ("VarDecl", T.commonAncestor()->kind());
}

TEST(SelectionTest, Implicit) {
  const char *Test = R"cpp(
    struct S { S(const char*); };
    int f(S);
    int x = f("^");
  )cpp";
  auto TU = TestTU::withCode(Annotations(Test).code());
  // C++14 AST contains some temporaries that C++17 elides.
  TU.ExtraArgs.push_back("-std=c++17");
  auto AST = TU.build();
  auto T = makeSelectionTree(Test, AST);

  const SelectionTree::Node *Str = T.commonAncestor();
  EXPECT_EQ("StringLiteral", nodeKind(Str)) << "Implicit selected?";
  EXPECT_EQ("ImplicitCastExpr", nodeKind(Str->Parent));
  EXPECT_EQ("CXXConstructExpr", nodeKind(Str->Parent->Parent));
  const SelectionTree::Node *ICE = Str->Parent->Parent->Parent;
  EXPECT_EQ("ImplicitCastExpr", nodeKind(ICE));
  EXPECT_EQ("CallExpr", nodeKind(ICE->Parent));
  EXPECT_EQ(Str, &ICE->ignoreImplicit())
      << "Didn't unwrap " << nodeKind(&ICE->ignoreImplicit());

  EXPECT_EQ(ICE, &Str->outerImplicit());
}

TEST(SelectionTest, CreateAll) {
  llvm::Annotations Test("int$unique^ a=1$ambiguous^+1; $empty^");
  auto AST = TestTU::withCode(Test.code()).build();
  unsigned Seen = 0;
  SelectionTree::createEach(
      AST.getASTContext(), AST.getTokens(), Test.point("ambiguous"),
      Test.point("ambiguous"), [&](SelectionTree T) {
        // Expect to see the right-biased tree first.
        if (Seen == 0) {
          EXPECT_EQ("BinaryOperator", nodeKind(T.commonAncestor()));
        } else if (Seen == 1) {
          EXPECT_EQ("IntegerLiteral", nodeKind(T.commonAncestor()));
        }
        ++Seen;
        return false;
      });
  EXPECT_EQ(2u, Seen);

  Seen = 0;
  SelectionTree::createEach(AST.getASTContext(), AST.getTokens(),
                            Test.point("ambiguous"), Test.point("ambiguous"),
                            [&](SelectionTree T) {
                              ++Seen;
                              return true;
                            });
  EXPECT_EQ(1u, Seen) << "Return true --> stop iterating";

  Seen = 0;
  SelectionTree::createEach(AST.getASTContext(), AST.getTokens(),
                            Test.point("unique"), Test.point("unique"),
                            [&](SelectionTree T) {
                              ++Seen;
                              return false;
                            });
  EXPECT_EQ(1u, Seen) << "no ambiguity --> only one tree";

  Seen = 0;
  SelectionTree::createEach(AST.getASTContext(), AST.getTokens(),
                            Test.point("empty"), Test.point("empty"),
                            [&](SelectionTree T) {
                              EXPECT_FALSE(T.commonAncestor());
                              ++Seen;
                              return false;
                            });
  EXPECT_EQ(1u, Seen) << "empty tree still created";

  Seen = 0;
  SelectionTree::createEach(AST.getASTContext(), AST.getTokens(),
                            Test.point("unique"), Test.point("ambiguous"),
                            [&](SelectionTree T) {
                              ++Seen;
                              return false;
                            });
  EXPECT_EQ(1u, Seen) << "one tree for nontrivial selection";
}

TEST(SelectionTest, DeclContextIsLexical) {
  llvm::Annotations Test("namespace a { void $1^foo(); } void a::$2^foo();");
  auto AST = TestTU::withCode(Test.code()).build();
  {
    auto ST = SelectionTree::createRight(AST.getASTContext(), AST.getTokens(),
                                         Test.point("1"), Test.point("1"));
    EXPECT_FALSE(ST.commonAncestor()->getDeclContext().isTranslationUnit());
  }
  {
    auto ST = SelectionTree::createRight(AST.getASTContext(), AST.getTokens(),
                                         Test.point("2"), Test.point("2"));
    EXPECT_TRUE(ST.commonAncestor()->getDeclContext().isTranslationUnit());
  }
}

TEST(SelectionTest, DeclContextLambda) {
  llvm::Annotations Test(R"cpp(
    void foo();
    auto lambda = [] {
      return $1^foo();
    };
  )cpp");
  auto AST = TestTU::withCode(Test.code()).build();
  auto ST = SelectionTree::createRight(AST.getASTContext(), AST.getTokens(),
                                       Test.point("1"), Test.point("1"));
  EXPECT_TRUE(ST.commonAncestor()->getDeclContext().isFunctionOrMethod());
}

TEST(SelectionTest, UsingConcepts) {
  llvm::Annotations Test(R"cpp(
namespace ns {
template <typename T>
concept Foo = true;
}

using ns::Foo;

template <Fo^o... T, Fo^o auto U>
auto Func(Fo^o auto V) -> Fo^o decltype(auto) {
  Fo^o auto W = V;
  return W;
}
)cpp");
  auto TU = TestTU::withCode(Test.code());
  TU.ExtraArgs.emplace_back("-std=c++2c");
  auto AST = TU.build();
  for (auto Point : Test.points()) {
    auto ST = SelectionTree::createRight(AST.getASTContext(), AST.getTokens(),
                                         Point, Point);
    auto *C = ST.commonAncestor()->ASTNode.get<ConceptReference>();
    EXPECT_TRUE(C && C->getFoundDecl() &&
                C->getFoundDecl()->getKind() == Decl::UsingShadow);
  }
}

} // namespace
} // namespace clangd
} // namespace clang
