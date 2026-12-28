//===-- XRefsTests.cpp  ---------------------------*- C++ -*--------------===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//
#include "AST.h"
#include "Annotations.h"
#include "Config.h"
#include "Hover.h"
#include "MacroRecords.h"
#include "ParsedAST.h"
#include "Protocol.h"
#include "QuoteToken.h"
#include "SourceCode.h"
#include "SyncAPI.h"
#include "TestFS.h"
#include "TestTU.h"
#include "TestWorkspace.h"
#include "XRefs.h"
#include "index/MemIndex.h"
#include "refactor/Rename.h"
#include "clang/AST/Decl.h"
#include "clang/Basic/SourceLocation.h"
#include "clang/Format/Format.h"
#include "llvm/ADT/StringRef.h"
#include "llvm/Support/Casting.h"
#include "llvm/Support/Error.h"
#include "llvm/Support/Path.h"
#include "llvm/Support/ScopedPrinter.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"
#include <optional>
#include <string>
#include <vector>

namespace clang {
namespace clangd {
namespace {

using ::testing::AllOf;
using ::testing::ElementsAre;
using ::testing::Eq;
using ::testing::IsEmpty;
using ::testing::Matcher;
using ::testing::UnorderedElementsAre;
using ::testing::UnorderedElementsAreArray;
using ::testing::UnorderedPointwise;

std::string guard(llvm::StringRef Code) {
  return "#pragma once\n" + Code.str();
}

MATCHER_P2(FileRange, File, Range, "") {
  return Location{URIForFile::canonicalize(File, testRoot()), Range} == arg;
}
MATCHER(declRange, "") {
  const LocatedSymbol &Sym = ::testing::get<0>(arg);
  const Range &Range = ::testing::get<1>(arg);
  return Sym.PreferredDeclaration.range == Range;
}

// Extracts ranges from an annotated example, and constructs a matcher for a
// highlight set. Ranges should be named $read/$write as appropriate.
Matcher<const std::vector<DocumentHighlight> &>
highlightsFrom(const Annotations &Test) {
  std::vector<DocumentHighlight> Expected;
  auto Add = [&](const Range &R, DocumentHighlightKind K) {
    Expected.emplace_back();
    Expected.back().range = R;
    Expected.back().kind = K;
  };
  for (const auto &Range : Test.ranges())
    Add(Range, DocumentHighlightKind::Text);
  for (const auto &Range : Test.ranges("read"))
    Add(Range, DocumentHighlightKind::Read);
  for (const auto &Range : Test.ranges("write"))
    Add(Range, DocumentHighlightKind::Write);
  return UnorderedElementsAreArray(Expected);
}

TEST(HighlightsTest, All) {
  const char *Tests[] = {
      R"cpp(// Local variable
        int main() {
          int [[bonjour]];
          $write[[^bonjour]] = 2;
          int test1 = $read[[bonjour]];
        }
      )cpp",

      R"cpp(// Struct
        namespace ns1 {
        struct [[MyClass]] {
          static void foo([[MyClass]]*) {}
        };
        } // namespace ns1
        int main() {
          ns1::[[My^Class]]* Params;
        }
      )cpp",

      R"cpp(// Function
        int [[^foo]](int) { return 0; }
        int main() {
          [[foo]]([[foo]](42));
          auto *X = &[[foo]];
        }
      )cpp",

      R"cpp(// Function parameter in decl
        void foo(int [[^bar]]);
      )cpp",
      R"cpp(// Not touching any identifiers.
        struct Foo {
          [[~]]Foo() {};
        };
        void foo() {
          Foo f;
          f.[[^~]]Foo();
        }
      )cpp",
      R"cpp(// ObjC methods with split selectors.
        @interface Foo
          +(void) [[x]]:(int)a [[y]]:(int)b;
        @end
        @implementation Foo
          +(void) [[x]]:(int)a [[y]]:(int)b {}
        @end
        void go() {
          [Foo [[x]]:2 [[^y]]:4];
        }
      )cpp",
      R"cpp( // Label
        int main() {
          goto [[^theLabel]];
          [[theLabel]]:
            return 1;
        }
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-xobjective-c++");
    auto AST = TU.build();
    EXPECT_THAT(findDocumentHighlights(AST, T.point()), highlightsFrom(T))
        << Test;
  }
}

TEST(HighlightsTest, ControlFlow) {
  const char *Tests[] = {
      R"cpp(
        // Highlight same-function returns.
        int fib(unsigned n) {
          if (n <= 1) [[ret^urn]] 1;
          [[return]] fib(n - 1) + fib(n - 2);

          // Returns from other functions not highlighted.
          auto Lambda = [] { return; };
          class LocalClass { void x() { return; } };
        }
      )cpp",

      R"cpp(
        #define FAIL() return false
        #define DO(x) { x; }
        bool foo(int n) {
          if (n < 0) [[FAIL]]();
          DO([[re^turn]] true)
        }
      )cpp",

      R"cpp(
        // Highlight loop control flow
        int magic() {
          int counter = 0;
          [[^for]] (char c : "fruit loops!") {
            if (c == ' ') [[continue]];
            counter += c;
            if (c == '!') [[break]];
            if (c == '?') [[return]] -1;
          }
          return counter;
        }
      )cpp",

      R"cpp(
        // Highlight loop and same-loop control flow
        void nonsense() {
          [[while]] (true) {
            if (false) [[bre^ak]];
            switch (1) break;
            [[continue]];
          }
        }
      )cpp",

      R"cpp(
        // Highlight switch for break (but not other breaks).
        void describe(unsigned n) {
          [[switch]](n) {
          case 0:
            break;
          [[default]]:
            [[^break]];
          }
        }
      )cpp",

      R"cpp(
        // Highlight case and exits for switch-break (but not other cases).
        void describe(unsigned n) {
          [[switch]](n) {
          case 0:
            break;
          [[case]] 1:
          [[default]]:
            [[return]];
            [[^break]];
          }
        }
      )cpp",

      R"cpp(
        // Highlight exits and switch for case
        void describe(unsigned n) {
          [[switch]](n) {
          case 0:
            break;
          [[case]] 1:
          [[d^efault]]:
            [[return]];
            [[break]];
          }
        }
      )cpp",

      R"cpp(
        // Highlight nothing for switch.
        void describe(unsigned n) {
          s^witch(n) {
          case 0:
            break;
          case 1:
          default:
            return;
            break;
          }
        }
      )cpp",

      R"cpp(
        // FIXME: match exception type against catch blocks
        int catchy() {
          try {                     // wrong: highlight try with matching catch
            try {                   // correct: has no matching catch
              [[thr^ow]] "oh no!";
            } catch (int) { }       // correct: catch doesn't match type
            [[return]] -1;          // correct: exits the matching catch
          } catch (const char*) { } // wrong: highlight matching catch
          [[return]] 42;            // wrong: throw doesn't exit function
        }
      )cpp",

      R"cpp(
        // Loop highlights goto exiting the loop, but not jumping within it.
        void jumpy() {
          [[wh^ile]](1) {
            up:
            if (0) [[goto]] out;
            goto up;
          }
          out: return;
        }
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-fexceptions"); // FIXME: stop testing on PS4.
    auto AST = TU.build();
    EXPECT_THAT(findDocumentHighlights(AST, T.point()), highlightsFrom(T))
        << Test;
  }
}

TEST(HighlightsTest, DoExpressions) {
  const char *Tests[] = {
      R"cpp(
        // do_return highlights the other do_returns of the same body and `do`.
        int f(bool b) {
          return [[do]] {
            if (b) [[do_re^turn]] 1;
            [[do_return]] 2;
          };
        }
      )cpp",
      R"cpp(
        // The cursor on `do` finds the do_returns.
        int f(bool b) {
          return [[d^o]] {
            if (b) [[do_return]] 1;
            [[do_return]] 2;
          };
        }
      )cpp",
      R"cpp(
        // A nested do expression owns its do_returns.
        int f(bool b) {
          return [[do]] {
            int y = do { do_return 5; };
            [[do_re^turn]] y;
          };
        }
      )cpp",
      R"cpp(
        int f(bool b) {
          return do {
            int y = [[do]] { [[do_ret^urn]] 5; };
            do_return y;
          };
        }
      )cpp",
      R"cpp(
        // return in a do body is the function's return, do_return is not one.
        int f(bool b) {
          if (b) [[ret^urn]] 0;
          int x = do { if (b) [[return]] 1; do_return 2; };
          [[return]] x;
        }
      )cpp",
      R"cpp(
        // break and continue in a do body belong to the enclosing loop.
        int f() {
          [[wh^ile]] (true) {
            int x = do { if (x) [[break]]; do_return 1; };
            [[continue]];
          }
          return 0;
        }
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    EXPECT_THAT(findDocumentHighlights(AST, T.point()), highlightsFrom(T))
        << Test;
  }
}

TEST(HighlightsTest, NamedBreakContinue) {
  const char *Tests[] = {
      R"cpp(
        // The loop keyword highlights the jumps that target it, however deeply
        // nested; an unlabeled jump of an inner loop is not one of them.
        void f() {
        outer:
          [[fo^r]] (;;) {
            for (;;) {
              [[break]] outer;
              [[continue]] outer;
              break;
            }
            [[break]];
          }
        }
      )cpp",
      R"cpp(
        // A named jump associates with the statement its label names.
        void f() {
          [[outer]]:
          [[for]] (;;) {
            for (;;) {
              [[br^eak]] outer;
              [[continue]] outer;
              break;
            }
            [[break]];
          }
        }
      )cpp",
      R"cpp(
        void f() {
          sw:
          [[switch]] (0) {
          [[default]]:
            for (;;) { [[break]] sw; }
            [[br^eak]];
          }
        }
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    EXPECT_THAT(findDocumentHighlights(AST, T.point()), highlightsFrom(T))
        << Test;
  }
}

MATCHER_P3(sym, Name, Decl, DefOrNone, "") {
  std::optional<Range> Def = DefOrNone;
  if (Name != arg.Name) {
    *result_listener << "Name is " << arg.Name;
    return false;
  }
  if (Decl != arg.PreferredDeclaration.range) {
    *result_listener << "Declaration is "
                     << llvm::to_string(arg.PreferredDeclaration);
    return false;
  }
  if (!Def && !arg.Definition)
    return true;
  if (Def && !arg.Definition) {
    *result_listener << "Has no definition";
    return false;
  }
  if (!Def && arg.Definition) {
    *result_listener << "Definition is " << llvm::to_string(*arg.Definition);
    return false;
  }
  if (arg.Definition->range != *Def) {
    *result_listener << "Definition is " << llvm::to_string(*arg.Definition);
    return false;
  }
  return true;
}

MATCHER_P(sym, Name, "") { return arg.Name == Name; }

MATCHER_P(rangeIs, R, "") { return arg.Loc.range == R; }
MATCHER_P(fileIs, F, "") { return arg.Loc.uri.file() == F; }
MATCHER_P(containerIs, C, "") {
  return arg.Loc.containerName.value_or("") == C;
}
MATCHER_P(attrsAre, A, "") { return arg.Attributes == A; }
MATCHER_P(hasID, ID, "") { return arg.ID == ID; }

TEST(LocateSymbol, WithIndex) {
  Annotations SymbolHeader(R"cpp(
        class $forward[[Forward]];
        class $foo[[Foo]] {};

        void $f1[[f1]]();

        inline void $f2[[f2]]() {}
      )cpp");
  Annotations SymbolCpp(R"cpp(
      class $forward[[forward]] {};
      void  $f1[[f1]]() {}
    )cpp");

  TestTU TU;
  TU.Code = std::string(SymbolCpp.code());
  TU.HeaderCode = std::string(SymbolHeader.code());
  auto Index = TU.index();
  auto LocateWithIndex = [&Index](const Annotations &Main) {
    auto AST = TestTU::withCode(Main.code()).build();
    return clangd::locateSymbolAt(AST, Main.point(), Index.get());
  };

  Annotations Test(R"cpp(// only declaration in AST.
        void [[f1]]();
        int main() {
          ^f1();
        }
      )cpp");
  EXPECT_THAT(LocateWithIndex(Test),
              ElementsAre(sym("f1", Test.range(), SymbolCpp.range("f1"))));

  Test = Annotations(R"cpp(// definition in AST.
        void [[f1]]() {}
        int main() {
          ^f1();
        }
      )cpp");
  EXPECT_THAT(LocateWithIndex(Test),
              ElementsAre(sym("f1", SymbolHeader.range("f1"), Test.range())));

  Test = Annotations(R"cpp(// forward declaration in AST.
        class [[Foo]];
        F^oo* create();
      )cpp");
  EXPECT_THAT(LocateWithIndex(Test),
              ElementsAre(sym("Foo", Test.range(), SymbolHeader.range("foo"))));

  Test = Annotations(R"cpp(// definition in AST.
        class [[Forward]] {};
        F^orward create();
      )cpp");
  EXPECT_THAT(
      LocateWithIndex(Test),
      ElementsAre(sym("Forward", SymbolHeader.range("forward"), Test.range())));
}

// Names inside contracts (P2900) are navigated like any other: the parameters
// in a condition and in contract_assert, the use of a result name (to where it
// is introduced), and the assertion-control entity of pre<> and contract_assert<>.
TEST(LocateSymbol, ContractConditions) {
  auto Code = Annotations(R"cpp(
    namespace std::contracts::controls {
    inline namespace __p4451 {
    struct __enforced_t {};
    inline constexpr __enforced_t $3[[enforced]]{};
    }
    }
    int f(int $1[[x]]) pre($1^x > 0)
        post($2[[r]]: $2^r > 0)
        pre<std::contracts::controls::$3^enforced>(x > 1) {
      contract_assert($1^x != 1);
      contract_assert<std::contracts::controls::$3^enforced>(x != 2);
      return x;
    }
  )cpp");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-std=c++26");
  auto AST = TU.build();
  for (const char *Name : {"1", "2", "3"}) {
    for (const Position &P : Code.points(Name)) {
      auto Results = locateSymbolAt(AST, P, TU.index().get());
      ASSERT_EQ(Results.size(), 1u) << Name;
      EXPECT_EQ(Results[0].PreferredDeclaration.range, Code.range(Name))
          << "point " << P.line << ":" << P.character << " of " << Name;
    }
  }
}

TEST(LocateSymbol, AnonymousStructFields) {
  auto Code = Annotations(R"cpp(
    struct $2[[Foo]] {
      struct { int $1[[x]]; };
      void foo() {
        // Make sure the implicit base is skipped.
        $1^x = 42;
      }
    };
    // Check that we don't skip explicit bases.
    int a = $2^Foo{}.x;
  )cpp");
  TestTU TU = TestTU::withCode(Code.code());
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point("1"), TU.index().get()),
              UnorderedElementsAre(sym("x", Code.range("1"), Code.range("1"))));
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point("2"), TU.index().get()),
      UnorderedElementsAre(sym("Foo", Code.range("2"), Code.range("2"))));
}

TEST(LocateSymbol, FindOverrides) {
  auto Code = Annotations(R"cpp(
    class Foo {
      virtual void $1[[fo^o]]() = 0;
    };
    class Bar : public Foo {
      void $2[[foo]]() override;
    };
  )cpp");
  TestTU TU = TestTU::withCode(Code.code());
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), TU.index().get()),
              UnorderedElementsAre(sym("foo", Code.range("1"), std::nullopt),
                                   sym("foo", Code.range("2"), std::nullopt)));
}

TEST(LocateSymbol, FindOverridesFromDefObjC) {
  auto Code = Annotations(R"objc(
    @protocol Fooey
    - (void)foo;
    @end
    @interface Base
    - (void)foo;
    @end
    @interface Foo : Base<Fooey>
    - (void)$1[[foo]];
    @end

    @interface Bar : Foo
    - (void)$2[[foo]];
    @end
    @implementation Bar
    - (void)$3[[fo^o]] {}
    @end
  )objc");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-xobjective-c++");
  auto AST = TU.build();
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point(), TU.index().get()),
      UnorderedElementsAre(sym("foo", Code.range("1"), std::nullopt),
                           sym("foo", Code.range("2"), Code.range("3"))));
}

TEST(LocateSymbol, NoOverridesFromDeclObjC) {
  auto Code = Annotations(R"objc(
    @protocol Fooey
    - (void)foo;
    @end
    @interface Base
    - (void)foo;
    @end
    @interface Foo : Base<Fooey>
    - (void)foo;
    @end

    @interface Bar : Foo
    - (void)$2[[fo^o]];
    @end
    @implementation Bar
    - (void)$3[[foo]] {}
    @end
  )objc");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-xobjective-c++");
  auto AST = TU.build();
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point(), TU.index().get()),
      UnorderedElementsAre(sym("foo", Code.range("2"), Code.range("3"))));
}

TEST(LocateSymbol, ObjCNoOverridesOnUsage) {
  auto Code = Annotations(R"objc(
    @interface Foo
    - (void)foo;
    @end

    @interface Bar : Foo
    - (void)$1[[foo]];
    @end
    @implementation Bar
    - (void)$2[[foo]] {}
    @end
    void doSomething(Bar *bar) {
      [bar fo^o];
    }
  )objc");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-xobjective-c++");
  auto AST = TU.build();
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point(), TU.index().get()),
      UnorderedElementsAre(sym("foo", Code.range("1"), Code.range("2"))));
}

TEST(LocateSymbol, WithIndexPreferredLocation) {
  Annotations SymbolHeader(R"cpp(
        class $p[[Proto]] {};
        void $f[[func]]() {};
      )cpp");
  TestTU TU;
  TU.HeaderCode = std::string(SymbolHeader.code());
  TU.HeaderFilename = "x.proto"; // Prefer locations in codegen files.
  auto Index = TU.index();

  Annotations Test(R"cpp(// only declaration in AST.
        // Shift to make range different.
        class Proto;
        void func() {}
        P$p^roto* create() {
          fu$f^nc();
          return nullptr;
        }
      )cpp");

  auto AST = TestTU::withCode(Test.code()).build();
  {
    auto Locs = clangd::locateSymbolAt(AST, Test.point("p"), Index.get());
    auto CodeGenLoc = SymbolHeader.range("p");
    EXPECT_THAT(Locs, ElementsAre(sym("Proto", CodeGenLoc, CodeGenLoc)));
  }
  {
    auto Locs = clangd::locateSymbolAt(AST, Test.point("f"), Index.get());
    auto CodeGenLoc = SymbolHeader.range("f");
    EXPECT_THAT(Locs, ElementsAre(sym("func", CodeGenLoc, CodeGenLoc)));
  }
}

TEST(LocateSymbol, All) {
  // Ranges in tests:
  //   $decl is the declaration location (if absent, no symbol is located)
  //   $def is the definition location (if absent, symbol has no definition)
  //   unnamed range becomes both $decl and $def.
  const char *Tests[] = {
      R"cpp(
        struct X {
          union {
            int [[a]];
            float b;
          };
        };
        int test(X &x) {
          return x.^a;
        }
      )cpp",

      R"cpp(// Local variable
        int main() {
          int [[bonjour]];
          ^bonjour = 2;
          int test1 = bonjour;
        }
      )cpp",

      R"cpp(// Struct
        namespace ns1 {
        struct [[MyClass]] {};
        } // namespace ns1
        int main() {
          ns1::My^Class* Params;
        }
      )cpp",

      R"cpp(// Function definition via pointer
        void [[foo]](int) {}
        int main() {
          auto *X = &^foo;
        }
      )cpp",

      R"cpp(// Function declaration via call
        int $decl[[foo]](int);
        int main() {
          return ^foo(42);
        }
      )cpp",

      R"cpp(// Field
        struct Foo { int [[x]]; };
        int main() {
          Foo bar;
          (void)bar.^x;
        }
      )cpp",

      R"cpp(// Field, member initializer
        struct Foo {
          int [[x]];
          Foo() : ^x(0) {}
        };
      )cpp",

      R"cpp(// Field, field designator
        struct Foo { int [[x]]; };
        int main() {
          Foo bar = { .^x = 2 };
        }
      )cpp",

      R"cpp(// Method call
        struct Foo { int $decl[[x]](); };
        int main() {
          Foo bar;
          bar.^x();
        }
      )cpp",

      R"cpp(// Typedef
        typedef int $decl[[Foo]];
        int main() {
          ^Foo bar;
        }
      )cpp",

      R"cpp(// Template type parameter
        template <typename [[T]]>
        void foo() { ^T t; }
      )cpp",

      R"cpp(// Template template type parameter
        template <template<typename> class [[T]]>
        void foo() { ^T<int> t; }
      )cpp",

      R"cpp(// Namespace
        namespace $decl[[ns]] {
        struct Foo { static void bar(); };
        } // namespace ns
        int main() { ^ns::Foo::bar(); }
      )cpp",

      R"cpp(// Macro
       class TTT { public: int a; };
       #define [[FF]](S) if (int b = S.a) {}
       void f() {
         TTT t;
         F^F(t);
       }
      )cpp",

      R"cpp(// Macro argument
       int [[i]];
       #define ADDRESSOF(X) &X;
       int *j = ADDRESSOF(^i);
      )cpp",
      R"cpp(// Macro argument appearing multiple times in expansion
        #define VALIDATE_TYPE(x) (void)x;
        #define ASSERT(expr)       \
          do {                     \
            VALIDATE_TYPE(expr);   \
            if (!expr);            \
          } while (false)
        bool [[waldo]]() { return true; }
        void foo() {
          ASSERT(wa^ldo());
        }
      )cpp",
      R"cpp(// Symbol concatenated inside macro (not supported)
       int *pi;
       #define POINTER(X) p ## X;
       int x = *POINTER(^i);
      )cpp",

      R"cpp(// Forward class declaration
        class $decl[[Foo]];
        class $def[[Foo]] {};
        F^oo* foo();
      )cpp",

      R"cpp(// Function declaration
        void $decl[[foo]]();
        void g() { f^oo(); }
        void $def[[foo]]() {}
      )cpp",

      R"cpp(
        #define FF(name) class name##_Test {};
        [[FF]](my);
        void f() { my^_Test a; }
      )cpp",

      R"cpp(
         #define FF() class [[Test]] {};
         FF();
         void f() { T^est a; }
      )cpp",

      R"cpp(// explicit template specialization
        template <typename T>
        struct Foo { void bar() {} };

        template <>
        struct [[Foo]]<int> { void bar() {} };

        void foo() {
          Foo<char> abc;
          Fo^o<int> b;
        }
      )cpp",

      R"cpp(// implicit template specialization
        template <typename T>
        struct [[Foo]] { void bar() {} };
        template <>
        struct Foo<int> { void bar() {} };
        void foo() {
          Fo^o<char> abc;
          Foo<int> b;
        }
      )cpp",

      R"cpp(// partial template specialization
        template <typename T>
        struct Foo { void bar() {} };
        template <typename T>
        struct [[Foo]]<T*> { void bar() {} };
        ^Foo<int*> x;
      )cpp",

      R"cpp(// function template specializations
        template <class T>
        void foo(T) {}
        template <>
        void [[foo]](int) {}
        void bar() {
          fo^o(10);
        }
      )cpp",

      R"cpp(// variable template decls
        template <class T>
        T var = T();

        template <>
        double [[var]]<int> = 10;

        double y = va^r<int>;
      )cpp",

      R"cpp(// No implicit constructors
        struct X {
          X(X&& x) = default;
        };
        X $decl[[makeX]]();
        void foo() {
          auto x = m^akeX();
        }
      )cpp",

      R"cpp(
        struct X {
          X& $decl[[operator]]++();
        };
        void foo(X& x) {
          +^+x;
        }
      )cpp",

      R"cpp(
        struct S1 { void f(); };
        struct S2 { S1 * $decl[[operator]]->(); };
        void test(S2 s2) {
          s2-^>f();
        }
      )cpp",

      R"cpp(// Declaration of explicit template specialization
        template <typename T>
        struct $decl[[$def[[Foo]]]] {};

        template <>
        struct Fo^o<int> {};
      )cpp",

      R"cpp(// Declaration of partial template specialization
        template <typename T>
        struct $decl[[$def[[Foo]]]] {};

        template <typename T>
        struct Fo^o<T*> {};
      )cpp",

      R"cpp(// Definition on ClassTemplateDecl
        namespace ns {
          // Forward declaration.
          template<typename T>
          struct $decl[[Foo]];

          template <typename T>
          struct $def[[Foo]] {};
        }

        using ::ns::Fo^o;
      )cpp",

      R"cpp(// auto builtin type (not supported)
        ^auto x = 42;
      )cpp",

      R"cpp(// auto on lambda
        auto x = [[[]]]{};
        ^auto y = x;
      )cpp",

      R"cpp(// auto on struct
        namespace ns1 {
        struct [[S1]] {};
        } // namespace ns1

        ^auto x = ns1::S1{};
      )cpp",

      R"cpp(// decltype on struct
        namespace ns1 {
        struct [[S1]] {};
        } // namespace ns1

        ns1::S1 i;
        ^decltype(i) j;
      )cpp",

      R"cpp(// decltype(auto) on struct
        namespace ns1 {
        struct [[S1]] {};
        } // namespace ns1

        ns1::S1 i;
        ns1::S1& j = i;
        ^decltype(auto) k = j;
      )cpp",

      R"cpp(// auto on template class
        template<typename T> class [[Foo]] {};

        ^auto x = Foo<int>();
      )cpp",

      R"cpp(// auto on template class with forward declared class
        template<typename T> class [[Foo]] {};
        class X;

        ^auto x = Foo<X>();
      )cpp",

      R"cpp(// auto on specialized template class
        template<typename T> class Foo {};
        template<> class [[Foo]]<int> {};

        ^auto x = Foo<int>();
      )cpp",

      R"cpp(// auto on initializer list.
        namespace std
        {
          template<class _E>
          class [[initializer_list]] { const _E *a, *b; };
        }

        ^auto i = {1,2};
      )cpp",

      R"cpp(// auto function return with trailing type
        struct [[Bar]] {};
        ^auto test() -> decltype(Bar()) {
          return Bar();
        }
      )cpp",

      R"cpp(// decltype in trailing return type
        struct [[Bar]] {};
        auto test() -> ^decltype(Bar()) {
          return Bar();
        }
      )cpp",

      R"cpp(// auto in function return
        struct [[Bar]] {};
        ^auto test() {
          return Bar();
        }
      )cpp",

      R"cpp(// auto& in function return
        struct [[Bar]] {};
        ^auto& test() {
          static Bar x;
          return x;
        }
      )cpp",

      R"cpp(// auto* in function return
        struct [[Bar]] {};
        ^auto* test() {
          Bar* x;
          return x;
        }
      )cpp",

      R"cpp(// const auto& in function return
        struct [[Bar]] {};
        const ^auto& test() {
          static Bar x;
          return x;
        }
      )cpp",

      R"cpp(// auto lambda param where there's a single instantiation
        struct [[Bar]] {};
        auto Lambda = [](^auto){ return 0; };
        int x = Lambda(Bar{});
      )cpp",

      R"cpp(// decltype(auto) in function return
        struct [[Bar]] {};
        ^decltype(auto) test() {
          return Bar();
        }
      )cpp",

      R"cpp(// decltype of function with trailing return type.
        struct [[Bar]] {};
        auto test() -> decltype(Bar()) {
          return Bar();
        }
        void foo() {
          ^decltype(test()) i = test();
        }
      )cpp",

      R"cpp(// auto with dependent type
        template <typename>
        struct [[A]] {};
        template <typename T>
        void foo(A<T> a) {
          ^auto copy = a;
        }
      )cpp",

      R"cpp(// Override specifier jumps to overridden method
        class Y { virtual void $decl[[a]]() = 0; };
        class X : Y { void a() ^override {} };
      )cpp",
      R"cpp(// Final specifier jumps to overridden method
        class Y { virtual void $decl[[a]]() = 0; };
        class X : Y { void a() ^final {} };
      )cpp",

      R"cpp(// Heuristic resolution of dependent method
        template <typename T>
        struct S {
          void [[bar]]() {}
        };

        template <typename T>
        void foo(S<T> arg) {
          arg.ba^r();
        }
      )cpp",

      R"cpp(// Heuristic resolution of dependent method via this->
        template <typename T>
        struct S {
          void [[foo]]() {
            this->fo^o();
          }
        };
      )cpp",

      R"cpp(// Heuristic resolution of dependent static method
        template <typename T>
        struct S {
          static void [[bar]]() {}
        };

        template <typename T>
        void foo() {
          S<T>::ba^r();
        }
      )cpp",

      R"cpp(// Heuristic resolution of dependent method
            // invoked via smart pointer
        template <typename> struct S { void [[foo]]() {} };
        template <typename T> struct unique_ptr {
          T* operator->();
        };
        template <typename T>
        void test(unique_ptr<S<T>>& V) {
          V->fo^o();
        }
      )cpp",

      R"cpp(// Heuristic resolution of dependent enumerator
        template <typename T>
        struct Foo {
          enum class E { [[A]], B };
          E e = E::A^;
        };
      )cpp",

      R"cpp(// Enum base
        typedef int $decl[[MyTypeDef]];
        enum Foo : My^TypeDef {};
      )cpp",
      R"cpp(// Enum base
        typedef int $decl[[MyTypeDef]];
        enum Foo : My^TypeDef;
      )cpp",
      R"cpp(// Enum base
        using $decl[[MyTypeDef]] = int;
        enum Foo : My^TypeDef {};
      )cpp",

      R"objc(
        @protocol Dog;
        @protocol $decl[[Dog]]
        - (void)bark;
        @end
        id<Do^g> getDoggo() {
          return 0;
        }
      )objc",

      R"objc(
        @interface Cat
        @end
        @implementation Cat
        @end
        @interface $decl[[Cat]] (Exte^nsion)
        - (void)meow;
        @end
        @implementation $def[[Cat]] (Extension)
        - (void)meow {}
        @end
      )objc",

      R"objc(
        @class $decl[[Foo]];
        Fo^o * getFoo() {
          return 0;
        }
      )objc",

      R"objc(// Prefer interface definition over forward declaration
        @class Foo;
        @interface $decl[[Foo]]
        @end
        Fo^o * getFoo() {
          return 0;
        }
      )objc",

      R"objc(
        @class Foo;
        @interface $decl[[Foo]]
        @end
        @implementation $def[[Foo]]
        @end
        Fo^o * getFoo() {
          return 0;
        }
      )objc",

      R"objc(// Method decl and definition for ObjC class.
        @interface Cat
        - (void)$decl[[meow]];
        @end
        @implementation Cat
        - (void)$def[[meow]] {}
        @end
        void makeNoise(Cat *kitty) {
          [kitty me^ow];
        }
      )objc",

      R"objc(// Method decl and definition for ObjC category.
        @interface Dog
        @end
        @interface Dog (Play)
        - (void)$decl[[runAround]];
        @end
        @implementation Dog (Play)
        - (void)$def[[runAround]] {}
        @end
        void play(Dog *dog) {
          [dog run^Around];
        }
      )objc",

      R"objc(// Method decl and definition for ObjC class extension.
        @interface Dog
        @end
        @interface Dog ()
        - (void)$decl[[howl]];
        @end
        @implementation Dog
        - (void)$def[[howl]] {}
        @end
        void play(Dog *dog) {
          [dog ho^wl];
        }
      )objc",
      R"cpp(
        struct PointerIntPairInfo {
          static void *$decl[[getPointer]](void *Value);
        };

        template <typename Info = PointerIntPairInfo> struct PointerIntPair {
          void *Value;
          void *getPointer() const { return Info::get^Pointer(Value); }
        };
      )cpp",
      R"cpp(// Deducing this
        struct S {
          int bar(this S&);
        };
        void foo() {
          S [[waldo]];
          int x = wa^ldo.bar();
        }
    )cpp"};
  for (const char *Test : Tests) {
    Annotations T(Test);
    std::optional<Range> WantDecl;
    std::optional<Range> WantDef;
    if (!T.ranges().empty())
      WantDecl = WantDef = T.range();
    if (!T.ranges("decl").empty())
      WantDecl = T.range("decl");
    if (!T.ranges("def").empty())
      WantDef = T.range("def");

    TestTU TU;
    TU.Code = std::string(T.code());

    TU.ExtraArgs.push_back("-xobjective-c++");
    TU.ExtraArgs.push_back("-std=c++23");

    auto AST = TU.build();
    auto Results = locateSymbolAt(AST, T.point());

    if (!WantDecl) {
      EXPECT_THAT(Results, IsEmpty()) << Test;
    } else {
      ASSERT_THAT(Results, ::testing::SizeIs(1)) << Test;
      EXPECT_EQ(Results[0].PreferredDeclaration.range, *WantDecl) << Test;
      EXPECT_TRUE(Results[0].ID) << Test;
      std::optional<Range> GotDef;
      if (Results[0].Definition)
        GotDef = Results[0].Definition->range;
      EXPECT_EQ(WantDef, GotDef) << Test;
    }
  }
}
TEST(LocateSymbol, ValidSymbolID) {
  auto T = Annotations(R"cpp(
    #define MACRO(x, y) ((x) + (y))
    int add(int x, int y) { return $MACRO^MACRO(x, y); }
    int sum = $add^add(1, 2);
  )cpp");

  TestTU TU = TestTU::withCode(T.code());
  auto AST = TU.build();
  auto Index = TU.index();
  EXPECT_THAT(locateSymbolAt(AST, T.point("add"), Index.get()),
              ElementsAre(AllOf(sym("add"),
                                hasID(getSymbolID(&findDecl(AST, "add"))))));
  EXPECT_THAT(
      locateSymbolAt(AST, T.point("MACRO"), Index.get()),
      ElementsAre(AllOf(sym("MACRO"),
                        hasID(findSymbol(TU.headerSymbols(), "MACRO").ID))));
}

TEST(LocateSymbol, AllMulti) {
  // Ranges in tests:
  //   $declN is the declaration location
  //   $defN is the definition location (if absent, symbol has no definition)
  //
  // NOTE:
  //   N starts at 0.
  struct ExpectedRanges {
    Range WantDecl;
    std::optional<Range> WantDef;
  };
  const char *Tests[] = {
      R"objc(
        @interface $decl0[[Cat]]
        @end
        @implementation $def0[[Cat]]
        @end
        @interface $decl1[[Ca^t]] (Extension)
        - (void)meow;
        @end
        @implementation $def1[[Cat]] (Extension)
        - (void)meow {}
        @end
      )objc",

      R"objc(
        @interface $decl0[[Cat]]
        @end
        @implementation $def0[[Cat]]
        @end
        @interface $decl1[[Cat]] (Extension)
        - (void)meow;
        @end
        @implementation $def1[[Ca^t]] (Extension)
        - (void)meow {}
        @end
      )objc",

      R"objc(
        @interface $decl0[[Cat]]
        @end
        @interface $decl1[[Ca^t]] ()
        - (void)meow;
        @end
        @implementation $def0[[$def1[[Cat]]]]
        - (void)meow {}
        @end
      )objc",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    std::vector<ExpectedRanges> Ranges;
    for (int Idx = 0; true; Idx++) {
      bool HasDecl = !T.ranges("decl" + std::to_string(Idx)).empty();
      bool HasDef = !T.ranges("def" + std::to_string(Idx)).empty();
      if (!HasDecl && !HasDef)
        break;
      ExpectedRanges Range;
      if (HasDecl)
        Range.WantDecl = T.range("decl" + std::to_string(Idx));
      if (HasDef)
        Range.WantDef = T.range("def" + std::to_string(Idx));
      Ranges.push_back(Range);
    }

    TestTU TU;
    TU.Code = std::string(T.code());
    TU.ExtraArgs.push_back("-xobjective-c++");

    auto AST = TU.build();
    auto Results = locateSymbolAt(AST, T.point());

    ASSERT_THAT(Results, ::testing::SizeIs(Ranges.size())) << Test;
    for (size_t Idx = 0; Idx < Ranges.size(); Idx++) {
      EXPECT_EQ(Results[Idx].PreferredDeclaration.range, Ranges[Idx].WantDecl)
          << "($decl" << Idx << ")" << Test;
      std::optional<Range> GotDef;
      if (Results[Idx].Definition)
        GotDef = Results[Idx].Definition->range;
      EXPECT_EQ(GotDef, Ranges[Idx].WantDef) << "($def" << Idx << ")" << Test;
    }
  }
}

// LocateSymbol test cases that produce warnings.
// These are separated out from All so that in All we can assert
// that there are no diagnostics.
TEST(LocateSymbol, Warnings) {
  const char *Tests[] = {
      R"cpp(// Field, GNU old-style field designator
        struct Foo { int [[x]]; };
        int main() {
          Foo bar = { ^x : 1 };
        }
      )cpp",

      R"cpp(// Macro
        #define MACRO 0
        #define [[MACRO]] 1
        int main() { return ^MACRO; }
        #define MACRO 2
        #undef macro
      )cpp",
  };

  for (const char *Test : Tests) {
    Annotations T(Test);
    std::optional<Range> WantDecl;
    std::optional<Range> WantDef;
    if (!T.ranges().empty())
      WantDecl = WantDef = T.range();
    if (!T.ranges("decl").empty())
      WantDecl = T.range("decl");
    if (!T.ranges("def").empty())
      WantDef = T.range("def");

    TestTU TU;
    TU.Code = std::string(T.code());

    auto AST = TU.build();
    auto Results = locateSymbolAt(AST, T.point());

    if (!WantDecl) {
      EXPECT_THAT(Results, IsEmpty()) << Test;
    } else {
      ASSERT_THAT(Results, ::testing::SizeIs(1)) << Test;
      EXPECT_EQ(Results[0].PreferredDeclaration.range, *WantDecl) << Test;
      std::optional<Range> GotDef;
      if (Results[0].Definition)
        GotDef = Results[0].Definition->range;
      EXPECT_EQ(WantDef, GotDef) << Test;
    }
  }
}

TEST(LocateSymbol, TextualSmoke) {
  auto T = Annotations(
      R"cpp(
        struct [[MyClass]] {};
        // Comment mentioning M^yClass
      )cpp");

  auto TU = TestTU::withCode(T.code());
  auto AST = TU.build();
  auto Index = TU.index();
  EXPECT_THAT(
      locateSymbolAt(AST, T.point(), Index.get()),
      ElementsAre(AllOf(sym("MyClass", T.range(), T.range()),
                        hasID(getSymbolID(&findDecl(AST, "MyClass"))))));
}

TEST(LocateSymbol, Textual) {
  const char *Tests[] = {
      R"cpp(// Comment
        struct [[MyClass]] {};
        // Comment mentioning M^yClass
      )cpp",
      R"cpp(// String
        struct MyClass {};
        // Not triggered for string literal tokens.
        const char* s = "String literal mentioning M^yClass";
      )cpp",
      R"cpp(// Ifdef'ed out code
        struct [[MyClass]] {};
        #ifdef WALDO
          M^yClass var;
        #endif
      )cpp",
      R"cpp(// Macro definition
        struct [[MyClass]] {};
        #define DECLARE_MYCLASS_OBJ(name) M^yClass name;
      )cpp",
      R"cpp(// Invalid code
        /*error-ok*/
        int myFunction(int);
        // Not triggered for token which survived preprocessing.
        int var = m^yFunction();
      )cpp"};

  for (const char *Test : Tests) {
    Annotations T(Test);
    std::optional<Range> WantDecl;
    if (!T.ranges().empty())
      WantDecl = T.range();

    auto TU = TestTU::withCode(T.code());

    auto AST = TU.build();
    auto Index = TU.index();
    auto Word = SpelledWord::touching(
        cantFail(sourceLocationInMainFile(AST.getSourceManager(), T.point())),
        AST.getTokens(), AST.getLangOpts());
    if (!Word) {
      ADD_FAILURE() << "No word touching point!" << Test;
      continue;
    }
    auto Results = locateSymbolTextually(*Word, AST, Index.get(),
                                         testPath(TU.Filename), ASTNodeKind());

    if (!WantDecl) {
      EXPECT_THAT(Results, IsEmpty()) << Test;
    } else {
      ASSERT_THAT(Results, ::testing::SizeIs(1)) << Test;
      EXPECT_EQ(Results[0].PreferredDeclaration.range, *WantDecl) << Test;
    }
  }
} // namespace

TEST(LocateSymbol, Ambiguous) {
  auto T = Annotations(R"cpp(
    struct Foo {
      Foo();
      Foo(Foo&&);
      $ConstructorLoc[[Foo]](const char*);
    };

    Foo f();

    void g(Foo foo);

    void call() {
      const char* str = "123";
      Foo a = $1^str;
      Foo b = Foo($2^str);
      Foo c = $3^f();
      $4^g($5^f());
      g($6^str);
      Foo ab$7^c;
      Foo ab$8^cd("asdf");
      Foo foox = Fo$9^o("asdf");
      Foo abcde$10^("asdf");
      Foo foox2 = Foo$11^("asdf");
    }

    template <typename T>
    struct S {
      void $NonstaticOverload1[[bar]](int);
      void $NonstaticOverload2[[bar]](float);

      static void $StaticOverload1[[baz]](int);
      static void $StaticOverload2[[baz]](float);
    };

    template <typename T, typename U>
    void dependent_call(S<T> s, U u) {
      s.ba$12^r(u);
      S<T>::ba$13^z(u);
    }
  )cpp");
  auto TU = TestTU::withCode(T.code());
  // FIXME: Go-to-definition in a template requires disabling delayed template
  // parsing.
  TU.ExtraArgs.push_back("-fno-delayed-template-parsing");
  auto AST = TU.build();
  // Ordered assertions are deliberate: we expect a predictable order.
  EXPECT_THAT(locateSymbolAt(AST, T.point("1")), ElementsAre(sym("str")));
  EXPECT_THAT(locateSymbolAt(AST, T.point("2")), ElementsAre(sym("str")));
  EXPECT_THAT(locateSymbolAt(AST, T.point("3")), ElementsAre(sym("f")));
  EXPECT_THAT(locateSymbolAt(AST, T.point("4")), ElementsAre(sym("g")));
  EXPECT_THAT(locateSymbolAt(AST, T.point("5")), ElementsAre(sym("f")));
  EXPECT_THAT(locateSymbolAt(AST, T.point("6")), ElementsAre(sym("str")));
  // FIXME: Target the constructor as well.
  EXPECT_THAT(locateSymbolAt(AST, T.point("7")), ElementsAre(sym("abc")));
  // FIXME: Target the constructor as well.
  EXPECT_THAT(locateSymbolAt(AST, T.point("8")), ElementsAre(sym("abcd")));
  // FIXME: Target the constructor as well.
  EXPECT_THAT(locateSymbolAt(AST, T.point("9")), ElementsAre(sym("Foo")));
  EXPECT_THAT(locateSymbolAt(AST, T.point("10")),
              ElementsAre(sym("Foo", T.range("ConstructorLoc"), std::nullopt)));
  EXPECT_THAT(locateSymbolAt(AST, T.point("11")),
              ElementsAre(sym("Foo", T.range("ConstructorLoc"), std::nullopt)));
  // These assertions are unordered because the order comes from
  // CXXRecordDecl::lookupDependentName() which doesn't appear to provide
  // an order guarantee.
  EXPECT_THAT(locateSymbolAt(AST, T.point("12")),
              UnorderedElementsAre(
                  sym("bar", T.range("NonstaticOverload1"), std::nullopt),
                  sym("bar", T.range("NonstaticOverload2"), std::nullopt)));
  EXPECT_THAT(locateSymbolAt(AST, T.point("13")),
              UnorderedElementsAre(
                  sym("baz", T.range("StaticOverload1"), std::nullopt),
                  sym("baz", T.range("StaticOverload2"), std::nullopt)));
}

TEST(LocateSymbol, TextualDependent) {
  // Put the declarations in the header to make sure we are
  // finding them via the index heuristic and not the
  // nearby-ident heuristic.
  Annotations Header(R"cpp(
        struct Foo {
          void $FooLoc[[uniqueMethodName]]();
        };
        struct Bar {
          void $BarLoc[[uniqueMethodName]]();
        };
        )cpp");
  Annotations Source(R"cpp(
        template <typename T>
        void f(T t) {
          t.u^niqueMethodName();
        }
      )cpp");
  TestTU TU;
  TU.Code = std::string(Source.code());
  TU.HeaderCode = std::string(Header.code());
  auto AST = TU.build();
  auto Index = TU.index();
  // Need to use locateSymbolAt() since we are testing an
  // interaction between locateASTReferent() and
  // locateSymbolNamedTextuallyAt().
  auto Results = locateSymbolAt(AST, Source.point(), Index.get());
  EXPECT_THAT(
      Results,
      UnorderedElementsAre(
          sym("uniqueMethodName", Header.range("FooLoc"), std::nullopt),
          sym("uniqueMethodName", Header.range("BarLoc"), std::nullopt)));
}

TEST(LocateSymbol, Alias) {
  const char *Tests[] = {
      R"cpp(
      template <class T> struct function {};
      template <class T> using [[callback]] = function<T()>;

      c^allback<int> foo;
    )cpp",

      // triggered on non-definition of a renaming alias: should not give any
      // underlying decls.
      R"cpp(
      class Foo {};
      typedef Foo [[Bar]];

      B^ar b;
    )cpp",
      R"cpp(
      class Foo {};
      using [[Bar]] = Foo; // definition
      Ba^r b;
    )cpp",

      // triggered on the underlying decl of a renaming alias.
      R"cpp(
      class [[Foo]];
      using Bar = Fo^o;
    )cpp",

      // triggered on definition of a non-renaming alias: should give underlying
      // decls.
      R"cpp(
      namespace ns { class [[Foo]] {}; }
      using ns::F^oo;
    )cpp",

      R"cpp(
      namespace ns { int [[x]](char); int [[x]](double); }
      using ns::^x;
    )cpp",

      R"cpp(
      namespace ns { int [[x]](char); int x(double); }
      using ns::[[x]];
      int y = ^x('a');
    )cpp",

      R"cpp(
      namespace ns { class [[Foo]] {}; }
      using ns::[[Foo]];
      F^oo f;
    )cpp",

      // other cases that don't matter much.
      R"cpp(
      class Foo {};
      typedef Foo [[Ba^r]];
    )cpp",
      R"cpp(
      class Foo {};
      using [[B^ar]] = Foo;
    )cpp",

      // Member of dependent base
      R"cpp(
      template <typename T>
      struct Base {
        void [[waldo]]() {}
      };
      template <typename T>
      struct Derived : Base<T> {
        using Base<T>::w^aldo;
      };
    )cpp",
  };

  for (const auto *Case : Tests) {
    SCOPED_TRACE(Case);
    auto T = Annotations(Case);
    auto AST = TestTU::withCode(T.code()).build();
    EXPECT_THAT(locateSymbolAt(AST, T.point()),
                UnorderedPointwise(declRange(), T.ranges()));
  }
}

TEST(LocateSymbol, RelPathsInCompileCommand) {
  // The source is in "/clangd-test/src".
  // We build in "/clangd-test/build".

  Annotations SourceAnnotations(R"cpp(
#include "header_in_preamble.h"
int [[foo]];
#include "header_not_in_preamble.h"
int baz = f$p1^oo + bar_pre$p2^amble + bar_not_pre$p3^amble;
)cpp");

  Annotations HeaderInPreambleAnnotations(R"cpp(
int [[bar_preamble]];
)cpp");

  Annotations HeaderNotInPreambleAnnotations(R"cpp(
int [[bar_not_preamble]];
)cpp");

  // Make the compilation paths appear as ../src/foo.cpp in the compile
  // commands.
  SmallString<32> RelPathPrefix("..");
  llvm::sys::path::append(RelPathPrefix, "src");
  std::string BuildDir = testPath("build");
  MockCompilationDatabase CDB(BuildDir, RelPathPrefix);

  MockFS FS;
  ClangdServer Server(CDB, FS, ClangdServer::optsForTest());

  // Fill the filesystem.
  auto FooCpp = testPath("src/foo.cpp");
  FS.Files[FooCpp] = "";
  auto HeaderInPreambleH = testPath("src/header_in_preamble.h");
  FS.Files[HeaderInPreambleH] = std::string(HeaderInPreambleAnnotations.code());
  auto HeaderNotInPreambleH = testPath("src/header_not_in_preamble.h");
  FS.Files[HeaderNotInPreambleH] =
      std::string(HeaderNotInPreambleAnnotations.code());

  runAddDocument(Server, FooCpp, SourceAnnotations.code());

  // Go to a definition in main source file.
  auto Locations =
      runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("p1"));
  EXPECT_TRUE(bool(Locations)) << "findDefinitions returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo", SourceAnnotations.range(),
                                          SourceAnnotations.range())));

  // Go to a definition in header_in_preamble.h.
  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("p2"));
  EXPECT_TRUE(bool(Locations)) << "findDefinitions returned an error";
  EXPECT_THAT(
      *Locations,
      ElementsAre(sym("bar_preamble", HeaderInPreambleAnnotations.range(),
                      HeaderInPreambleAnnotations.range())));

  // Go to a definition in header_not_in_preamble.h.
  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("p3"));
  EXPECT_TRUE(bool(Locations)) << "findDefinitions returned an error";
  EXPECT_THAT(*Locations,
              ElementsAre(sym("bar_not_preamble",
                              HeaderNotInPreambleAnnotations.range(),
                              HeaderNotInPreambleAnnotations.range())));
}

TEST(GoToInclude, All) {
  MockFS FS;
  MockCompilationDatabase CDB;
  ClangdServer Server(CDB, FS, ClangdServer::optsForTest());

  auto FooCpp = testPath("foo.cpp");
  const char *SourceContents = R"cpp(
  #include ^"$2^foo.h$3^"
  #include "$4^invalid.h"
  int b = a;
  // test
  int foo;
  #in$5^clude "$6^foo.h"$7^
  )cpp";
  Annotations SourceAnnotations(SourceContents);
  FS.Files[FooCpp] = std::string(SourceAnnotations.code());
  auto FooH = testPath("foo.h");

  const char *HeaderContents = R"cpp([[]]#pragma once
                                     int a;
                                     )cpp";
  Annotations HeaderAnnotations(HeaderContents);
  FS.Files[FooH] = std::string(HeaderAnnotations.code());

  runAddDocument(Server, FooH, HeaderAnnotations.code());
  runAddDocument(Server, FooCpp, SourceAnnotations.code());

  // Test include in preamble.
  auto Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point());
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));

  // Test include in preamble, last char.
  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("2"));
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));

  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("3"));
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));

  // Test include outside of preamble.
  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("6"));
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));

  // Test a few positions that do not result in Locations.
  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("4"));
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, IsEmpty());

  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("5"));
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));

  Locations = runLocateSymbolAt(Server, FooCpp, SourceAnnotations.point("7"));
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));

  // Objective C #import directive.
  Annotations ObjC(R"objc(
  #import "^foo.h"
  )objc");
  auto FooM = testPath("foo.m");
  FS.Files[FooM] = std::string(ObjC.code());

  runAddDocument(Server, FooM, ObjC.code());
  Locations = runLocateSymbolAt(Server, FooM, ObjC.point());
  ASSERT_TRUE(bool(Locations)) << "locateSymbolAt returned an error";
  EXPECT_THAT(*Locations, ElementsAre(sym("foo.h", HeaderAnnotations.range(),
                                          HeaderAnnotations.range())));
}

TEST(LocateSymbol, WithPreamble) {
  // Test stragety: AST should always use the latest preamble instead of last
  // good preamble.
  MockFS FS;
  MockCompilationDatabase CDB;
  ClangdServer Server(CDB, FS, ClangdServer::optsForTest());

  auto FooCpp = testPath("foo.cpp");
  // The trigger locations must be the same.
  Annotations FooWithHeader(R"cpp(#include "fo^o.h")cpp");
  Annotations FooWithoutHeader(R"cpp(double    [[fo^o]]();)cpp");

  FS.Files[FooCpp] = std::string(FooWithHeader.code());

  auto FooH = testPath("foo.h");
  Annotations FooHeader(R"cpp([[]])cpp");
  FS.Files[FooH] = std::string(FooHeader.code());

  runAddDocument(Server, FooCpp, FooWithHeader.code());
  // LocateSymbol goes to a #include file: the result comes from the preamble.
  EXPECT_THAT(
      cantFail(runLocateSymbolAt(Server, FooCpp, FooWithHeader.point())),
      ElementsAre(sym("foo.h", FooHeader.range(), FooHeader.range())));

  // Only preamble is built, and no AST is built in this request.
  Server.addDocument(FooCpp, FooWithoutHeader.code(), "null",
                     WantDiagnostics::No);
  // We build AST here, and it should use the latest preamble rather than the
  // stale one.
  EXPECT_THAT(
      cantFail(runLocateSymbolAt(Server, FooCpp, FooWithoutHeader.point())),
      ElementsAre(sym("foo", FooWithoutHeader.range(), std::nullopt)));

  // Reset test environment.
  runAddDocument(Server, FooCpp, FooWithHeader.code());
  // Both preamble and AST are built in this request.
  Server.addDocument(FooCpp, FooWithoutHeader.code(), "null",
                     WantDiagnostics::Yes);
  // Use the AST being built in above request.
  EXPECT_THAT(
      cantFail(runLocateSymbolAt(Server, FooCpp, FooWithoutHeader.point())),
      ElementsAre(sym("foo", FooWithoutHeader.range(), std::nullopt)));
}

TEST(LocateSymbol, NearbyTokenSmoke) {
  auto T = Annotations(R"cpp(
    // prints e^rr and crashes
    void die(const char* [[err]]);
  )cpp");
  auto AST = TestTU::withCode(T.code()).build();
  // We don't pass an index, so can't hit index-based fallback.
  EXPECT_THAT(locateSymbolAt(AST, T.point()),
              ElementsAre(sym("err", T.range(), T.range())));
}

TEST(LocateSymbol, NearbyIdentifier) {
  const char *Tests[] = {
      R"cpp(
      // regular identifiers (won't trigger)
      int hello;
      int y = he^llo;
    )cpp",
      R"cpp(
      // disabled preprocessor sections
      int [[hello]];
      #if 0
      int y = ^hello;
      #endif
    )cpp",
      R"cpp(
      // comments
      // he^llo, world
      int [[hello]];
    )cpp",
      R"cpp(
      // not triggered by string literals
      int hello;
      const char* greeting = "h^ello, world";
    )cpp",

      R"cpp(
      // can refer to macro invocations
      #define INT int
      [[INT]] x;
      // I^NT
    )cpp",

      R"cpp(
      // can refer to macro invocations (even if they expand to nothing)
      #define EMPTY
      [[EMPTY]] int x;
      // E^MPTY
    )cpp",

      R"cpp(
      // prefer nearest occurrence, backwards is worse than forwards
      int hello;
      int x = hello;
      // h^ello
      int y = [[hello]];
      int z = hello;
    )cpp",

      R"cpp(
      // short identifiers find near results
      int [[hi]];
      // h^i
    )cpp",
      R"cpp(
      // short identifiers don't find far results
      int hi;



      // h^i




      int x = hi;
    )cpp",
      R"cpp(
      // prefer nearest occurrence even if several matched tokens
      // have the same value of `floor(log2(<token line> - <word line>))`.
      int hello;
      int x = hello, y = hello;
      int z = [[hello]];
      // h^ello
    )cpp"};
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto AST = TestTU::withCode(T.code()).build();
    const auto &SM = AST.getSourceManager();
    std::optional<Range> Nearby;
    auto Word =
        SpelledWord::touching(cantFail(sourceLocationInMainFile(SM, T.point())),
                              AST.getTokens(), AST.getLangOpts());
    if (!Word) {
      ADD_FAILURE() << "No word at point! " << Test;
      continue;
    }
    if (const auto *Tok = findNearbyIdentifier(*Word, AST.getTokens()))
      Nearby = halfOpenToRange(SM, CharSourceRange::getCharRange(
                                       Tok->location(), Tok->endLocation()));
    if (T.ranges().empty())
      EXPECT_THAT(Nearby, Eq(std::nullopt)) << Test;
    else
      EXPECT_EQ(Nearby, T.range()) << Test;
  }
}

TEST(FindImplementations, Inheritance) {
  llvm::StringRef Test = R"cpp(
    struct $0^Base {
      virtual void F$1^oo();
      void C$4^oncrete();
    };
    struct $0[[Child1]] : Base {
      void $1[[Fo$3^o]]() override;
      virtual void B$2^ar();
      void Concrete();  // No implementations for concrete methods.
    };
    struct Child2 : Child1 {
      void $3[[Foo]]() override;
      void $2[[Bar]]() override;
    };
    void FromReference() {
      $0^Base* B;
      B->Fo$1^o();
      B->C$4^oncrete();
      &Base::Fo$1^o;
      Child1 * C1;
      C1->B$2^ar();
      C1->Fo$3^o();
    }
    // CRTP should work.
    template<typename T>
    struct $5^TemplateBase {};
    struct $5[[Child3]] : public TemplateBase<Child3> {};

    // Local classes.
    void LocationFunction() {
      struct $0[[LocalClass1]] : Base {
        void $1[[Foo]]() override;
      };
      struct $6^LocalBase {
        virtual void $7^Bar();
      };
      struct $6[[LocalClass2]]: LocalBase {
        void $7[[Bar]]() override;
      };
    }
  )cpp";

  Annotations Code(Test);
  auto TU = TestTU::withCode(Code.code());
  auto AST = TU.build();
  auto Index = TU.index();
  for (StringRef Label : {"0", "1", "2", "3", "4", "5", "6", "7"}) {
    for (const auto &Point : Code.points(Label)) {
      EXPECT_THAT(findImplementations(AST, Point, Index.get()),
                  UnorderedPointwise(declRange(), Code.ranges(Label)))
          << Code.code() << " at " << Point << " for Label " << Label;
    }
  }
}

TEST(FindImplementations, InheritanceObjC) {
  llvm::StringRef Test = R"objc(
    @interface $base^Base
    - (void)fo$foo^o;
    @end
    @protocol Protocol
    - (void)$protocol^protocol;
    @end
    @interface $ChildDecl[[Child]] : Base <Protocol>
    - (void)concrete;
    - (void)$fooDecl[[foo]];
    @end
    @implementation $ChildDef[[Child]]
    - (void)concrete {}
    - (void)$fooDef[[foo]] {}
    - (void)$protocolDef[[protocol]] {}
    @end
  )objc";

  Annotations Code(Test);
  auto TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-xobjective-c++");
  auto AST = TU.build();
  auto Index = TU.index();
  EXPECT_THAT(findImplementations(AST, Code.point("base"), Index.get()),
              UnorderedElementsAre(sym("Child", Code.range("ChildDecl"),
                                       Code.range("ChildDef"))));
  EXPECT_THAT(findImplementations(AST, Code.point("foo"), Index.get()),
              UnorderedElementsAre(
                  sym("foo", Code.range("fooDecl"), Code.range("fooDef"))));
  EXPECT_THAT(findImplementations(AST, Code.point("protocol"), Index.get()),
              UnorderedElementsAre(sym("protocol", Code.range("protocolDef"),
                                       Code.range("protocolDef"))));
}

TEST(FindImplementations, CaptureDefinition) {
  llvm::StringRef Test = R"cpp(
    struct Base {
      virtual void F^oo();
    };
    struct Child1 : Base {
      void $Decl[[Foo]]() override;
    };
    struct Child2 : Base {
      void $Child2[[Foo]]() override;
    };
    void Child1::$Def[[Foo]]() { /* Definition */ }
  )cpp";
  Annotations Code(Test);
  auto TU = TestTU::withCode(Code.code());
  auto AST = TU.build();
  EXPECT_THAT(
      findImplementations(AST, Code.point(), TU.index().get()),
      UnorderedElementsAre(sym("Foo", Code.range("Decl"), Code.range("Def")),
                           sym("Foo", Code.range("Child2"), std::nullopt)))
      << Test;
}

TEST(FindType, All) {
  Annotations HeaderA(R"cpp(
    struct $Target[[Target]] { operator int() const; };
    struct Aggregate { Target a, b; };
    Target t;
    Target make();

    template <typename T> struct $smart_ptr[[smart_ptr]] {
      T& operator*();
      T* operator->();
      T* get();
    };
  )cpp");
  auto TU = TestTU::withHeaderCode(HeaderA.code());
  for (const llvm::StringRef Case : {
           "str^uct Target;",
           "T^arget x;",
           "Target ^x;",
           "a^uto x = Target{};",
           "namespace m { Target tgt; } auto x = m^::tgt;",
           "Target funcCall(); auto x = ^funcCall();",
           "Aggregate a = { {}, ^{} };",
           "Aggregate a = { ^.a=t, };",
           "struct X { Target a; X() : ^a() {} };",
           "^using T = Target; ^T foo();",
           "^template <int> Target foo();",
           "void x() { try {} ^catch(Target e) {} }",
           "void x() { ^throw t; }",
           "int x() { ^return t; }",
           "void x() { ^switch(t) {} }",
           "void x() { ^delete (Target*)nullptr; }",
           "Target& ^tref = t;",
           "void x() { ^if (t) {} }",
           "void x() { ^while (t) {} }",
           "void x() { ^do { } while (t); }",
           "void x() { ^make(); }",
           "void x(smart_ptr<Target> &t) { t.^get(); }",
           "^auto x = []() { return t; };",
           "Target* ^tptr = &t;",
           "Target ^tarray[3];",
       }) {
    Annotations A(Case);
    TU.Code = A.code().str();
    ParsedAST AST = TU.build();

    ASSERT_GT(A.points().size(), 0u) << Case;
    for (auto Pos : A.points())
      EXPECT_THAT(findType(AST, Pos, nullptr),
                  ElementsAre(
                    sym("Target", HeaderA.range("Target"), HeaderA.range("Target"))))
          << Case;
  }

  for (const llvm::StringRef Case : {
           "smart_ptr<Target> ^tsmart;",
       }) {
    Annotations A(Case);
    TU.Code = A.code().str();
    ParsedAST AST = TU.build();

    EXPECT_THAT(findType(AST, A.point(), nullptr),
                UnorderedElementsAre(
                  sym("Target", HeaderA.range("Target"), HeaderA.range("Target")),
                  sym("smart_ptr", HeaderA.range("smart_ptr"), HeaderA.range("smart_ptr"))
                ))
        << Case;
  }
}

TEST(FindType, Definition) {
  Annotations A(R"cpp(
    class $decl[[X]];
    X *^x;
    class $def[[X]] {};
  )cpp");
  auto TU = TestTU::withCode(A.code().str());
  ParsedAST AST = TU.build();

  EXPECT_THAT(findType(AST, A.point(), nullptr),
              ElementsAre(sym("X", A.range("decl"), A.range("def"))));
}

TEST(FindType, Concept) {
  // A concept has no templated declaration and no type: nothing is found (the
  // request used to crash).
  for (const llvm::StringRef Case : {
           "template <class T> concept ^Addable = true;",
           "template <class T> con^cept Addable = requires(T a) { a + a; };",
           "template <class T> concept Addable = true; template <Add^able T> void f(T);",
       }) {
    Annotations A(Case);
    auto TU = TestTU::withCode(A.code().str());
    TU.ExtraArgs = {"-std=c++20"};
    ParsedAST AST = TU.build();
    EXPECT_THAT(findType(AST, A.point(), nullptr), IsEmpty()) << Case;
  }
}

TEST(FindType, Index) {
  Annotations Def(R"cpp(
    // This definition is only available through the index.
    class [[X]] {};
  )cpp");
  TestTU DefTU = TestTU::withHeaderCode(Def.code());
  DefTU.HeaderFilename = "def.h";
  auto DefIdx = DefTU.index();

  Annotations A(R"cpp(
    class [[X]];
    X *^x;
  )cpp");
  auto TU = TestTU::withCode(A.code().str());
  ParsedAST AST = TU.build();

  EXPECT_THAT(findType(AST, A.point(), DefIdx.get()),
              ElementsAre(sym("X", A.range(), Def.range())));
}

TEST(DoExpressionNavigation, FindTypeDefinitionAndReferences) {
  Annotations Code(R"cpp(
    struct $Target[[Target]] {};
    Target t;
    Target use() {
      return do [$cap[[k]] = t] {
        Target $local[[local]] = k;
        do_return $ref[[lo^cal]];
      };
    }
  )cpp");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  // Go to definition of a body local used in do_return.
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), TU.index().get()),
              ElementsAre(sym("local", Code.range("local"), Code.range("local"))));
  // Find references of the body local.
  EXPECT_THAT(findReferences(AST, Code.point(), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("local")),
                                   rangeIs(Code.range("ref"))));
}

// P4380 token sequences: an interpolation and the name of a macro at its call
// site navigate like the code around them (#392).
TEST(TokenSequenceNavigation, InterpolationAndMacroName) {
  Annotations Code(R"cpp(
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
    consteval token_sequence f(int $count[[count]]) {
      return @@{ x = \($ref[[co$interp^unt]]) };
    }
    __macro $macro[[inc]](int x) { return @@{ (\(x) + 1) }; }
    int use() { return $use[[i$call^nc]]!(1); }
  )cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++2d");
  auto AST = TU.build();
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point("interp"), TU.index().get()),
      ElementsAre(sym("count", Code.range("count"), Code.range("count"))));
  EXPECT_THAT(findReferences(AST, Code.point("interp"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("count")),
                                   rangeIs(Code.range("ref"))));
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point("call"), TU.index().get()),
      ElementsAre(sym("inc", Code.range("macro"), Code.range("macro"))));
  EXPECT_THAT(findReferences(AST, Code.point("call"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("macro")),
                                   rangeIs(Code.range("use"))));
}

TEST(TokenSequenceNavigation, QuoteBodyReferences) {
  Annotations Code(R"cpp(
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
struct $pointdecl[[Point]] { int $xdecl[[x]]; };
int $decl[[helper]](int);
__macro ref_it() { return @@{$quote_ref[[$quote^helper]](1)}; }
__macro point_it() { return @@{$type_ref[[$type^Point]]{1}.$member_ref[[$member^x]]}; }
__macro decl_it() { return @@{int $made_ref[[$made^made]] = 0;}; }
int use() { return ref_it!(); }
int use2() { return ref_it!(); }
int use_point() { return point_it!(); }
int use_made() { decl_it!(); return $made_use[[made]]; }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto QuoteLoc = sourceLocationInMainFile(AST.getSourceManager(),
                                           Code.point("quote"));
  ASSERT_TRUE(static_cast<bool>(QuoteLoc));
  const auto *Resolution = AST.getQuoteTokenTable().lookup(
      *QuoteLoc, AST.getSourceManager());
  ASSERT_TRUE(Resolution);
  ASSERT_FALSE(Resolution->Ambiguous);
  EXPECT_EQ(Resolution->Expansions, 2u);
  ASSERT_EQ(Resolution->Targets.size(), 1u);
  EXPECT_EQ(Resolution->Targets.front().Decl->getName(), "helper");
  EXPECT_THAT(locateSymbolAt(AST, Code.point("quote"), TU.index().get()),
              ElementsAre(sym("helper", Code.range("decl"), std::nullopt)));
  EXPECT_THAT(findReferences(AST, Code.point("quote"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("decl")),
                                   rangeIs(Code.range("quote_ref"))));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("type"), TU.index().get()),
              ElementsAre(sym("Point", Code.range("pointdecl"),
                              Code.range("pointdecl"))));
  EXPECT_THAT(findReferences(AST, Code.point("type"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("pointdecl")),
                                   rangeIs(Code.range("type_ref"))));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("member"), TU.index().get()),
              ElementsAre(sym("x", Code.range("xdecl"), Code.range("xdecl"))));
  EXPECT_THAT(findReferences(AST, Code.point("member"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("xdecl")),
                                   rangeIs(Code.range("member_ref"))));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("made"), TU.index().get()),
              ElementsAre(sym("made", Code.range("made_ref"),
                              Code.range("made_ref"))));
  EXPECT_THAT(findReferences(AST, Code.point("made"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("made_ref")),
                                   rangeIs(Code.range("made_use"))));
}

TEST(TokenSequenceNavigation, QuoteBodyDisagreementIsUnresolved) {
  Annotations Code(R"cpp(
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
namespace n1 { int pick() { return 1; } }
namespace n2 { int pick() { return 2; } }
__macro pick_it() { return @@{$quote_ref[[$quote^pick]]()}; }
int p1() { using namespace n1; return pick_it!(); }
int p2() { using namespace n2; return pick_it!(); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto QuoteLoc = sourceLocationInMainFile(AST.getSourceManager(),
                                           Code.point("quote"));
  ASSERT_TRUE(static_cast<bool>(QuoteLoc));
  const auto *Resolution = AST.getQuoteTokenTable().lookup(
      *QuoteLoc, AST.getSourceManager());
  ASSERT_TRUE(Resolution);
  EXPECT_TRUE(Resolution->Ambiguous);
  EXPECT_EQ(Resolution->Expansions, 2u);
  EXPECT_THAT(locateSymbolAt(AST, Code.point("quote"), TU.index().get()),
              IsEmpty());
  EXPECT_THAT(findReferences(AST, Code.point("quote"), 0, nullptr).References,
              IsEmpty());
}

TEST(TokenSequenceNavigation, QuoteBodyDisagreementAcrossTemplateInstances) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence { public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
};
}
using std::meta::token_sequence;
namespace left { struct T {}; int helper(T); }
namespace right { struct T {}; int helper(T); }
__macro invoke(token_sequence arg) { return @@{ $quoted_ref[[$quoted^helper]](\(arg)) }; }
template <class T> int use(T value) { return invoke!(value); }
int left_use() { return use(left::T{}); }
int right_use() { return use(right::T{}); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point("quoted"), TU.index().get()),
              IsEmpty());
  EXPECT_THAT(findReferences(AST, Code.point("quoted"), 0, nullptr).References,
              IsEmpty());
}

TEST(TokenSequenceNavigation, QuoteBodyTokensFromAppendedSequences) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence { public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
};
}
using std::meta::token_sequence;
namespace $util_decl[[util]] { int $helper_decl[[helper]](int value) { return value; } }
__macro append() {
  token_sequence s = @@{ $first_ref[[$first^util]]::};
  s += @@{ $second_ref[[$second^helper]](1) };
  return s;
}
int use() { return append!(); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto QuoteLoc = sourceLocationInMainFile(AST.getSourceManager(),
                                           Code.point("first"));
  ASSERT_TRUE(static_cast<bool>(QuoteLoc));
  const auto *Resolution = AST.getQuoteTokenTable().lookup(
      *QuoteLoc, AST.getSourceManager());
  ASSERT_TRUE(Resolution);
  EXPECT_FALSE(Resolution->Ambiguous);
  EXPECT_EQ(Resolution->Expansions, 1u);
  EXPECT_THAT(locateSymbolAt(AST, Code.point("first"), TU.index().get()),
              ElementsAre(sym("util", Code.range("util_decl"),
                              std::nullopt)));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("second"), TU.index().get()),
              ElementsAre(sym("helper", Code.range("helper_decl"),
                              Code.range("helper_decl"))));
}

TEST(TokenSequenceNavigation, QuoteTokensReturnedByConstevalHelper) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence { public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
};
}

using std::meta::token_sequence;
int $helper_decl[[helper]](int value) { return value; }
consteval token_sequence make_tokens() { return @@{ $quoted_ref[[$quoted^helper]](1) }; }
__macro expand() { return make_tokens(); }
int use() { return expand!(); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point("quoted"), TU.index().get()),
              ElementsAre(sym("helper", Code.range("helper_decl"),
                              Code.range("helper_decl"))));
}

TEST(TokenSequenceNavigation, QuoteBodyDefinitionInHeaderMainFile) {
  Annotations Code(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence { public:
  constexpr token_sequence() noexcept = default;
  friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
  friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
};
}
using std::meta::token_sequence;
int $helper_decl[[helper]](int value) { return value; }
__macro call() { return @@{ $quote_ref[[$quote^helper]](1) }; }
int use() { return call!(); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.Filename = "quote.h";
  TU.ExtraArgs.push_back("-std=c++29");
  TU.ExtraArgs.push_back("-xobjective-c++-header");
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point("quote"), TU.index().get()),
              ElementsAre(sym("helper", Code.range("helper_decl"),
                              Code.range("helper_decl"))));
}

TEST(TokenSequenceNavigation, DeclMacroRawArgumentDefinition) {
  Annotations Code(R"cpp(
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
__macro mk_struct(token_sequence name) {
  return @@{ struct \(name) { \(name)() = default; int x; }; };
}
__macro mk_var(token_sequence name) { return @@{ int \(name) = 1; }; }
__macro mk_ns(token_sequence name) {
  return @@{ namespace \(name) { int y = 2; } };
}
__macro mk_field(token_sequence name) {
  return @@{ struct holder { int \(name); }; };
}
__macro ex(token_sequence t) { return @@{ \(t) + 1 }; }
__macro mk_typed(token_sequence name, token_sequence type) {
  return @@{ struct typed_holder { \(type) \(name) = 3; }; };
}
declare_it!($arg[[z^z]]);
mk_struct!($aa[[a$aap^a]]);
mk_var!($bb[[b$bbp^b]]);
mk_ns!($cc[[c$ccp^c]]);
mk_field!($dd[[d$ddp^d]]);
mk_typed!($ff[[f$ffp^f]], int);
int use_zz() { return zz; }
int use_a() { aa a{}; return a.x + bb + cc::y + holder{}.dd + ex!(bb); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Index = TU.index();
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), Index.get()),
              ElementsAre(sym("zz", Code.range("arg"), Code.range("arg"))));
  // A class, a namespace and a field a declaration macro makes are found at
  // the user's token that names them, as the variable is (#570).
  EXPECT_THAT(locateSymbolAt(AST, Code.point("aap"), Index.get()),
              ElementsAre(sym("aa", Code.range("aa"), Code.range("aa"))));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("bbp"), Index.get()),
              ElementsAre(sym("bb", Code.range("bb"), Code.range("bb"))));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("ccp"), Index.get()),
              ElementsAre(sym("cc", Code.range("cc"), std::nullopt)));
  EXPECT_THAT(locateSymbolAt(AST, Code.point("ddp"), Index.get()),
              ElementsAre(sym("dd", Code.range("dd"), Code.range("dd"))));
  // A field whose other tokens are the user's too, written after its name.
  EXPECT_THAT(locateSymbolAt(AST, Code.point("ffp"), Index.get()),
              ElementsAre(sym("ff", Code.range("ff"), Code.range("ff"))));
}

// A user's token that a declaration macro uses inside the declarations it
// makes is a reference to what it names (#570).
TEST(TokenSequenceNavigation, DeclMacroRawArgumentUseInExpansion) {
  Annotations Code(R"cpp(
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
__macro mk_struct(token_sequence name) {
  return @@{ struct \(name) { \(name)() = default; int x; }; };
}
__macro mk_user(token_sequence name) {
  return @@{ int user_size = sizeof(\(name)); };
}
mk_struct!($aa[[aa]]);
mk_user!(a^a);
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), TU.index().get()),
              ElementsAre(sym("aa", Code.range("aa"), Code.range("aa"))));
}

TEST(TokenSequenceNavigation, DeclMacroRawArgumentReferences) {
  Annotations Code(R"cpp(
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
declare_it!($arg[[z^z]]);
int use_zz() { return $use[[zz]]; }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  EXPECT_THAT(findReferences(AST, Code.point(), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("arg")),
                                   rangeIs(Code.range("use"))));
}

// K3: a macro says what a token of its arguments means (mx::__refers_to).
constexpr llvm::StringLiteral MacroReferenceCode = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int $tdecl[[tar$decl^get]] = 1; struct widget {}; }
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); return @@{ 0 }; }
__macro ref_bad(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
int a = ref!($ok[[tar$okp^get]]);
int b = ref_bad!($bad[[wid$badp^get]]); // error-ok
)cpp";

TEST(TokenSequenceNavigation, MacroReferenceDefinition) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(MacroReferenceCode);
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point("okp"), nullptr),
      ElementsAre(sym("target", Code.range("tdecl"), Code.range("tdecl"))));
  // Right after the token, as for a C++ name (the token on the left counts
  // when the one on the right does not resolve).
  EXPECT_THAT(
      locateSymbolAt(AST, Code.range("ok").end, nullptr),
      ElementsAre(sym("target", Code.range("tdecl"), Code.range("tdecl"))));
}

TEST(TokenSequenceNavigation, MacroReferenceReferences) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(MacroReferenceCode);
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  // At the declaration no record covers the cursor: the AST path adds the
  // records that refer to the declaration, for a caller that shows them.
  EXPECT_THAT(findReferences(AST, Code.point("decl"), 0, nullptr,
                             /*AddContext=*/false, /*IncludeDocLinks=*/false,
                             /*IncludeMacroRecords=*/true)
                  .References,
              UnorderedElementsAre(rangeIs(Code.range("tdecl")),
                                   rangeIs(Code.range("ok"))));
  // A caller that edits at the references (a refactoring) does not get them.
  EXPECT_THAT(findReferences(AST, Code.point("decl"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("tdecl"))));
}

TEST(TokenSequenceNavigation, MacroReferenceReferencesFromCppUse) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Asked at a C++ use of the entity, the references list the token that a
  // macro says means it, for a caller that shows them; a caller that edits
  // at the references does not get the token. (The macro names the
  // enumerator without spelling it.)
  Annotations Code(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
enum Color { $decl[[red]], green };
__macro paint(token_sequence ts) {
  (void)mx::__refers_to(ts[0], std::meta::enumerators_of(@@Color)[0]);
  return @@{ 0 };
}
int a = paint!($rec[[red]]);
int b = $use[[r$usep^ed]];
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  EXPECT_THAT(AST.getDiagnostics(), IsEmpty());
  EXPECT_THAT(findReferences(AST, Code.point("usep"), 0, nullptr,
                             /*AddContext=*/false, /*IncludeDocLinks=*/false,
                             /*IncludeMacroRecords=*/true)
                  .References,
              UnorderedElementsAre(rangeIs(Code.range("decl")),
                                   rangeIs(Code.range("rec")),
                                   rangeIs(Code.range("use"))));
  EXPECT_THAT(findReferences(AST, Code.point("usep"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("decl")),
                                   rangeIs(Code.range("use"))));
}

TEST(TokenSequenceNavigation, MacroReferenceHighlights) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(MacroReferenceCode);
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  auto RangeIs = [](const Range &R) {
    return ::testing::Field(&DocumentHighlight::range, R);
  };
  EXPECT_THAT(findDocumentHighlights(AST, Code.point("okp")),
              UnorderedElementsAre(RangeIs(Code.range("tdecl")),
                                   RangeIs(Code.range("ok"))));
  EXPECT_THAT(findDocumentHighlights(AST, Code.point("decl")),
              UnorderedElementsAre(RangeIs(Code.range("tdecl")),
                                   RangeIs(Code.range("ok"))));
  EXPECT_THAT(findDocumentHighlights(AST, Code.range("ok").end),
              UnorderedElementsAre(RangeIs(Code.range("tdecl")),
                                   RangeIs(Code.range("ok"))));
}

TEST(TokenSequenceNavigation, MacroReferenceTemplate) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The record names the template; clangd's targets are the templated
  // declaration.
  Annotations Code(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { template <class T> struct $decl[[b$declp^ox]] {}; }
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::box); return @@{ 0 }; }
int a = ref!($rec[[b$recp^ox]]);
lib::$use[[box]]<int> u;
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point("recp"), nullptr),
              ElementsAre(sym("box", Code.range("decl"), Code.range("decl"))));
  for (llvm::StringRef Point : {"declp", "recp"}) {
    SCOPED_TRACE(Point);
    EXPECT_THAT(findReferences(AST, Code.point(Point), 0, nullptr,
                               /*AddContext=*/false, /*IncludeDocLinks=*/false,
                               /*IncludeMacroRecords=*/true)
                    .References,
                UnorderedElementsAre(rangeIs(Code.range("decl")),
                                     rangeIs(Code.range("use")),
                                     rangeIs(Code.range("rec"))));
  }
}

TEST(TokenSequenceNavigation, MacroReferenceSpecialization) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A record that names an implicit instantiation means its pattern, as
  // clangd's targets do. An explicit specialization stays itself.
  Annotations Code(R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib {
template <class T> struct $decl[[b$declp^ox]] {};
template <> struct $exdecl[[box]]<char> {};
}
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::box<int>); return @@{ 0 }; }
__macro ref_char(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::box<char>); return @@{ 0 }; }
int a = ref!($rec[[b$recp^x]]);
int c = ref_char!(c$charp^x);
lib::$use[[b$usep^ox]]<int> u;
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  auto AST = TU.build();
  EXPECT_THAT(locateSymbolAt(AST, Code.point("recp"), nullptr),
              ElementsAre(sym("box", Code.range("decl"), Code.range("decl"))));
  for (llvm::StringRef Point : {"declp", "usep", "recp"}) {
    SCOPED_TRACE(Point);
    EXPECT_THAT(findReferences(AST, Code.point(Point), 0, nullptr,
                               /*AddContext=*/false, /*IncludeDocLinks=*/false,
                               /*IncludeMacroRecords=*/true)
                    .References,
                UnorderedElementsAre(rangeIs(Code.range("decl")),
                                     rangeIs(Code.range("use")),
                                     rangeIs(Code.range("rec"))));
  }
  auto RangeIs = [](const Range &R) {
    return ::testing::Field(&DocumentHighlight::range, R);
  };
  for (llvm::StringRef Point : {"usep", "recp"}) {
    SCOPED_TRACE(Point);
    EXPECT_THAT(findDocumentHighlights(AST, Code.point(Point)),
                UnorderedElementsAre(RangeIs(Code.range("decl")),
                                     RangeIs(Code.range("use")),
                                     RangeIs(Code.range("rec"))));
  }
  EXPECT_THAT(locateSymbolAt(AST, Code.point("charp"), nullptr),
              ElementsAre(sym("box<char>", Code.range("exdecl"),
                              Code.range("exdecl"))));
}

// K4: a macro says that a token of its arguments uses the DSL-local name
// another token defines (mx::__link).
constexpr llvm::StringLiteral MacroLinkPrelude = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int $tdecl[[target]] = 1; }
#define ID(x) (x)
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro lnk_ref(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::target); (void)mx::__refers_to(ts[1], @@lib::target);
  (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro vars(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ int \(ts[0]) = 1; }; }
)cpp";

ParsedAST macroLinkAST(const Annotations &Code) {
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  return TU.build();
}

DocumentHighlight highlight(const Range &R, DocumentHighlightKind Kind) {
  DocumentHighlight DH;
  DH.range = R;
  DH.kind = Kind;
  return DH;
}

TEST(TokenSequenceNavigation, MacroLinkDefinition) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code((MacroLinkPrelude + R"cpp(
int a = lnk!($def[[name]] na^me);
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  auto Results = locateSymbolAt(AST, Code.point(), nullptr);
  EXPECT_THAT(Results,
              ElementsAre(sym("name", Code.range("def"), Code.range("def"))));
  ASSERT_EQ(Results.size(), 1u);
  // A DSL-local name is no C++ symbol.
  EXPECT_FALSE(Results[0].ID);
  EXPECT_THAT(Results[0].PreferredDeclaration,
              FileRange(testPath("TestTU.cpp"), Code.range("def")));
}

TEST(TokenSequenceNavigation, MacroLinkDefinitionAtDefinition) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // At the definition, the definition itself: SelectionTree never guesses.
  Annotations Code((MacroLinkPrelude + R"cpp(
int a = lnk!($def[[na^me]] name);
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), nullptr),
              ElementsAre(sym("name", Code.range("def"), Code.range("def"))));
}

TEST(TokenSequenceNavigation, MacroLinkDefinitionAtTokenEnd) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code((MacroLinkPrelude + R"cpp(
int a = lnk!($def[[name]] name^);
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), nullptr),
              ElementsAre(sym("name", Code.range("def"), Code.range("def"))));
}

TEST(TokenSequenceNavigation, MacroLinkThroughPPArgument) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code((MacroLinkPrelude + R"cpp(
int b = ID(lnk!($def[[name]] na^me));
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), nullptr),
              ElementsAre(sym("name", Code.range("def"), Code.range("def"))));
}

TEST(TokenSequenceNavigation, MacroLinkHighlights) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code((MacroLinkPrelude + R"cpp(
int a = lnk!([[na$first^me]] [[na$second^me]]);
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  for (llvm::StringRef Point : {"first", "second"}) {
    SCOPED_TRACE(Point);
    EXPECT_THAT(findDocumentHighlights(AST, Code.point(Point)),
                highlightsFrom(Code));
  }
}

TEST(TokenSequenceNavigation, MacroLinkBeatsReference) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Both tokens have a reference record to lib::target (K3), and the second
  // is linked to the first (K4). K4 decides go-to-definition and highlights
  // at the use; hover is K3's.
  Annotations Code((MacroLinkPrelude + R"cpp(
int c = lnk_ref!($def[[tar$defp^get]] $use[[tar$usep^get]]);
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  EXPECT_THAT(locateSymbolAt(AST, Code.point("usep"), nullptr),
              ElementsAre(sym("target", Code.range("def"), Code.range("def"))));
  EXPECT_THAT(
      locateSymbolAt(AST, Code.point("defp"), nullptr),
      ElementsAre(sym("target", Code.range("tdecl"), Code.range("tdecl"))));
  EXPECT_THAT(findDocumentHighlights(AST, Code.point("usep")),
              UnorderedElementsAre(
                  highlight(Code.range("def"), DocumentHighlightKind::Text),
                  highlight(Code.range("use"), DocumentHighlightKind::Text)));
  auto HI = getHover(AST, Code.point("usep"), format::getLLVMStyle(), nullptr);
  ASSERT_TRUE(HI);
  EXPECT_EQ(HI->Name, "target");
}

TEST(TokenSequenceNavigation, MacroLinkDisagree) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Two expansions link the use to different definitions: nothing is served.
  Annotations Code((MacroLinkPrelude + R"cpp(
__macro dep_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
  (void)mx::__link(ts[2], two ? ts[1] : ts[0]);
  if (two)
    (void)mx::__error(ts[0], "two refused");
  return @@{ 1 };
}
template <int N> int pick_link() { return dep_link!(N, a b ^a); }
int p1 = pick_link<1>();
int p2 = pick_link<2>(); // error-ok
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  auto Loc = sourceLocationInMainFile(AST.getSourceManager(), Code.point());
  ASSERT_TRUE(static_cast<bool>(Loc));
  EXPECT_TRUE(AST.getMacroRecordTable().linksDisagree(*Loc, AST.getTokens()));
  EXPECT_THAT(locateSymbolAt(AST, Code.point(), nullptr), IsEmpty());
  EXPECT_THAT(findDocumentHighlights(AST, Code.point()), IsEmpty());
}

TEST(TokenSequenceNavigation, MacroLinkAgreeingExpansions) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Two delivered expansions link the use to one definition: the link is
  // served. A template instantiated twice, and an invocation that a
  // preprocessor macro uses twice.
  Annotations Code((MacroLinkPrelude + R"cpp(
#define TWICE(x) ((x) + (x))
__macro agree_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  (void)mx::__link(ts[2], ts[0]);
  return @@{ 1 };
}
template <int N> int pick_link() { return agree_link!(N, $def[[a]] b $use[[a]]); }
int p1 = pick_link<1>();
int p2 = pick_link<2>();
int t = TWICE(lnk!($tdef[[a]] $tuse[[a]]));
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  for (auto [Use, Def] : {std::pair{"use", "def"}, std::pair{"tuse", "tdef"}}) {
    SCOPED_TRACE(Use);
    EXPECT_THAT(locateSymbolAt(AST, Code.range(Use).start, nullptr),
                ElementsAre(sym("a", Code.range(Def), Code.range(Def))));
    EXPECT_THAT(findDocumentHighlights(AST, Code.range(Use).start),
                UnorderedElementsAre(
                    highlight(Code.range(Def), DocumentHighlightKind::Text),
                    highlight(Code.range(Use), DocumentHighlightKind::Text)));
  }
}

TEST(TokenSequenceNavigation, MacroLinkJoinedHighlights) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The link's definition declares a variable: a linked use and a C++ use
  // highlight the same set, with the declaration path's kinds. Those are the
  // kinds the AST path gave at `cpp` before link records: Text for the
  // declaration (its roles are declaration and definition, never write),
  // Read for the C++ use.
  Annotations Code((MacroLinkPrelude + R"cpp(
vars!($decl[[z$declp^z]] $use[[z$usep^z]]);
int other = $cpp[[z$cppp^z]];
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  for (llvm::StringRef Point : {"usep", "cppp", "declp"}) {
    SCOPED_TRACE(Point);
    EXPECT_THAT(
        findDocumentHighlights(AST, Code.point(Point)),
        UnorderedElementsAre(
            highlight(Code.range("decl"), DocumentHighlightKind::Text),
            highlight(Code.range("use"), DocumentHighlightKind::Text),
            highlight(Code.range("cpp"), DocumentHighlightKind::Read)));
  }
  EXPECT_THAT(locateSymbolAt(AST, Code.point("usep"), nullptr),
              ElementsAre(sym("zz", Code.range("decl"), Code.range("decl"))));
}

TEST(TokenSequenceNavigation, MacroLinkedDeclaration) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The C++ declaration a link definition names: a reference record with
  // rename_through; none for one without it (K3 beats an anchor); the
  // declaration whose name the token is; none for a token that names none.
  Annotations Code((MacroLinkPrelude + R"cpp(
__macro lnk_rt(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::target, true); (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int a = lnk_rt!($rt[[target]] target);
int b = lnk_ref!($ref[[target]] target);
vars!($var[[zz]] zz);
int c = lnk!($none[[zz]] zz);
)cpp").str());
  ParsedAST AST = macroLinkAST(Code);
  const SourceManager &SM = AST.getSourceManager();
  auto At = [&](llvm::StringRef Name) {
    auto Loc = sourceLocationInMainFile(SM, Code.range(Name).start);
    EXPECT_TRUE(static_cast<bool>(Loc)) << Name;
    return Loc ? *Loc : SourceLocation();
  };
  EXPECT_EQ(linkedDeclaration(AST, At("rt")), &findDecl(AST, "lib::target"));
  EXPECT_EQ(linkedDeclaration(AST, At("ref")), nullptr);
  EXPECT_EQ(linkedDeclaration(AST, At("var")), &findDecl(AST, "zz"));
  EXPECT_EQ(linkedDeclaration(AST, At("none")), nullptr);
}

TEST(DoExpressionNavigation, GoToTypeOfDoReturn) {
  Annotations HeaderA(R"cpp(
    struct $Target[[Target]] {};
    Target t;
  )cpp");
  auto TU = TestTU::withHeaderCode(HeaderA.code());
  TU.ExtraArgs.push_back("-std=c++29");
  for (const llvm::StringRef Case : {
           "Target f() { return do { ^do_return t; }; }",
           "auto x = ^do { do_return t; };",
       }) {
    Annotations A(Case);
    TU.Code = A.code().str();
    ParsedAST AST = TU.build();
    EXPECT_THAT(findType(AST, A.point(), nullptr),
                ElementsAre(sym("Target", HeaderA.range("Target"),
                                HeaderA.range("Target"))))
        << Case;
  }
}

void checkFindRefs(llvm::StringRef Test, bool UseIndex = false) {
  Annotations T(Test);
  auto TU = TestTU::withCode(T.code());
  TU.ExtraArgs.push_back("-std=c++20");
  TU.ExtraArgs.push_back("-xobjective-c++");

  auto AST = TU.build();
  std::vector<Matcher<ReferencesResult::Reference>> ExpectedLocations;
  for (const auto &[R, Context] : T.rangesWithPayload())
    ExpectedLocations.push_back(
        AllOf(rangeIs(R), containerIs(Context), attrsAre(0u)));
  // $def is actually shorthand for both definition and declaration.
  // If we have cases that are definition-only, we should change this.
  for (const auto &[R, Context] : T.rangesWithPayload("def"))
    ExpectedLocations.push_back(AllOf(rangeIs(R), containerIs(Context),
                                      attrsAre(ReferencesResult::Definition |
                                               ReferencesResult::Declaration)));
  for (const auto &[R, Context] : T.rangesWithPayload("decl"))
    ExpectedLocations.push_back(AllOf(rangeIs(R), containerIs(Context),
                                      attrsAre(ReferencesResult::Declaration)));
  for (const auto &[R, Context] : T.rangesWithPayload("overridedecl"))
    ExpectedLocations.push_back(AllOf(
        rangeIs(R), containerIs(Context),
        attrsAre(ReferencesResult::Declaration | ReferencesResult::Override)));
  for (const auto &[R, Context] : T.rangesWithPayload("overridedef"))
    ExpectedLocations.push_back(AllOf(rangeIs(R), containerIs(Context),
                                      attrsAre(ReferencesResult::Declaration |
                                               ReferencesResult::Definition |
                                               ReferencesResult::Override)));
  for (const auto &P : T.points()) {
    EXPECT_THAT(findReferences(AST, P, 0, UseIndex ? TU.index().get() : nullptr,
                               /*AddContext*/ true)
                    .References,
                UnorderedElementsAreArray(ExpectedLocations))
        << "Failed for Refs at " << P << "\n"
        << Test;
  }
}

TEST(FindReferences, WithinAST) {
  const char *Tests[] = {
      R"cpp(// Local variable
        int main() {
          int $def(main)[[foo]];
          $(main)[[^foo]] = 2;
          int test1 = $(main)[[foo]];
        }
      )cpp",

      R"cpp(// Struct
        namespace ns1 {
        struct $def(ns1)[[Foo]] {};
        } // namespace ns1
        int main() {
          ns1::$(main)[[Fo^o]]* Params;
        }
      )cpp",

      R"cpp(// Forward declaration
        class $decl[[Foo]];
        class $def[[Foo]] {};
        int main() {
          $(main)[[Fo^o]] foo;
        }
      )cpp",

      R"cpp(// Function
        int $def[[foo]](int) { return 0; }
        int main() {
          auto *X = &$(main)[[^foo]];
          $(main)[[foo]](42);
        }
      )cpp",

      R"cpp(// Field
        struct Foo {
          int $def(Foo)[[foo]];
          Foo() : $(Foo::Foo)[[foo]](0) {}
        };
        int main() {
          Foo f;
          f.$(main)[[f^oo]] = 1;
        }
      )cpp",

      R"cpp(// Method call
        struct Foo { int $decl(Foo)[[foo]](); };
        int Foo::$def(Foo)[[foo]]() { return 0; }
        int main() {
          Foo f;
          f.$(main)[[^foo]]();
        }
      )cpp",

      R"cpp(// Constructor
        struct Foo {
          $decl(Foo)[[F^oo]](int);
        };
        void foo() {
          Foo f = $(foo)[[Foo]](42);
        }
      )cpp",

      R"cpp(// Typedef
        typedef int $def[[Foo]];
        int main() {
          $(main)[[^Foo]] bar;
        }
      )cpp",

      R"cpp(// Namespace
        namespace $decl[[ns]] { // FIXME: def?
        struct Foo {};
        } // namespace ns
        int main() { $(main)[[^ns]]::Foo foo; }
      )cpp",

      R"cpp(// Macros
        #define TYPE(X) X
        #define FOO Foo
        #define CAT(X, Y) X##Y
        class $def[[Fo^o]] {};
        void test() {
          TYPE($(test)[[Foo]]) foo;
          $(test)[[FOO]] foo2;
          TYPE(TYPE($(test)[[Foo]])) foo3;
          $(test)[[CAT]](Fo, o) foo4;
        }
      )cpp",

      R"cpp(// Macros
        #define $def[[MA^CRO]](X) (X+1)
        void test() {
          int x = $[[MACRO]]($[[MACRO]](1));
        }
      )cpp",

      R"cpp(// Macro outside preamble
        int breakPreamble;
        #define $def[[MA^CRO]](X) (X+1)
        void test() {
          int x = $[[MACRO]]($[[MACRO]](1));
        }
      )cpp",

      R"cpp(
        int $def[[v^ar]] = 0;
        void foo(int s = $(foo)[[var]]);
      )cpp",

      R"cpp(
       template <typename T>
       class $def[[Fo^o]] {};
       void func($(func)[[Foo]]<int>);
      )cpp",

      R"cpp(
       template <typename T>
       class $def[[Foo]] {};
       void func($(func)[[Fo^o]]<int>);
      )cpp",
      R"cpp(// Not touching any identifiers.
        struct Foo {
          $def(Foo)[[~]]Foo() {};
        };
        void foo() {
          Foo f;
          f.$(foo)[[^~]]Foo();
        }
      )cpp",
      R"cpp(// Lambda capture initializer
        void foo() {
          int $def(foo)[[w^aldo]] = 42;
          auto lambda = [x = $(foo)[[waldo]]](){};
        }
      )cpp",
      R"cpp(// Renaming alias
        template <typename> class Vector {};
        using $def[[^X]] = Vector<int>;
        $(x1)[[X]] x1;
        Vector<int> x2;
        Vector<double> y;
      )cpp",
      R"cpp(// Dependent code
        template <typename T> void $decl[[foo]](T t);
        template <typename T> void bar(T t) { $(bar)[[foo]](t); } // foo in bar is uninstantiated.
        void baz(int x) { $(baz)[[f^oo]](x); }
      )cpp",
      R"cpp(
        namespace ns {
        struct S{};
        void $decl(ns)[[foo]](S s);
        } // namespace ns
        template <typename T> void foo(T t);
        // FIXME: Maybe report this foo as a ref to ns::foo (because of ADL)
        // when bar<ns::S> is instantiated?
        template <typename T> void bar(T t) { foo(t); }
        void baz(int x) {
          ns::S s;
          bar<ns::S>(s);
          $(baz)[[f^oo]](s);
        }
      )cpp",
      R"cpp(// unresolved member expression
        struct Foo {
          template <typename T> void $decl(Foo)[[b^ar]](T t);
        };
        template <typename T> void test(Foo F, T t) {
          F.$(test)[[bar]](t);
        }
      )cpp",

      // Enum base
      R"cpp(
        typedef int $def[[MyTypeD^ef]];
        enum MyEnum : $(MyEnum)[[MyTy^peDef]] { };
      )cpp",
      R"cpp(
        typedef int $def[[MyType^Def]];
        enum MyEnum : $(MyEnum)[[MyTypeD^ef]];
      )cpp",
      R"cpp(
        using $def[[MyTypeD^ef]] = int;
        enum MyEnum : $(MyEnum)[[MyTy^peDef]] { };
      )cpp",
      // UDL
      R"cpp(
        bool $decl[[operator]]"" _u^dl(unsigned long long value);
        bool x = $(x)[[1_udl]];
      )cpp",
      R"cpp(
        struct S {
        public:
          static void $decl(S)[[operator]] delete(void *);
          static void deleteObject(S *S) {
            $(S::deleteObject)[[de^lete]] S;
          }
        };
      )cpp",
      // Array designators
      R"cpp(
        const int $def[[F^oo]] = 0;
        int Bar[] = {
          [$(Bar)[[F^oo]]...$(Bar)[[Fo^o]] + 1] = 0,
          [$(Bar)[[^Foo]] + 2] = 1
        };
      )cpp"};
  for (const char *Test : Tests)
    checkFindRefs(Test);
}

TEST(FindReferences, PatternMatching) {
  // The variables a pattern declares (P2688): a use finds the declaration in
  // the pattern and the other uses, from every pattern kind.
  const char *Tests[] = {
      R"cpp(// declaration pattern with a guard
        int f(int x) {
          return match (x) {
            case 0 => 1;
            case auto $def(f)[[y]] if ($(f)[[y]] > 5) => $(f)[[^y]];
            case _ => 2;
          };
        }
      )cpp",
      R"cpp(// decomposition pattern in a pattern condition
        struct P { int a, b; };
        int f(P p) {
          if (case [0, auto $def(f)[[b]]] = p)
            return $(f)[[^b]];
          return 0;
        }
      )cpp",
      R"cpp(// the subject is referenced from the match
        int f(int $def(f)[[sub]]) {
          return match ($(f)[[^sub]]) { case 0 => 1; case _ => $(f)[[sub]]; };
        }
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++2d");
    auto AST = TU.build();
    ASSERT_TRUE(AST.getDiagnostics().empty()) << Test;
    std::vector<Matcher<ReferencesResult::Reference>> Expected;
    for (const auto &[R, Context] : T.rangesWithPayload())
      Expected.push_back(AllOf(rangeIs(R), containerIs(Context), attrsAre(0u)));
    for (const auto &[R, Context] : T.rangesWithPayload("def"))
      Expected.push_back(AllOf(rangeIs(R), containerIs(Context),
                               attrsAre(ReferencesResult::Definition |
                                        ReferencesResult::Declaration)));
    for (const auto &P : T.points())
      EXPECT_THAT(findReferences(AST, P, 0, nullptr, /*AddContext*/ true)
                      .References,
                  UnorderedElementsAreArray(Expected))
          << Test;
  }
}

TEST(LocateSymbol, PatternMatching) {
  struct {
    const char *Code;
    const char *Name;
  } Tests[] = {
      {R"cpp(
        int f(int x) {
          return match (x) { case auto [[y]] if (y > 5) => ^y; case _ => 0; };
        }
      )cpp",
       "y"},
      {R"cpp(
        struct P { int a, b; };
        int f(P p) {
          if (case [auto [[a]], 1] = p) return ^a;
          return 0;
        }
      )cpp",
       "a"},
  };
  for (const auto &Test : Tests) {
    Annotations T(Test.Code);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++2d");
    auto AST = TU.build();
    ASSERT_TRUE(AST.getDiagnostics().empty()) << Test.Code;
    EXPECT_THAT(locateSymbolAt(AST, T.point()),
                ElementsAre(sym(Test.Name, T.range(), T.range())))
        << Test.Code;
  }
}

TEST(FindReferences, ConceptsWithinAST) {
  constexpr llvm::StringLiteral Code = R"cpp(
    template <class T>
    concept $def[[IsSmal^l]] = sizeof(T) <= 8;

    template <class T>
    concept IsSmallPtr = requires(T x) {
      { *x } -> $(IsSmallPtr)[[IsSmal^l]];
    };

    $(i)[[IsSmall]] auto i = 'c';
    template<$(foo)[[IsSmal^l]] U> void foo();
    template<class U> void bar() requires $(bar)[[IsSmal^l]]<U>;
    template<class U> requires $(baz)[[IsSmal^l]]<U> void baz();
    static_assert([[IsSma^ll]]<char>);
  )cpp";
  checkFindRefs(Code);
}

TEST(FindReferences, ConceptReq) {
  constexpr llvm::StringLiteral Code = R"cpp(
    template <class T>
    concept $def[[IsSmal^l]] = sizeof(T) <= 8;

    template <class T>
    concept IsSmallPtr = requires(T x) {
      { *x } -> $(IsSmallPtr)[[IsSmal^l]];
    };
  )cpp";
  checkFindRefs(Code);
}

TEST(FindReferences, RequiresExprParameters) {
  constexpr llvm::StringLiteral Code = R"cpp(
    template <class T>
    concept IsSmall = sizeof(T) <= 8;

    template <class T>
    concept IsSmallPtr = requires(T $def[[^x]]) {
      { *$(IsSmallPtr)[[^x]] } -> IsSmall;
    };
  )cpp";
  checkFindRefs(Code);
}

TEST(FindReferences, IncludeOverrides) {
  llvm::StringRef Test =
      R"cpp(
        class Base {
        public:
          virtu^al void $decl(Base)[[f^unc]]() ^= ^0;
        };
        class Derived : public Base {
        public:
          void $overridedecl(Derived::func)[[func]]() override;
        };
        void Derived::$overridedef[[func]]() {}
        class Derived2 : public Base {
          void $overridedef(Derived2::func)[[func]]() override {}
        };
        void test(Derived* D, Base* B) {
          D->func();  // No references to the overrides.
          B->$(test)[[func]]();
        })cpp";
  checkFindRefs(Test, /*UseIndex=*/true);
}

TEST(FindReferences, IncludeOverridesObjC) {
  llvm::StringRef Test =
      R"objc(
        @interface Base
        - (void)$decl(Base)[[f^unc]];
        @end
        @interface Derived : Base
        - (void)$overridedecl(Derived::func)[[func]];
        @end
        @implementation Derived
        - (void)$overridedef[[func]] {}
        @end
        void test(Derived *derived, Base *base) {
          [derived func];  // No references to the overrides.
          [base $(test)[[func]]];
        })objc";
  checkFindRefs(Test, /*UseIndex=*/true);
}

TEST(FindReferences, RefsToBaseMethod) {
  llvm::StringRef Test =
      R"cpp(
        class BaseBase {
        public:
          virtual void $(BaseBase)[[func]]();
        };
        class Base : public BaseBase {
        public:
          void $(Base)[[func]]() override;
        };
        class Derived : public Base {
        public:
          void $decl(Derived)[[fu^nc]]() over^ride;
        };
        void test(BaseBase* BB, Base* B, Derived* D) {
          // refs to overridden methods in complete type hierarchy are reported.
          BB->$(test)[[func]]();
          B->$(test)[[func]]();
          D->$(test)[[fu^nc]]();
        })cpp";
  checkFindRefs(Test, /*UseIndex=*/true);
}

TEST(FindReferences, RefsToBaseMethodObjC) {
  llvm::StringRef Test =
      R"objc(
        @interface BaseBase
        - (void)$(BaseBase)[[func]];
        @end
        @interface Base : BaseBase
        - (void)$(Base)[[func]];
        @end
        @interface Derived : Base
        - (void)$decl(Derived)[[fu^nc]];
        @end
        void test(BaseBase *bb, Base *b, Derived *d) {
          // refs to overridden methods in complete type hierarchy are reported.
          [bb $(test)[[func]]];
          [b $(test)[[func]]];
          [d $(test)[[fu^nc]]];
        })objc";
  checkFindRefs(Test, /*UseIndex=*/true);
}

TEST(FindReferences, MainFileReferencesOnly) {
  llvm::StringRef Test =
      R"cpp(
        void test() {
          int [[fo^o]] = 1;
          // refs not from main file should not be included.
          #include "foo.inc"
        })cpp";

  Annotations Code(Test);
  auto TU = TestTU::withCode(Code.code());
  TU.AdditionalFiles["foo.inc"] = R"cpp(
      foo = 3;
    )cpp";
  auto AST = TU.build();

  std::vector<Matcher<ReferencesResult::Reference>> ExpectedLocations;
  for (const auto &R : Code.ranges())
    ExpectedLocations.push_back(rangeIs(R));
  EXPECT_THAT(findReferences(AST, Code.point(), 0).References,
              ElementsAreArray(ExpectedLocations))
      << Test;
}

TEST(FindReferences, ContractControlExpressions) {
  Annotations Code(R"cpp(
    namespace std::contracts::controls {
    inline namespace __p4451 {
    struct __enforced_t {};
    inline constexpr __enforced_t $Decl[[enforced]]{};
    }
    }
    using std::contracts::controls::$Using[[enforced]];
    void f(int x) pre<$PreRange[[$PreUse^enforced]]>(x > 0) {}
    void g(int x) { contract_assert<$AssertRange[[$AssertUse^enforced]]>(x > 0); }
  )cpp");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-std=c++26");
  auto AST = TU.build();

  EXPECT_THAT(findReferences(AST, Code.point("PreUse"), 0, nullptr).References,
              UnorderedElementsAre(rangeIs(Code.range("Decl")),
                                   rangeIs(Code.range("Using")),
                                   rangeIs(Code.range("PreRange")),
                                   rangeIs(Code.range("AssertRange"))));
}

TEST(FindReferences, ExplicitSymbols) {
  const char *Tests[] = {
      R"cpp(
      struct Foo { Foo* $decl(Foo)[[self]]() const; };
      void f() {
        Foo foo;
        if (Foo* T = foo.$(f)[[^self]]()) {} // Foo member call expr.
      }
      )cpp",

      R"cpp(
      struct Foo { Foo(int); };
      Foo f() {
        int $def(f)[[b]];
        return $(f)[[^b]]; // Foo constructor expr.
      }
      )cpp",

      R"cpp(
      struct Foo {};
      void g(Foo);
      Foo $decl[[f]]();
      void call() {
        g($(call)[[^f]]());  // Foo constructor expr.
      }
      )cpp",

      R"cpp(
      void $decl[[foo]](int);
      void $decl[[foo]](double);

      namespace ns {
      using ::$decl(ns)[[fo^o]];
      }
      )cpp",

      R"cpp(
      struct X {
        operator bool();
      };

      int test() {
        X $def(test)[[a]];
        $(test)[[a]].operator bool();
        if ($(test)[[a^]]) {} // ignore implicit conversion-operator AST node
        return 0;
      }
    )cpp",
  };
  for (const char *Test : Tests)
    checkFindRefs(Test);
}

TEST(FindReferences, UsedSymbolsFromInclude) {
  const char *Tests[] = {
      R"cpp(   [[#include   ^"bar.h"]]
        #include <vector>
        int fstBar = [[bar1]]();
        int sndBar = [[bar2]]();
        [[Bar]] bar;
        int macroBar = [[BAR]];
        std::vector<int> vec;
      )cpp",

      R"cpp([[#in^clude <vector>]]
        std::[[vector]]<int> vec;
      )cpp",

      R"cpp(
        [[#include ^"udl_header.h"]]
        auto x = [[1_b]];
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++20");
    TU.AdditionalFiles["bar.h"] = guard(R"cpp(
      #define BAR 5
      int bar1();
      int bar2();
      class Bar {};
    )cpp");
    TU.AdditionalFiles["system/vector"] = guard(R"cpp(
      namespace std {
        template<typename>
        class vector{};
      }
    )cpp");
    TU.AdditionalFiles["udl_header.h"] = guard(R"cpp(
      bool operator"" _b(unsigned long long value);
    )cpp");
    TU.ExtraArgs.push_back("-isystem" + testPath("system"));

    auto AST = TU.build();
    std::vector<Matcher<ReferencesResult::Reference>> ExpectedLocations;
    for (const auto &R : T.ranges())
      ExpectedLocations.push_back(AllOf(rangeIs(R), attrsAre(0u)));
    for (const auto &P : T.points())
      EXPECT_THAT(findReferences(AST, P, 0).References,
                  UnorderedElementsAreArray(ExpectedLocations))
          << "Failed for Refs at " << P << "\n"
          << Test;
  }
}

TEST(FindReferences, NeedsIndexForSymbols) {
  const char *Header = "int foo();";
  Annotations Main("int main() { [[f^oo]](); }");
  TestTU TU;
  TU.Code = std::string(Main.code());
  TU.HeaderCode = Header;
  auto AST = TU.build();

  // References in main file are returned without index.
  EXPECT_THAT(
      findReferences(AST, Main.point(), 0, /*Index=*/nullptr).References,
      ElementsAre(rangeIs(Main.range())));
  Annotations IndexedMain(R"cpp(
    int $decl[[foo]]() { return 42; }
    void bar() { $bar(bar)[[foo]](); }
    struct S { void bar() { $S(S::bar)[[foo]](); } };
    namespace N { void bar() { $N(N::bar)[[foo]](); } }
  )cpp");

  // References from indexed files are included.
  TestTU IndexedTU;
  IndexedTU.Code = std::string(IndexedMain.code());
  IndexedTU.Filename = "Indexed.cpp";
  IndexedTU.HeaderCode = Header;
  EXPECT_THAT(
      findReferences(AST, Main.point(), 0, IndexedTU.index().get(),
                     /*AddContext*/ true)
          .References,
      ElementsAre(
          rangeIs(Main.range()),
          AllOf(rangeIs(IndexedMain.range("decl")),
                attrsAre(ReferencesResult::Declaration |
                         ReferencesResult::Definition)),
          AllOf(rangeIs(IndexedMain.range("bar")), containerIs("bar")),
          AllOf(rangeIs(IndexedMain.range("S")), containerIs("S::bar")),
          AllOf(rangeIs(IndexedMain.range("N")), containerIs("N::bar"))));
  auto LimitRefs =
      findReferences(AST, Main.point(), /*Limit*/ 1, IndexedTU.index().get());
  EXPECT_EQ(1u, LimitRefs.References.size());
  EXPECT_TRUE(LimitRefs.HasMore);

  // Avoid indexed results for the main file. Use AST for the mainfile.
  TU.Code = ("\n\n" + Main.code()).str();
  EXPECT_THAT(findReferences(AST, Main.point(), 0, TU.index().get()).References,
              ElementsAre(rangeIs(Main.range())));
}

TEST(FindReferences, NeedsIndexForMacro) {
  const char *Header = "#define MACRO(X) (X+1)";
  Annotations Main(R"cpp(
    int main() {
      int a = [[MA^CRO]](1);
    }
  )cpp");
  TestTU TU;
  TU.Code = std::string(Main.code());
  TU.HeaderCode = Header;
  auto AST = TU.build();

  // References in main file are returned without index.
  EXPECT_THAT(
      findReferences(AST, Main.point(), 0, /*Index=*/nullptr).References,
      ElementsAre(rangeIs(Main.range())));

  Annotations IndexedMain(R"cpp(
    int indexed_main() {
      int a = [[MACRO]](1);
      return 0;
    }
  )cpp");

  // References from indexed files are included.
  TestTU IndexedTU;
  IndexedTU.Code = std::string(IndexedMain.code());
  IndexedTU.Filename = "Indexed.cpp";
  IndexedTU.HeaderCode = Header;
  EXPECT_THAT(
      findReferences(AST, Main.point(), 0, IndexedTU.index().get()).References,
      ElementsAre(rangeIs(Main.range()), rangeIs(IndexedMain.range())));
  auto LimitRefs =
      findReferences(AST, Main.point(), /*Limit*/ 1, IndexedTU.index().get());
  EXPECT_EQ(1u, LimitRefs.References.size());
  EXPECT_TRUE(LimitRefs.HasMore);
}

TEST(FindReferences, NoQueryForLocalSymbols) {
  struct RecordingIndex : public MemIndex {
    mutable std::optional<llvm::DenseSet<SymbolID>> RefIDs;
    bool refs(const RefsRequest &Req,
              llvm::function_ref<void(const Ref &)>) const override {
      RefIDs = Req.IDs;
      return false;
    }
  };

  struct Test {
    StringRef AnnotatedCode;
    bool WantQuery;
  } Tests[] = {
      {"int ^x;", true},
      // For now we don't assume header structure which would allow skipping.
      {"namespace { int ^x; }", true},
      {"static int ^x;", true},
      // Anything in a function certainly can't be referenced though.
      {"void foo() { int ^x; }", false},
      {"void foo() { struct ^x{}; }", false},
      {"auto lambda = []{ int ^x; };", false},
  };
  for (Test T : Tests) {
    Annotations File(T.AnnotatedCode);
    RecordingIndex Rec;
    auto AST = TestTU::withCode(File.code()).build();
    findReferences(AST, File.point(), 0, &Rec);
    if (T.WantQuery)
      EXPECT_NE(Rec.RefIDs, std::nullopt) << T.AnnotatedCode;
    else
      EXPECT_EQ(Rec.RefIDs, std::nullopt) << T.AnnotatedCode;
  }
}

TEST(FindReferences, ConstructorForwardingInAST) {
  Annotations Main(R"cpp(
    namespace std {
    template <class T> T &&forward(T &t);
    template <class T, class... Args> T *make_unique(Args &&...args) {
      return new T(std::forward<Args>(args)...);
    }
    }

    struct Test {
      $Constructor[[T^est]](){}
    };

    int main() {
      auto a = std::$Caller[[make_unique]]<Test>();
    }
  )cpp");
  TestTU TU;
  TU.Code = std::string(Main.code());
  auto AST = TU.build();

  EXPECT_THAT(findReferences(AST, Main.point(), 0).References,
              ElementsAre(rangeIs(Main.range("Constructor")),
                          rangeIs(Main.range("Caller"))));
}

TEST(FindReferences, ConstructorForwardingInASTChained) {
  Annotations Main(R"cpp(
    namespace std {
    template <class T> T &&forward(T &t);
    template <class T, class... Args> T *make_unique(Args &&...args) {
      return new T(forward<Args>(args)...);
    }
    template <class T, class... Args> T *make_unique2(Args &&...args) {
      return make_unique<T>(forward<Args>(args)...);
    }
    template <class T, class... Args> T *make_unique3(Args &&...args) {
      return make_unique2<T>(forward<Args>(args)...);
    }
    }

    struct Test {
      $Constructor[[T^est]](){}
    };

    int main() {
      auto a = std::$Caller[[make_unique3]]<Test>();
    }
  )cpp");
  TestTU TU;
  TU.Code = std::string(Main.code());
  auto AST = TU.build();

  EXPECT_THAT(findReferences(AST, Main.point(), 0).References,
              ElementsAre(rangeIs(Main.range("Constructor")),
                          rangeIs(Main.range("Caller"))));
}

TEST(FindReferences, ConstructorForwardingInIndex) {
  Annotations Header(R"cpp(
    namespace std {
    template <class T> T &&forward(T &t);
    template <class T, class... Args> T *make_unique(Args &&...args) {
      return new T(std::forward<Args>(args)...);
    }
    }
    struct Test {
      [[T^est]](){}
    };
  )cpp");
  Annotations Main(R"cpp(
    #include "header.hpp"
    int main() {
      auto a = std::[[make_unique]]<Test>();
    }
  )cpp");
  TestWorkspace TW;
  TW.addSource("header.hpp", Header.code());
  TW.addMainFile("main.cpp", Main.code());
  auto AST = TW.openFile("header.hpp").value();
  auto Index = TW.index();

  EXPECT_THAT(
      findReferences(AST, Header.point(), 0, Index.get(),
                     /*AddContext*/ true)
          .References,
      ElementsAre(
          AllOf(rangeIs(Header.range()), fileIs(testPath("header.hpp"))),
          AllOf(rangeIs(Main.range()), fileIs(testPath("main.cpp")))));
}

TEST(FindReferences, TemplatedConstructorForwarding) {
  Annotations Main(R"cpp(
    namespace std {
    template <class T> T &&forward(T &t);
    template <class T, class... Args> T *make_unique(Args &&...args) {
      return new T(std::forward<Args>(args)...);
    }
    }

    struct Waldo {
      template <typename T>
      $Constructor[[W$Waldo^aldo]](T);
    };
    template <typename T>
    struct Waldo2 {
      $Constructor2[[W$Waldo2^aldo2]](int);
    };
    struct S {};

    int main() {
      S s;
      Waldo $Caller[[w]](s);
      std::$ForwardedCaller[[make_unique]]<Waldo>(s);

      Waldo2<int> $Caller2[[w2]](42);
      std::$ForwardedCaller2[[make_unique]]<Waldo2<int>>(42);
    }
  )cpp");
  TestTU TU;
  TU.Code = std::string(Main.code());
  auto AST = TU.build();

  EXPECT_THAT(findReferences(AST, Main.point("Waldo"), 0).References,
              ElementsAre(rangeIs(Main.range("Constructor")),
                          rangeIs(Main.range("Caller")),
                          rangeIs(Main.range("ForwardedCaller"))));

  EXPECT_THAT(findReferences(AST, Main.point("Waldo2"), 0).References,
              ElementsAre(rangeIs(Main.range("Constructor2")),
                          rangeIs(Main.range("Caller2")),
                          rangeIs(Main.range("ForwardedCaller2"))));
}

TEST(GetNonLocalDeclRefs, All) {
  struct Case {
    llvm::StringRef AnnotatedCode;
    std::vector<std::string> ExpectedDecls;
  } Cases[] = {
      {
          // VarDecl and ParamVarDecl
          R"cpp(
            void bar();
            void ^foo(int baz) {
              int x = 10;
              bar();
            })cpp",
          {"bar"},
      },
      {
          // Method from class
          R"cpp(
            class Foo { public: void foo(); };
            class Bar {
              void foo();
              void bar();
            };
            void Bar::^foo() {
              Foo f;
              bar();
              f.foo();
            })cpp",
          {"Bar", "Bar::bar", "Foo", "Foo::foo"},
      },
      {
          // Local types
          R"cpp(
            void ^foo() {
              class Foo { public: void foo() {} };
              class Bar { public: void bar() {} };
              Foo f;
              Bar b;
              b.bar();
              f.foo();
            })cpp",
          {},
      },
      {
          // Template params
          R"cpp(
            template <typename T, template<typename> class Q>
            void ^foo() {
              T x;
              Q<T> y;
            })cpp",
          {},
      },
  };
  for (const Case &C : Cases) {
    Annotations File(C.AnnotatedCode);
    auto AST = TestTU::withCode(File.code()).build();
    SourceLocation SL = llvm::cantFail(
        sourceLocationInMainFile(AST.getSourceManager(), File.point()));

    const FunctionDecl *FD =
        llvm::dyn_cast<FunctionDecl>(&findDecl(AST, [SL](const NamedDecl &ND) {
          return ND.getLocation() == SL && llvm::isa<FunctionDecl>(ND);
        }));
    ASSERT_NE(FD, nullptr);

    auto NonLocalDeclRefs = getNonLocalDeclRefs(AST, FD);
    std::vector<std::string> Names;
    for (const Decl *D : NonLocalDeclRefs) {
      if (const auto *ND = llvm::dyn_cast<NamedDecl>(D))
        Names.push_back(ND->getQualifiedNameAsString());
    }
    EXPECT_THAT(Names, UnorderedElementsAreArray(C.ExpectedDecls))
        << File.code();
  }
}

TEST(DocumentLinks, All) {
  Annotations MainCpp(R"cpp(
      #define HEADER_AA "faa.h"
      #define HEADER_BB "fbb.h"
      #define GET_HEADER(X) HEADER_ ## X 

      #/*comments*/include /*comments*/ $foo[["foo.h"]] //more comments
      int end_of_preamble = 0;
      #include $bar[[<bar.h>]]
      #include $AA[[GET_HEADER]](AA) // Some comment !
      # /* What about */ \
      include /* multiple line */ \
      $BB[[GET_HEADER]]( /* statements ? */ \
      BB /* :) */ )
    )cpp");

  TestTU TU;
  TU.Code = std::string(MainCpp.code());
  TU.AdditionalFiles = {
      {"faa.h", ""}, {"fbb.h", ""}, {"foo.h", ""}, {"bar.h", ""}};
  TU.ExtraArgs = {"-isystem."};
  auto AST = TU.build();

  EXPECT_THAT(
      clangd::getDocumentLinks(AST),
      ElementsAre(
          DocumentLink({MainCpp.range("foo"),
                        URIForFile::canonicalize(testPath("foo.h"), "")}),
          DocumentLink({MainCpp.range("bar"),
                        URIForFile::canonicalize(testPath("bar.h"), "")}),
          DocumentLink({MainCpp.range("AA"),
                        URIForFile::canonicalize(testPath("faa.h"), "")}),
          DocumentLink({MainCpp.range("BB"),
                        URIForFile::canonicalize(testPath("fbb.h"), "")})));
}

// A link in a doc comment ("[Name]") refers to what it names: go to its
// definition, and find its references from and to it (#598).
TEST(LocateSymbol, DocCommentLinks) {
  // The declarations are in a header: no token of the main file spells them,
  // the textual fallbacks do not find them.
  Annotations Header(R"cpp(
struct $widget[[FromHeader]] { void $run[[run]](); };
int $over1[[over]](int);
int $over2[[over]](double);
)cpp");
  Annotations Main(R"cpp(
namespace ns {
/// See [$widget^FromHeader], [text][FromHeader::$run^run], [$over^over]
/// and [$none^missing].
void use();
}
)cpp");
  TestTU TU = TestTU::withCode(Main.code());
  TU.HeaderCode = std::string(Header.code());
  auto AST = TU.build();
  auto Locate = [&](llvm::StringRef Point) {
    return clangd::locateSymbolAt(AST, Main.point(Point), nullptr);
  };
  EXPECT_THAT(Locate("widget"),
              ElementsAre(sym("FromHeader", Header.range("widget"),
                              Header.range("widget"))));
  EXPECT_THAT(Locate("run"),
              ElementsAre(sym("run", Header.range("run"), std::nullopt)));
  // All the declarations that it can be, and what does not exist is nothing.
  EXPECT_THAT(Locate("over"),
              UnorderedElementsAre(
                  sym("over", Header.ranges("over1")[0], std::nullopt),
                  sym("over", Header.ranges("over2")[0], std::nullopt)));
  EXPECT_THAT(Locate("none"), IsEmpty());

  // As the highlighting is configured.
  Config Cfg;
  Cfg.SemanticTokens.IntraDocLinks = false;
  WithContextValue WithCfg(Config::Key, std::move(Cfg));
  EXPECT_THAT(Locate("widget"), IsEmpty());
}

TEST(FindReferences, DocCommentLinks) {
  // The links in doc comments are references to what they name, and from one
  // of them the references are the ones of what it names.
  const char *Code = R"cpp(struct Widget {};
/// See [Widget] and [text][Widget].
void use(Widget);
)cpp";
  Annotations Unused(Code);
  auto AST = TestTU::withCode(Code).build();
  const Range Decl{{0, 7}, {0, 13}};
  const Range First{{1, 8}, {1, 16}};
  const Range Second{{1, 21}, {1, 35}};
  const Range Param{{2, 9}, {2, 15}};
  auto Refs = [&](Position P, bool IncludeDocLinks = true) {
    return findReferences(AST, P, 0, nullptr, /*AddContext=*/false,
                          IncludeDocLinks)
        .References;
  };
  for (Position P : {Position{0, 8}, Position{1, 10}, Position{1, 26}})
    EXPECT_THAT(Refs(P), UnorderedElementsAre(rangeIs(Decl), rangeIs(First),
                                              rangeIs(Second), rangeIs(Param)))
        << P.line << ":" << P.character;
  // The links are for the references that are shown, and not for a caller that
  // edits at them (a refactoring): it does not get them, and it does not start
  // from one either.
  EXPECT_THAT(findReferences(AST, Position{0, 8}, 0).References,
              UnorderedElementsAre(rangeIs(Decl), rangeIs(Param)));
  EXPECT_THAT(Refs(Position{0, 8}, /*IncludeDocLinks=*/false),
              UnorderedElementsAre(rangeIs(Decl), rangeIs(Param)));
  EXPECT_THAT(Refs(Position{1, 10}, /*IncludeDocLinks=*/false), IsEmpty());
  // Without links in the configuration the comment is not references.
  Config Cfg;
  Cfg.SemanticTokens.CodeInComments = false;
  WithContextValue WithCfg(Config::Key, std::move(Cfg));
  EXPECT_THAT(Refs(Position{0, 8}),
              UnorderedElementsAre(rangeIs(Decl), rangeIs(Param)));
  EXPECT_THAT(Refs(Position{1, 10}), IsEmpty());
}

// The variables that an or-pattern declares (P2688): the pattern declares the
// variable in every alternative, and the code after it refers to the variable
// of the first alternative. The handler of a condition that selects between
// alternatives is not under the statement, which the traversal must still
// reach.
TEST(FindReferences, OrPatternBinding) {
  const char *Tests[] = {
      R"cpp(// the use in the handler of an if
        struct P { int a, b; };
        int f(P p) {
          if (case [0, int $def(f)[[value]]] or [int value, 0] = p)
            return $(f)[[^value]];
          return 0;
        }
      )cpp",
      R"cpp(// the declaration in the pattern
        struct P { int a, b; };
        int f(P p) {
          if (case [0, int $def(f)[[^value]]] or [int value, 0] = p)
            return $(f)[[value]];
          return 0;
        }
      )cpp",
      R"cpp(// the use in the handler of a while
        struct P { int a, b; };
        int f(P p) {
          int total = 0;
          while (case [0, int $def(f)[[value]]] or [int value, 0] = p) {
            total += $(f)[[^value]];
            p = {1, 1};
          }
          return total;
        }
      )cpp",
      R"cpp(// a variable that is declared outside of a while, and used in its handler
        struct P { int a, b; };
        int f(P p) {
          int $def(f)[[^total]] = 0;
          while (case [0, int value] or [int value, 0] = p) {
            $(f)[[total]] += value;
            p = {1, 1};
          }
          return $(f)[[total]];
        }
      )cpp",
      R"cpp(// the use in the handler of a case of a match
        struct P { int a, b; };
        int f(P p) {
          return match (p) {
            case [0, int $def(f)[[value]]] or [int value, 0] => $(f)[[^value]];
            case _ => 0;
          };
        }
      )cpp",
  };
  for (const char *Test : Tests) {
    Annotations T(Test);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++2d");
    auto AST = TU.build();
    ASSERT_TRUE(AST.getDiagnostics().empty()) << Test;
    std::vector<Matcher<ReferencesResult::Reference>> Expected;
    for (const auto &[R, Context] : T.rangesWithPayload())
      Expected.push_back(AllOf(rangeIs(R), containerIs(Context), attrsAre(0u)));
    for (const auto &[R, Context] : T.rangesWithPayload("def"))
      Expected.push_back(AllOf(rangeIs(R), containerIs(Context),
                               attrsAre(ReferencesResult::Definition |
                                        ReferencesResult::Declaration)));
    ASSERT_EQ(T.points().size(), 1u) << Test;
    EXPECT_THAT(findReferences(AST, T.point(), 0, nullptr, /*AddContext*/ true)
                    .References,
                UnorderedElementsAreArray(Expected))
        << Test;
  }
}

TEST(LocateSymbol, OrPatternBinding) {
  struct {
    const char *Code;
    const char *Name;
  } Tests[] = {
      {R"cpp(
        struct P { int a, b; };
        int f(P p) {
          if (case [0, int [[value]]] or [int value, 0] = p)
            return ^value;
          return 0;
        }
      )cpp",
       "value"},
      {R"cpp(
        struct P { int a, b; };
        int f(P p) {
          while (case [0, int [[value]]] or [int value, 0] = p) {
            p = {1, 1};
            if (^value > 5) break;
          }
          return 0;
        }
      )cpp",
       "value"},
      {R"cpp(
        struct P { int a, b; };
        int f(P p) {
          return match (p) {
            case [0, int [[value]]] or [int value, 0] => ^value;
            case _ => 0;
          };
        }
      )cpp",
       "value"},
  };
  for (const auto &Test : Tests) {
    Annotations T(Test.Code);
    auto TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-std=c++2d");
    auto AST = TU.build();
    ASSERT_TRUE(AST.getDiagnostics().empty()) << Test.Code;
    EXPECT_THAT(locateSymbolAt(AST, T.point()),
                ElementsAre(sym(Test.Name, T.range(), T.range())))
        << Test.Code;
  }
}

} // namespace
} // namespace clangd
} // namespace clang
