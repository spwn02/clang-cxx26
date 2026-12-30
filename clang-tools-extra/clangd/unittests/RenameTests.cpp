//===-- RenameTests.cpp -----------------------------------------*- C++ -*-===//
//
// Part of the LLVM Project, under the Apache License v2.0 with LLVM Exceptions.
// See https://llvm.org/LICENSE.txt for license information.
// SPDX-License-Identifier: Apache-2.0 WITH LLVM-exception
//
//===----------------------------------------------------------------------===//

#include "Annotations.h"
#include "AST.h"
#include "ClangdServer.h"
#include "MacroRecords.h"
#include "SyncAPI.h"
#include "TestFS.h"
#include "TestTU.h"
#include "index/Ref.h"
#include "refactor/Rename.h"
#include "support/TestTracer.h"
#include "clang/Tooling/Core/Replacement.h"
#include "llvm/ADT/STLExtras.h"
#include "llvm/Support/FormatVariadic.h"
#include "llvm/Support/MemoryBuffer.h"
#include "gmock/gmock.h"
#include "gtest/gtest.h"

#include <algorithm>

namespace clang {
namespace clangd {
namespace {

using testing::ElementsAre;
using testing::ElementsAreArray;
using testing::Eq;
using testing::IsEmpty;
using testing::Pair;
using testing::SizeIs;
using testing::UnorderedElementsAre;
using testing::UnorderedElementsAreArray;

llvm::IntrusiveRefCntPtr<llvm::vfs::OverlayFileSystem>
createOverlay(llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> Base,
              llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> Overlay) {
  auto OFS =
      llvm::makeIntrusiveRefCnt<llvm::vfs::OverlayFileSystem>(std::move(Base));
  OFS->pushOverlay(std::move(Overlay));
  return OFS;
}

llvm::IntrusiveRefCntPtr<llvm::vfs::FileSystem> getVFSFromAST(ParsedAST &AST) {
  return &AST.getSourceManager().getFileManager().getVirtualFileSystem();
}

// Convert a Range to a Ref.
Ref refWithRange(const clangd::Range &Range, const std::string &URI) {
  Ref Result;
  Result.Kind = RefKind::Reference | RefKind::Spelled;
  Result.Location.Start.setLine(Range.start.line);
  Result.Location.Start.setColumn(Range.start.character);
  Result.Location.End.setLine(Range.end.line);
  Result.Location.End.setColumn(Range.end.character);
  Result.Location.FileURI = URI.c_str();
  return Result;
}

// Build a RefSlab from all marked ranges in the annotation. The ranges are
// assumed to associate with the given SymbolName.
std::unique_ptr<RefSlab> buildRefSlab(const Annotations &Code,
                                      llvm::StringRef SymbolName,
                                      llvm::StringRef Path) {
  RefSlab::Builder Builder;
  TestTU TU;
  TU.HeaderCode = std::string(Code.code());
  auto Symbols = TU.headerSymbols();
  const auto &SymbolID = findSymbol(Symbols, SymbolName).ID;
  std::string PathURI = URI::create(Path).toString();
  for (const auto &Range : Code.ranges())
    Builder.insert(SymbolID, refWithRange(Range, PathURI));

  return std::make_unique<RefSlab>(std::move(Builder).build());
}

std::vector<
    std::pair</*FilePath*/ std::string, /*CodeAfterRename*/ std::string>>
applyEdits(FileEdits FE) {
  std::vector<std::pair<std::string, std::string>> Results;
  for (auto &It : FE)
    Results.emplace_back(
        It.first().str(),
        llvm::cantFail(tooling::applyAllReplacements(
            It.getValue().InitialCode, It.getValue().Replacements)));
  return Results;
}

// Generates an expected rename result by replacing all ranges in the given
// annotation with the NewName.
std::string expectedResult(Annotations Test, llvm::StringRef NewName) {
  std::string Result;
  unsigned NextChar = 0;
  llvm::StringRef Code = Test.code();
  for (const auto &R : Test.llvm::Annotations::ranges()) {
    assert(R.Begin <= R.End && NextChar <= R.Begin);
    Result += Code.substr(NextChar, R.Begin - NextChar);
    Result += NewName;
    NextChar = R.End;
  }
  Result += Code.substr(NextChar);
  return Result;
}

std::vector<SymbolRange> symbolRanges(llvm::ArrayRef<Range> Ranges) {
  std::vector<SymbolRange> Result;
  for (const auto &R : Ranges)
    Result.emplace_back(R);
  return Result;
}

TEST(RenameTest, WithinFileRename) {
  // For each "^" this test moves cursor to its location and applies renaming
  // while checking that all identifiers in [[]] ranges are also renamed.
  llvm::StringRef Tests[] = {
      // Function.
      R"cpp(
        void [[foo^]]() {
          [[fo^o]]();
        }
      )cpp",

      // Type.
      R"cpp(
        struct [[foo^]] {};
        [[foo]] test() {
           [[f^oo]] x;
           return x;
        }
      )cpp",

      // Local variable.
      R"cpp(
        void bar() {
          if (auto [[^foo]] = 5) {
            [[foo]] = 3;
          }
        }
      )cpp",

      // Class, its constructor and destructor.
      R"cpp(
        class [[F^oo]] {
          [[F^oo]]();
          ~[[F^oo]]();
          [[F^oo]] *foo(int x);

          [[F^oo]] *Ptr;
        };
        [[F^oo]]::[[Fo^o]]() {}
        [[F^oo]]::~[[Fo^o]]() {}
        [[F^oo]] *[[F^oo]]::foo(int x) { return Ptr; }
      )cpp",

      // Template class, its constructor and destructor.
      R"cpp(
        template <typename T>
        class [[F^oo]] {
          [[F^oo]]();
          ~[[F^oo]]();
          void f([[F^oo]] x);
        };

        template<typename T>
        [[F^oo]]<T>::[[Fo^o]]() {}

        template<typename T>
        [[F^oo]]<T>::~[[Fo^o]]() {}
      )cpp",

      // Template class constructor.
      R"cpp(
        class [[F^oo]] {
          template<typename T>
          [[Fo^o]]();

          template<typename T>
          [[F^oo]](T t);
        };

        template<typename T>
        [[F^oo]]::[[Fo^o]]() {}
      )cpp",

      // Class in template argument.
      R"cpp(
        class [[F^oo]] {};
        template <typename T> void func();
        template <typename T> class Baz {};
        int main() {
          func<[[F^oo]]>();
          Baz<[[F^oo]]> obj;
          return 0;
        }
      )cpp",

      // Forward class declaration without definition.
      R"cpp(
        class [[F^oo]];
        [[F^oo]] *f();
      )cpp",

      // Member function.
      R"cpp(
        struct X {
          void [[F^oo]]() {}
          void Baz() { [[F^oo]](); }
        };
      )cpp",

      // Templated method instantiation.
      R"cpp(
        template<typename T>
        class Foo {
        public:
          static T [[f^oo]]() { return T(); }
        };

        void bar() {
          Foo<int>::[[f^oo]]();
        }
      )cpp",
      R"cpp(
        template<typename T>
        class Foo {
        public:
          T [[f^oo]]() { return T(); }
        };

        void bar() {
          Foo<int>().[[f^oo]]();
        }
      )cpp",

      // Template class (partial) specializations.
      R"cpp(
        template <typename T>
        class [[F^oo]] {};

        template<>
        class [[F^oo]]<bool> {};
        template <typename T>
        class [[F^oo]]<T*> {};

        void test() {
          [[F^oo]]<int> x;
          [[F^oo]]<bool> y;
          [[F^oo]]<int*> z;
        }
      )cpp",

      // Incomplete class specializations
      R"cpp(
        template <typename T>
        class [[Fo^o]] {};
        void func([[F^oo]]<int>);
      )cpp",

      // Template class instantiations.
      R"cpp(
        template <typename T>
        class [[F^oo]] {
        public:
          T foo(T arg, T& ref, T* ptr) {
            T value;
            int number = 42;
            value = (T)number;
            value = static_cast<T>(number);
            return value;
          }
          static void foo(T value) {}
          T member;
        };

        template <typename T>
        void func() {
          [[F^oo]]<T> obj;
          obj.member = T();
          [[Foo]]<T>::foo();
        }

        void test() {
          [[F^oo]]<int> i;
          i.member = 0;
          [[F^oo]]<int>::foo(0);

          [[F^oo]]<bool> b;
          b.member = false;
          [[F^oo]]<bool>::foo(false);
        }
      )cpp",

      // Template class methods.
      R"cpp(
        template <typename T>
        class A {
        public:
          void [[f^oo]]() {}
        };

        void func() {
          A<int>().[[f^oo]]();
          A<double>().[[f^oo]]();
          A<float>().[[f^oo]]();
        }
      )cpp",

      // Templated class specialization.
      R"cpp(
        template<typename T, typename U=bool>
        class [[Foo^]];

        template<typename T, typename U>
        class [[Foo^]] {};

        template<typename T=int, typename U>
        class [[Foo^]];
      )cpp",
      R"cpp(
        template<typename T=float, typename U=int>
        class [[Foo^]];

        template<typename T, typename U>
        class [[Foo^]] {};
      )cpp",

      // Function template specialization.
      R"cpp(
        template<typename T=int, typename U=bool>
        U [[foo^]]();

        template<typename T, typename U>
        U [[foo^]]() {};
      )cpp",
      R"cpp(
        template<typename T, typename U>
        U [[foo^]]() {};

        template<typename T=int, typename U=bool>
        U [[foo^]]();
      )cpp",
      R"cpp(
        template<typename T=int, typename U=bool>
        U [[foo^]]();

        template<typename T, typename U>
        U [[foo^]]();
      )cpp",
      R"cpp(
        template <typename T>
        void [[f^oo]](T t);

        template <>
        void [[f^oo]](int a);

        void test() {
          [[f^oo]]<double>(1);
        }
      )cpp",

      // Variable template.
      R"cpp(
        template <typename T, int U>
        bool [[F^oo]] = true;

        // Explicit template specialization
        template <>
        bool [[F^oo]]<int, 0> = false;

        // Partial template specialization
        template <typename T>
        bool [[F^oo]]<T, 1> = false;

        void foo() {
          // Ref to the explicit template specialization
          [[F^oo]]<int, 0>;
          // Ref to the primary template.
          [[F^oo]]<double, 2>;
        }
      )cpp",

      // Complicated class type.
      R"cpp(
         // Forward declaration.
        class [[Fo^o]];
        class Baz {
          virtual int getValue() const = 0;
        };

        class [[F^oo]] : public Baz  {
        public:
          [[F^oo]](int value = 0) : x(value) {}

          [[F^oo]] &operator++(int);

          bool operator<([[Foo]] const &rhs);
          int getValue() const;
        private:
          int x;
        };

        void func() {
          [[F^oo]] *Pointer = 0;
          [[F^oo]] Variable = [[Foo]](10);
          for ([[F^oo]] it; it < Variable; it++);
          const [[F^oo]] *C = new [[Foo]]();
          const_cast<[[F^oo]] *>(C)->getValue();
          [[F^oo]] foo;
          const Baz &BazReference = foo;
          const Baz *BazPointer = &foo;
          reinterpret_cast<const [[^Foo]] *>(BazPointer)->getValue();
          static_cast<const [[^Foo]] &>(BazReference).getValue();
          static_cast<const [[^Foo]] *>(BazPointer)->getValue();
        }
      )cpp",

      // Static class member.
      R"cpp(
        struct Foo {
          static Foo *[[Static^Member]];
        };

        Foo* Foo::[[Static^Member]] = nullptr;

        void foo() {
          Foo* Pointer = Foo::[[Static^Member]];
        }
      )cpp",

      // Reference in lambda parameters.
      R"cpp(
        template <class T>
        class function;
        template <class R, class... ArgTypes>
        class function<R(ArgTypes...)> {
        public:
          template <typename Functor>
          function(Functor f) {}

          function() {}

          R operator()(ArgTypes...) const {}
        };

        namespace ns {
        class [[Old]] {};
        void f() {
          function<void([[Old]])> func;
        }
        }  // namespace ns
      )cpp",

      // Destructor explicit call.
      R"cpp(
        class [[F^oo]] {
        public:
          ~[[^Foo]]();
        };

        [[Foo^]]::~[[^Foo]]() {}

        int main() {
          [[Fo^o]] f;
          f.~/*something*/[[^Foo]]();
          f.~[[^Foo]]();
        }
      )cpp",

      // Derived destructor explicit call.
      R"cpp(
        class [[Bas^e]] {};
        class Derived : public [[Bas^e]] {};

        int main() {
          [[Bas^e]] *foo = new Derived();
          foo->[[^Base]]::~[[^Base]]();
        }
      )cpp",

      // CXXConstructor initializer list.
      R"cpp(
        class Baz {};
        class Qux {
          Baz [[F^oo]];
        public:
          Qux();
        };
        Qux::Qux() : [[F^oo]]() {}
      )cpp",

      // DeclRefExpr.
      R"cpp(
        class C {
        public:
          static int [[F^oo]];
        };

        int foo(int x);
        #define MACRO(a) foo(a)

        void func() {
          C::[[F^oo]] = 1;
          MACRO(C::[[Foo]]);
          int y = C::[[F^oo]];
        }
      )cpp",

      // Macros.
      R"cpp(
        // no rename inside macro body.
        #define M1 foo
        #define M2(x) x
        int [[fo^o]]();
        void boo(int);

        void qoo() {
          [[f^oo]]();
          boo([[f^oo]]());
          M1();
          boo(M1());
          M2([[f^oo]]());
          M2(M1()); // foo is inside the nested macro body.
        }
      )cpp",

      // MemberExpr in macros
      R"cpp(
        class Baz {
        public:
          int [[F^oo]];
        };
        int qux(int x);
        #define MACRO(a) qux(a)

        int main() {
          Baz baz;
          baz.[[F^oo]] = 1;
          MACRO(baz.[[F^oo]]);
          int y = baz.[[F^oo]];
        }
      )cpp",

      // Fields in classes & partial and full specialiations.
      R"cpp(
        template<typename T>
        struct Foo {
          T [[Vari^able]] = 42;
        };

        void foo() {
          Foo<int> f;
          f.[[Varia^ble]] = 9000;
        }
      )cpp",
      R"cpp(
        template<typename T, typename U>
        struct Foo {
          T Variable[42];
          U Another;

          void bar() {}
        };

        template<typename T>
        struct Foo<T, bool> {
          T [[Var^iable]];
          void bar() { ++[[Var^iable]]; }
        };

        void foo() {
          Foo<unsigned, bool> f;
          f.[[Var^iable]] = 9000;
        }
      )cpp",
      R"cpp(
        template<typename T, typename U>
        struct Foo {
          T Variable[42];
          U Another;

          void bar() {}
        };

        template<typename T>
        struct Foo<T, bool> {
          T Variable;
          void bar() { ++Variable; }
        };

        template<>
        struct Foo<unsigned, bool> {
          unsigned [[Var^iable]];
          void bar() { ++[[Var^iable]]; }
        };

        void foo() {
          Foo<unsigned, bool> f;
          f.[[Var^iable]] = 9000;
        }
      )cpp",
      // Static fields.
      R"cpp(
        struct Foo {
          static int [[Var^iable]];
        };

        int Foo::[[Var^iable]] = 42;

        void foo() {
          int LocalInt = Foo::[[Var^iable]];
        }
      )cpp",
      R"cpp(
        template<typename T>
        struct Foo {
          static T [[Var^iable]];
        };

        template <>
        int Foo<int>::[[Var^iable]] = 42;

        template <>
        bool Foo<bool>::[[Var^iable]] = true;

        void foo() {
          int LocalInt = Foo<int>::[[Var^iable]];
          bool LocalBool = Foo<bool>::[[Var^iable]];
        }
      )cpp",

      // Template parameters.
      R"cpp(
        template <typename [[^T]]>
        class Foo {
          [[T^]] foo([[T^]] arg, [[T^]]& ref, [[^T]]* ptr) {
            [[T]] value;
            int number = 42;
            value = ([[T^]])number;
            value = static_cast<[[^T]]>(number);
            return value;
          }
          static void foo([[T^]] value) {}
          [[T^]] member;
        };
      )cpp",

      // Typedef.
      R"cpp(
        namespace ns {
        class basic_string {};
        typedef basic_string [[s^tring]];
        } // namespace ns

        ns::[[s^tring]] foo();
      )cpp",

      // Variable.
      R"cpp(
        namespace A {
        int [[F^oo]];
        }
        int Foo;
        int Qux = Foo;
        int Baz = A::[[^Foo]];
        void fun() {
          struct {
            int Foo;
          } b = {100};
          int Foo = 100;
          Baz = Foo;
          {
            extern int Foo;
            Baz = Foo;
            Foo = A::[[F^oo]] + Baz;
            A::[[Fo^o]] = b.Foo;
          }
          Foo = b.Foo;
        }
      )cpp",

      // Namespace: every declaration, qualifier, using-directive and alias.
      R"cpp(
        namespace [[n^s]] { void foo(); }
        namespace [[ns]] { int bar; }
        namespace [[n^s]]::inner { void baz(); }
        namespace alias = [[ns]]::inner;
        using namespace [[ns]];
        void f() { [[ns]]::foo(); [[n^s]]::inner::baz(); alias::baz(); }
      )cpp",

      // Namespace alias.
      R"cpp(
        namespace a { namespace b { void foo(); } }
        namespace [[^x]] = a::b;
        void bar() {
          [[x^]]::foo();
        }
      )cpp",

      // Enum.
      R"cpp(
        enum [[C^olor]] { Red, Green, Blue };
        void foo() {
          [[C^olor]] c;
          c = [[C^olor]]::Blue;
        }
      )cpp",

      // Scoped enum.
      R"cpp(
        enum class [[K^ind]] { ABC };
        void ff() {
          [[K^ind]] s;
          s = [[K^ind]]::ABC;
        }
      )cpp",

      // Template class in template argument list.
      R"cpp(
        template<typename T>
        class [[Fo^o]] {};
        template <template<typename> class Z> struct Bar { };
        template <> struct Bar<[[F^oo]]> {};
      )cpp",

      // Designated initializer.
      R"cpp(
        struct Bar {
          int [[Fo^o]];
        };
        Bar bar { .[[^Foo]] = 42 };
      )cpp",

      // Nested designated initializer.
      R"cpp(
        struct Baz {
          int Field;
        };
        struct Bar {
          Baz [[Fo^o]];
        };
        // FIXME:    v selecting here results in renaming Field.
        Bar bar { .[[Foo]].Field = 42 };
      )cpp",
      R"cpp(
        struct Baz {
          int [[Fiel^d]];
        };
        struct Bar {
          Baz Foo;
        };
        Bar bar { .Foo.[[^Field]] = 42 };
      )cpp",

      // Templated alias.
      R"cpp(
        template <typename T>
        class X { T t; };

        template <typename T>
        using [[Fo^o]] = X<T>;

        void bar() {
          [[Fo^o]]<int> Bar;
        }
      )cpp",

      // Alias.
      R"cpp(
        class X {};
        using [[F^oo]] = X;

        void bar() {
          [[Fo^o]] Bar;
        }
      )cpp",

      // Alias within a namespace.
      R"cpp(
        namespace x { class X {}; }
        namespace ns {
        using [[Fo^o]] = x::X;
        }

        void bar() {
          ns::[[Fo^o]] Bar;
        }
      )cpp",

      // Alias within macros.
      R"cpp(
        namespace x { class Old {}; }
        namespace ns {
        #define REF(alias) alias alias_var;

        #define ALIAS(old) \
          using old##Alias = x::old; \
          REF(old##Alias);

        ALIAS(Old);

        [[Old^Alias]] old_alias;
        }

        void bar() {
          ns::[[Old^Alias]] Bar;
        }
      )cpp",

      // User defined conversion.
      R"cpp(
        class [[F^oo]] {
        public:
          [[F^oo]]() {}
        };

        class Baz {
        public:
          operator [[F^oo]]() {
            return [[F^oo]]();
          }
        };

        int main() {
          Baz boo;
          [[F^oo]] foo = static_cast<[[F^oo]]>(boo);
        }
      )cpp",

      // ObjC, should not crash.
      R"cpp(
        @interface ObjC {
          char [[da^ta]];
        } @end
      )cpp",

      // Issue 170: Rename symbol introduced by UsingDecl
      R"cpp(
        namespace ns { void [[f^oo]](); }

        using ns::[[f^oo]];

        void f() {
            [[f^oo]]();
            auto p = &[[f^oo]];
        }
      )cpp",

      // Issue 170: using decl that imports multiple overloads
      // -> Only the overload under the cursor is renamed
      R"cpp(
        namespace ns { int [[^foo]](int); char foo(char); }
        using ns::[[foo]];
        void f() {
          [[^foo]](42);
          foo('x');
        }
      )cpp",

      // ObjC class with a category.
      R"cpp(
        @interface [[Fo^o]]
        @end
        @implementation [[F^oo]]
        @end
        @interface [[Fo^o]] (Category)
        @end
        @implementation [[F^oo]] (Category)
        @end

        void func([[Fo^o]] *f) {}
      )cpp",

      // rename with explicit object parameter
      R"cpp(
      struct Foo {
        int [[memb^er]] {};
        auto&& getter1(this auto&& self) {
          auto local = [&] {
            return self.[[memb^er]];
          }();
          return local + self.[[memb^er]];
        }
        auto&& getter2(this Foo&& self) {
          return self.[[memb^er]];
        }
        int normal() {
          return this->[[mem^ber]] + [[memb^er]];
        }
      };
    )cpp",
  };
  llvm::StringRef NewName = "NewName";
  for (llvm::StringRef T : Tests) {
    SCOPED_TRACE(T);
    Annotations Code(T);
    auto TU = TestTU::withCode(Code.code());
    TU.ExtraArgs.push_back("-xobjective-c++");
    TU.ExtraArgs.push_back("-std=c++23");
    auto AST = TU.build();
    auto Index = TU.index();
    for (const auto &RenamePos : Code.points()) {
      auto RenameResult =
          rename({RenamePos, NewName, AST, testPath(TU.Filename),
                  getVFSFromAST(AST), Index.get()});
      ASSERT_TRUE(bool(RenameResult)) << RenameResult.takeError();
      ASSERT_EQ(1u, RenameResult->GlobalChanges.size());
      EXPECT_EQ(
          applyEdits(std::move(RenameResult->GlobalChanges)).front().second,
          expectedResult(Code, NewName));
    }
  }
}

TEST(RenameTest, DoExpressions) {
  // Names declared by a do expression (init-captures, locals of the body) and
  // names used by its init-captures and its do_return operands are renamed
  // together with all their uses.
  llvm::StringRef Tests[] = {
      // An init-capture, from its declaration and from its use.
      R"cpp(
        int f() {
          return do [ [[ca^p]] = 1 ] { do_return [[cap]] + [[cap]]; };
        }
      )cpp",
      R"cpp(
        int f() {
          return do [ [[cap]] = 1 ] { do_return [[c^ap]] + [[cap]]; };
        }
      )cpp",
      // A local of the body, used by do_return.
      R"cpp(
        int f() {
          return do { int [[lo^cal]] = 2; do_return [[local]] * 2; };
        }
      )cpp",
      // The variable an init-capture is initialized from.
      R"cpp(
        int f() {
          int [[outer]] = 3;
          return do [ cap = [[ou^ter]] ] { do_return cap + [[outer]]; };
        }
      )cpp",
      // Through a nested do expression.
      R"cpp(
        int f() {
          int [[x^]] = 1;
          return do { do_return do { do_return [[x]]; }; };
        }
      )cpp",
  };
  llvm::StringRef NewName = "NewName";
  for (llvm::StringRef T : Tests) {
    SCOPED_TRACE(T);
    Annotations Code(T);
    auto TU = TestTU::withCode(Code.code());
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    auto Index = TU.index();
    for (const auto &RenamePos : Code.points()) {
      auto RenameResult =
          rename({RenamePos, NewName, AST, testPath(TU.Filename),
                  getVFSFromAST(AST), Index.get()});
      ASSERT_TRUE(bool(RenameResult)) << RenameResult.takeError();
      ASSERT_EQ(1u, RenameResult->GlobalChanges.size());
      EXPECT_EQ(
          applyEdits(std::move(RenameResult->GlobalChanges)).front().second,
          expectedResult(Code, NewName));
    }
  }
}

TEST(RenameTest, DeclMacroRawArgument) {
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
declare_it!([[z^z]]);
int use_zz() { return [[zz]]; }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Index = TU.index();
  auto Results = rename({Code.point(), "renamed_zz", AST,
                         testPath(TU.Filename), getVFSFromAST(AST),
                         Index.get()});
  ASSERT_TRUE(bool(Results)) << llvm::toString(Results.takeError());
  ASSERT_EQ(1u, Results->GlobalChanges.size());
  EXPECT_EQ(applyEdits(std::move(Results->GlobalChanges)).front().second,
            withReflectionOperator(expectedResult(Code, "renamed_zz")));

  // The class a declaration macro makes, renamed at the user's token that
  // names it (#570): that token and the use, once each (the constructor the
  // macro declares at the same token is the same edit).
  Annotations ClassCode(R"cpp(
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
mk_struct!([[a^a]]);
int use_a() { [[aa]] a{}; return a.x; }
)cpp");
  TestTU ClassTU = TestTU::withCode(withReflectionOperator(ClassCode.code()));
  ClassTU.ExtraArgs.push_back("-std=c++29");
  auto ClassAST = ClassTU.build();
  auto ClassIndex = ClassTU.index();
  auto ClassResults = rename({ClassCode.point(), "renamed_aa", ClassAST,
                              testPath(ClassTU.Filename),
                              getVFSFromAST(ClassAST), ClassIndex.get()});
  ASSERT_TRUE(bool(ClassResults)) << llvm::toString(ClassResults.takeError());
  ASSERT_EQ(1u, ClassResults->GlobalChanges.size());
  EXPECT_EQ(applyEdits(std::move(ClassResults->GlobalChanges)).front().second,
            withReflectionOperator(expectedResult(ClassCode, "renamed_aa")));

  // A name that is passed on to another macro, and one of a declaration in a
  // function body: from the argument and from the use.
  for (const char *Body : {
           "wrap!([[N^ame]]); [[Name]] n;",
           "wrap!([[Name]]); [[Na^me]] n;",
           "wrap2!([[N^ame]]); [[Name]] n;",
           "void f() { cls!([[N^ame]]); [[Name]] n; }",
           "void f() { cls!([[Name]]); [[Na^me]] n; }",
           "int f() { var!([[N^ame]]); return [[Name]]; }",
           "void f() { wrap!([[N^ame]]); [[Name]] n; }",
       }) {
    Annotations NestedCode(std::string(R"cpp(
namespace std::meta {
template <class... Ts> consteval auto id(Ts const &...) -> int;
using token = decltype(id("x"));
class token_sequence {
public:
  constexpr token_sequence() noexcept = default;
};
} // namespace std::meta
using std::meta::token_sequence;
__macro cls(token_sequence m) { return @@{ struct \(m) final { int v; }; }; }
__macro var(token_sequence m) { return @@{ int \(m) = 5; }; }
__macro wrap(token_sequence m) { return @@{ cls!(\(m)); }; }
__macro wrap2(token_sequence m) { return @@{ wrap!(\(m)); }; }
)cpp") + Body);
    TestTU NestedTU =
        TestTU::withCode(withReflectionOperator(NestedCode.code()));
    NestedTU.ExtraArgs.push_back("-std=c++29");
    auto NestedAST = NestedTU.build();
    auto NestedIndex = NestedTU.index();
    auto NestedResults = rename({NestedCode.point(), "Renamed", NestedAST,
                                 testPath(NestedTU.Filename),
                                 getVFSFromAST(NestedAST), NestedIndex.get()});
    ASSERT_TRUE(bool(NestedResults))
        << Body << ": " << llvm::toString(NestedResults.takeError());
    ASSERT_EQ(1u, NestedResults->GlobalChanges.size()) << Body;
    EXPECT_EQ(
        applyEdits(std::move(NestedResults->GlobalChanges)).front().second,
        withReflectionOperator(expectedResult(NestedCode, "Renamed")));
  }
}

TEST(RenameTest, TokenSequenceQuoteRenameSafety) {
  struct TestCase {
    llvm::StringRef Code;
    bool Refuse;
  };
  const TestCase Tests[] = {
      {R"cpp(
        namespace std::meta {
        template <class... Ts> consteval auto id(Ts const &...) -> int;
        using token = decltype(id("x"));
        class token_sequence { public:
          constexpr token_sequence() noexcept = default;
          friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
          friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
          friend consteval bool operator==(const token_sequence &, const token_sequence &);
        };
        }
        using std::meta::token_sequence;
        void target^();
        int use() { target(); return 0; }
        constexpr auto quote = @@{ target(); };
      )cpp",
       true},
      {R"cpp(
        namespace std::meta {
        template <class... Ts> consteval auto id(Ts const &...) -> int;
        using token = decltype(id("x"));
        class token_sequence { public:
          constexpr token_sequence() noexcept = default;
          friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
          friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
          friend consteval bool operator==(const token_sequence &, const token_sequence &);
        };
        }
        using std::meta::token_sequence;
        void target^();
        int use() { target(); return 0; }
      )cpp",
       false},
      {R"cpp(
        namespace std::meta {
        template <class... Ts> consteval auto id(Ts const &...) -> int;
        using token = decltype(id("x"));
        class token_sequence { public:
          constexpr token_sequence() noexcept = default;
          friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
          friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
          friend consteval bool operator==(const token_sequence &, const token_sequence &);
        };
        }
        using std::meta::token_sequence;
        consteval int target^() { return 0; }
        constexpr auto quote = @@{ \(target()); };
      )cpp",
       false},
      {R"cpp(
        namespace std::meta {
        template <class... Ts> consteval auto id(Ts const &...) -> int;
        using token = decltype(id("x"));
        class token_sequence { public:
          constexpr token_sequence() noexcept = default;
          friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
          friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
          friend consteval bool operator==(const token_sequence &, const token_sequence &);
        };
        }
        using std::meta::token_sequence;
        void f() { int local^ = 1; }
        constexpr auto quote = @@{ local };
      )cpp",
       false},
      {R"cpp(
        namespace std::meta {
        template <class... Ts> consteval auto id(Ts const &...) -> int;
        using token = decltype(id("x"));
        class token_sequence { public:
          constexpr token_sequence() noexcept = default;
          friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
          friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
          friend consteval bool operator==(const token_sequence &, const token_sequence &);
        };
        }
        using std::meta::token_sequence;
        void f() { int local^ = 1; constexpr auto quote = @@{ local }; }
      )cpp",
       true},
      {R"cpp(
        namespace std::meta {
        template <class... Ts> consteval auto id(Ts const &...) -> int;
        using token = decltype(id("x"));
        class token_sequence { public:
          constexpr token_sequence() noexcept = default;
          friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
          friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
          friend consteval bool operator==(const token_sequence &, const token_sequence &);
        };
        }
        using std::meta::token_sequence;
        template <typename target^> auto f() { return @@{ target }; }
      )cpp",
       true},
  };

  for (const TestCase &T : Tests) {
    Annotations Code(T.Code);
    TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
    TU.ExtraArgs.push_back("-std=c++29");
    auto AST = TU.build();
    auto Results =
        rename({Code.point(), "renamed_target", AST, testPath(TU.Filename)});
    if (T.Refuse) {
      ASSERT_FALSE(Results) << "rename should refuse to leave quote text stale";
      std::string Message = llvm::toString(Results.takeError());
      EXPECT_THAT(Message, testing::HasSubstr(testPath(TU.Filename)));
      EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
      EXPECT_THAT(Message, testing::MatchesRegex(".*at [0-9]+:[0-9]+.*"));
    } else {
      ASSERT_TRUE(bool(Results)) << llvm::toString(Results.takeError());
    }
  }
}

TEST(RenameTest, TokenSequenceQuoteRenameReferences) {
  Annotations Code(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    struct $Point_decl^Point { int $x_decl^x; };
    int $helper_decl^helper(int);
    __macro quote_it() { return @@{ $helper^helper($Point^Point{1}.$x^x) }; }
    int use() { return quote_it!(); }
  )cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Index = TU.index();

  auto RenameAt = [&](llvm::StringRef Marker, llvm::StringRef NewName) {
    return rename({Code.point(Marker), NewName, AST, testPath(TU.Filename),
                   getVFSFromAST(AST), Index.get()});
  };
  for (auto [Name, DeclMarker] :
       {std::pair<llvm::StringRef, llvm::StringRef>{"helper", "helper_decl"},
        {"Point", "Point_decl"},
        {"x", "x_decl"}}) {
    std::string NewName = (Name + "_new").str();
    auto FromQuote = RenameAt(Name, NewName);
    ASSERT_TRUE(bool(FromQuote)) << llvm::toString(FromQuote.takeError());
    EXPECT_THAT(FromQuote->GlobalChanges, testing::SizeIs(1));
    const auto &QuoteEdits =
        FromQuote->GlobalChanges.begin()->second.Replacements;
    ASSERT_FALSE(QuoteEdits.empty());
    for (const auto &Edit : QuoteEdits)
      EXPECT_EQ(Edit.getReplacementText(), NewName);

    auto FromDecl = RenameAt(DeclMarker, NewName);
    ASSERT_TRUE(bool(FromDecl)) << llvm::toString(FromDecl.takeError());
    EXPECT_THAT(FromDecl->GlobalChanges, testing::SizeIs(1));
    const auto &DeclEdits =
        FromDecl->GlobalChanges.begin()->second.Replacements;
    ASSERT_FALSE(DeclEdits.empty());
    for (const auto &Edit : DeclEdits)
      EXPECT_EQ(Edit.getReplacementText(), NewName);
  }
}

TEST(RenameTest, TokenSequenceQuoteRenameFromDeclarationRefusesStaleQuotes) {
  Annotations Code(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    int $unused_decl^unused_target(int v) { return v; }
    namespace n1 { int $n1_decl^pick() { return 1; } }
    namespace n2 { int $n2_decl^pick() { return 2; } }
    __macro never_expanded() { return @@{ unused_target(0) }; }
    __macro pick_it() { return @@{ pick() }; }
    int p1() { using namespace n1; return pick_it!(); }
    int p2() { using namespace n2; return pick_it!(); }
  )cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();
  auto Index = TU.index();
  for (auto [Marker, Reason] :
       {std::pair<llvm::StringRef, llvm::StringRef>{"unused_decl",
                                                    "no expansions"},
        {"n1_decl", "different symbols"},
        {"n2_decl", "different symbols"}}) {
    auto Results = rename({Code.point(Marker), "renamed", AST,
                           testPath(TU.Filename), getVFSFromAST(AST),
                           Index.get()});
    ASSERT_FALSE(bool(Results)) << Marker.str();
    std::string Message = llvm::toString(Results.takeError());
    EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
    EXPECT_THAT(Message, testing::HasSubstr(Reason));
  }
}

TEST(RenameTest, TokenSequenceQuoteInHeaderRefusesRename) {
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
int $helper_decl[[helper]](int);
__macro call() { return @@{ $quoted_ref[[$quoted^helper]](1) }; }
int use() { return call!(); }
)cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.Filename = "quote.h";
  TU.ExtraArgs.push_back("-std=c++29");
  TU.ExtraArgs.push_back("-x");
  TU.ExtraArgs.push_back("c++-header");
  auto AST = TU.build();
  auto Results = rename({Code.point("quoted"), "renamed_helper", AST,
                         testPath(TU.Filename)});
  ASSERT_FALSE(Results);
  EXPECT_THAT(llvm::toString(Results.takeError()),
              testing::HasSubstr("the quote is in a header"));
}

TEST(RenameTest, TokenSequenceQuoteRenameRefusals) {
  Annotations Code(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    namespace n1 { int pick(); }
    namespace n2 { int pick(); }
    __macro pick_it() { return @@{ $pick^pick() }; }
    __macro decl_it() { return @@{ int $made^made = 0; }; }
    __macro unused_it() { return @@{ $unused^helper(0) }; }
    int p1() { using namespace n1; return pick_it!(); }
    int p2() { using namespace n2; return pick_it!(); }
    int d1() { decl_it!(); return made; }
  )cpp");
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  TU.ExtraArgs.push_back("-std=c++29");
  auto AST = TU.build();

  for (auto [Marker, Reason] : {std::pair<llvm::StringRef, llvm::StringRef>{
                                    "pick", "different symbols"},
                                {"made", "declares a symbol"},
                                {"unused", "no expansions"}}) {
    auto Results =
        rename({Code.point(Marker), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Results) << Marker;
    std::string Message = llvm::toString(Results.takeError());
    EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
    EXPECT_THAT(Message, testing::HasSubstr(Reason));
    EXPECT_THAT(Message, testing::MatchesRegex(".*at [0-9]+:[0-9]+.*"));
  }
}

// K3 (mx::__refers_to) and the rename rule for identifiers in macro
// invocations. The first lines of the K3 tests' code (@@ stands for ^^).
constexpr llvm::StringLiteral MacroRecordPrelude = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
)cpp";

TestTU macroRecordTU(const Annotations &Code) {
  TestTU TU = TestTU::withCode(withReflectionOperator(Code.code()));
  useRealLibcxx(TU);
  return TU;
}

// The refusal of a rename that would leave a token of a macro invocation
// stale, at the start of Token.
std::string macroRefusal(llvm::StringRef File, const Range &Token,
                         llvm::StringRef Reason) {
  return llvm::formatv("Cannot rename symbol: macro invocation would not be "
                       "updated in file {0} at {1}:{2} ({3})",
                       File, Token.start.line + 1, Token.start.character + 1,
                       Reason);
}

TEST(RenameTest, MacroReferenceRenameThrough) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // With rename_through, a token spelled like the entity is renamed with it,
  // whichever end the rename starts from.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int [[tar$decl^get]] = 1; struct widget {}; }
__macro rt(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target, true); return @@{ 0 }; }
int c = rt!([[tar$tok^get]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"decl", "tok"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
  }
}

TEST(RenameTest, MacroReferenceWithoutRenameThroughRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int target = 1; struct widget {}; }
__macro ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); return @@{ 0 }; }
__macro ref_bad(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
int a = ref!($ok[[tar^get]]);
int b = ref_bad!($bad[[widget]]); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("ok"),
                         "the macro does not rename 'lib::target' through "
                         "this token"));
}

TEST(RenameTest, MacroReferenceWithoutRenameThroughBeatsAnchor) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The expansion names lib::target at the token (an anchor), but the record
  // says the macro does not rename it there: the token is not edited.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int [[tar$decl^get]] = 1; struct widget {}; }
__macro anchor(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); return @@{ ((void)lib::\(ts[0]), 0) }; }
int c = anchor!($tok[[tar$tokp^get]]);
int u = lib::[[target]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto FromDecl =
      rename({Code.point("decl"), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(FromDecl)) << llvm::toString(FromDecl.takeError());
  EXPECT_THAT(FromDecl->LocalChanges, UnorderedElementsAreArray(Code.ranges()));

  auto FromToken =
      rename({Code.point("tokp"), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(FromToken);
  EXPECT_EQ(llvm::toString(FromToken.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("tok"),
                         "the macro does not rename 'lib::target' through "
                         "this token"));
}

TEST(RenameTest, MacroReferenceSpellingDiffers) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int tar$decl^get = 1; struct widget {}; }
__macro rt(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target, true); return @@{ 0 }; }
int c = rt!($tok[[t$tokp^gt]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"decl", "tokp"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("tok"),
                           "the token's spelling differs from 'target'"));
  }
}

TEST(RenameTest, MacroReferenceSpansTokens) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int tar$decl^get = 1; struct widget {}; }
__macro rt_pair(token_sequence ts) { (void)mx::__refers_to(ts[0], ts[1], @@lib::target, true); return @@{ 0 }; }
int c = rt_pair!($pair[[tar$tokp^get other]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"decl", "tokp"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("pair"),
                           "the reference spans several tokens"));
  }
}

TEST(RenameTest, MacroReferenceDisagreementRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The records of one expansion name two entities for a token that the body
  // splices, so the AST resolves it to lib::target: renaming lib::target
  // would change what the other record means.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int tar$decl^get = 1; struct widget {}; }
using lib::target;
__macro both(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::widget);
  (void)mx::__refers_to(ts[0], @@lib::target);
  return @@{ \(ts[0]) };
}
int k = both!($both[[tar$tokp^get]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"decl", "tokp"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("both"),
                           "the records at the token disagree"));
  }
}

TEST(RenameTest, MacroReferenceOtherEntityBeatsAnchor) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The bodies splice the tokens as lib::target (anchors), but their records
  // name lib::widget: the macro owns what a token means, so renaming
  // lib::target does not edit them, whatever the records' rename flags.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int [[tar^get]] = 1; struct widget {}; }
__macro other(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget, true); return @@{ ((void)lib::\(ts[0]), 0) }; }
__macro other_plain(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget); return @@{ ((void)lib::\(ts[0]), 0) }; }
int c = other!(target);
int d = other_plain!(target);
int u = lib::[[target]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroInvocationLocatedErrorRefusesUnrecordedToken) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation reported an error after recording a reference for `a`
  // only: nothing proves what `target` means to it.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int tar^get = 1; struct widget {}; }
__macro half(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
int h = half!(a $tok[[target]]); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("tok"),
                         "the invocation reported an error and the token has "
                         "no record"));
}

TEST(RenameTest, MacroInvocationLocatedErrorDeclProvesToken) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The `target` of the failed invocation declares other::target (through
  // its recovery): it is not lib::target, and it is not edited.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int [[tar^get]] = 1; }
__macro decl_bad(token_sequence ts) {
  (void)mx::__recover(@@{ int \(ts[0]) = 0; });
  (void)mx::__error(ts[1], "bad");
  return @@{ int \(ts[0]) = 0; };
}
namespace other { decl_bad!(target oops); } // error-ok
int u = lib::[[target]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroInvocationExpandedProvesUnrecordedToken) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation expanded and recorded everything it means: a token it
  // does not refer to is not lib::target.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int [[tar^get]] = 1; }
__macro ignore(token_sequence ts) { return @@{ 0 }; }
int z = ignore!(target);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroInvocationFailedRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
#include <debugging>
namespace lib { int tar^get = 1; }
__macro declined(token_sequence ts) { std::constexpr_error_str("tag", "declined"); return @@{ 0 }; }
int c = declined!($tok[[target]]); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("tok"),
                         "the invocation did not expand"));
}

TEST(RenameTest, MacroInvocationTruncatedRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation expanded, but dropped references past the cap: `target`
  // may have had one.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int tar^get = 1; struct widget {}; }
__macro many(token_sequence ts) {
  for (int i = 0; i != 4097; ++i)
    (void)mx::__refers_to(ts[0], @@lib::widget);
  return @@{ 0 };
}
int m = many!(w $tok[[target]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("tok"),
                         "the invocation's records were truncated"));
}

TEST(RenameTest, MacroInvocationNoRecordRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation in the #define has no record of its own (its expansion is
  // in a preprocessor macro).
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
namespace lib { int tar^get = 1; }
__macro ignore(token_sequence ts) { return @@{ 0 }; }
#define CALL ignore!($tok[[target]])
int z = CALL;
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("tok"),
                         "the invocation did not expand"));
}

TEST(RenameTest, MacroInvocationKeywordIsNotAHead) {
  // `return !(count)` is no macro invocation.
  Annotations Code(R"cpp(
int [[co^unt]] = 0;
int f() { return !([[count]]); }
)cpp");
  TestTU TU = TestTU::withCode(Code.code());
  TU.ExtraArgs.push_back("-std=c++29");
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroInvocationLocalSymbolScope) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A function-local symbol is named only inside its function: an unproven
  // token of an invocation in another function does not refuse renaming it,
  // one inside its function does, and so does one in a directive outside it
  // (a #define can be expanded inside the function).
  std::string Prelude = std::string(MacroRecordPrelude) + R"cpp(
namespace lib { struct widget {}; }
__macro half(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::widget); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
)cpp";
  {
    Annotations Code(Prelude + R"cpp(
int g() { return half!(a x); } // error-ok
int f() { int [[^x]] = 1; return [[x]]; }
)cpp");
    TestTU TU = macroRecordTU(Code);
    ParsedAST AST = TU.build();
    auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
  }
  {
    Annotations Code(Prelude + R"cpp(
int g() { return half!(a x); } // error-ok
int f() { int ^x = 1; int h = half!(a $tok[[x]]); return x + h; }
)cpp");
    TestTU TU = macroRecordTU(Code);
    ParsedAST AST = TU.build();
    auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("tok"),
                           "the invocation reported an error and the token "
                           "has no record"));
  }
  {
    Annotations Code(Prelude + R"cpp(
#define USE half!(a $tok[[x]])
int f() { int ^x = 1; return x; }
)cpp");
    TestTU TU = macroRecordTU(Code);
    ParsedAST AST = TU.build();
    auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("tok"),
                           "the invocation did not expand"));
  }
  {
    // A block-scope extern declaration declares a namespace-scope variable
    // (its semantic context is the namespace), which another function can
    // name.
    Annotations Code(Prelude + R"cpp(
int g() { return half!(a $tok[[ext]]); } // error-ok
int f() { extern int e^xt; return ext; }
)cpp");
    TestTU TU = macroRecordTU(Code);
    ParsedAST AST = TU.build();
    auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("tok"),
                           "the invocation reported an error and the token "
                           "has no record"));
  }
  // A template parameter is named in its template head, which lies before
  // the range of its function: an unproven token there refuses renaming it,
  // for a function template (in a default template argument or a leading
  // requires-clause), a member function template (of a class or a class
  // template), and a generic lambda, in a function or not.
  for (llvm::StringRef Fixture : {
           R"cpp(
template <class ^T, bool B = half!(a $tok[[T]])> void g(T t) {} // error-ok
)cpp",
           R"cpp(
template <class ^T> requires half!(a $tok[[T]]) void g(T t) {} // error-ok
)cpp",
           R"cpp(
struct S { template <class ^T, bool B = half!(a $tok[[T]])> void m(T t) {} }; // error-ok
)cpp",
           R"cpp(
template <class T> struct C { template <class ^U, bool B = half!(a $tok[[U]])> void m(U u) {} }; // error-ok
)cpp",
           R"cpp(
auto l = []<class ^T, bool B = half!(a $tok[[T]])>(T t) {}; // error-ok
)cpp",
           R"cpp(
void h() { auto l = []<class ^T, bool B = half!(a $tok[[T]])>(T t) {}; } // error-ok
)cpp"}) {
    SCOPED_TRACE(Fixture);
    Annotations Code(Prelude + Fixture.str());
    TestTU TU = macroRecordTU(Code);
    ParsedAST AST = TU.build();
    auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
    if (Result) {
      ADD_FAILURE() << "the rename succeeded";
      continue;
    }
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Code.range("tok"),
                           "the invocation reported an error and the token "
                           "has no record"));
  }
}

TEST(RenameTest, MacroInvocationInInactiveCodeIsSkipped) {
  // Inactive code means nothing to the rename: an invocation in it does not
  // refuse (in the preamble or after it), while one in active code (here an
  // unused #define, which has no record) still does.
  Annotations Inactive(R"cpp(#if 0
int y = ignore!(target);
#endif
int [[tar^get]] = 1;
#if 0
int z = ignore!(target);
#endif
int u = [[target]];
)cpp");
  Annotations Active(R"cpp(
int tar^get = 1;
#if 0
int z = ignore!(target);
#endif
#define CALL ignore!($tok[[target]])
)cpp");
  {
    TestTU TU = TestTU::withCode(Inactive.code());
    TU.ExtraArgs.push_back("-std=c++29");
    ParsedAST AST = TU.build();
    auto Result =
        rename({Inactive.point(), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges,
                UnorderedElementsAreArray(Inactive.ranges()));
  }
  {
    TestTU TU = TestTU::withCode(Active.code());
    TU.ExtraArgs.push_back("-std=c++29");
    ParsedAST AST = TU.build();
    auto Result =
        rename({Active.point(), "renamed", AST, testPath(TU.Filename)});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(testPath(TU.Filename), Active.range("tok"),
                           "the invocation did not expand"));
  }
}

TEST(RenameTest, MacroRenameEditsDefinitionAndHeads) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Renaming a macro edits its definition and the head of every invocation
  // that expanded: the head is the macro's own occurrence in the AST.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
__macro [[pi^ck]](token_sequence ts) { if (ts.size() > 1) (void)mx::__error(ts[1], "bad"); return @@{ 0 }; }
int a = [[pick]]!(x);
int c = [[pick]]!(z);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroRenameRefusesAtFailedInvocationHead) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation that reported an error is a recovery expression without
  // its callee, so nothing proves which macro its head names: renaming the
  // macro refuses there rather than leave the head stale.
  Annotations Code(std::string(MacroRecordPrelude) + R"cpp(
__macro pi^ck(token_sequence ts) { if (ts.size() > 1) (void)mx::__error(ts[1], "bad"); return @@{ 0 }; }
int a = pick!(x);
int b = $head[[pick]]!(x y); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("head"),
                         "the invocation reported an error and the token has "
                         "no record"));
}

// K4 (mx::__link): a macro says that a token of its arguments uses the
// DSL-local name another token defines. The shared macros (@@ stands for ^^).
constexpr llvm::StringLiteral MacroLinkPrelude = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { int $tdecl[[tar$tdeclp^get]] = 1; }
#define ID(x) (x)
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro lnk_err(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
__macro lnk_ref(token_sequence ts) {
  (void)mx::__refers_to(ts[0], @@lib::target); (void)mx::__refers_to(ts[1], @@lib::target);
  (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
__macro nest(token_sequence ts) { (void)mx::__link(ts[2], ts[1]); (void)mx::__link(ts[3], ts[0]); return @@{ 0 }; }
__macro vars(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ int \(ts[0]) = 1; }; }
)cpp";

TEST(RenameTest, MacroLinkGroup) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A group whose definition names no C++ declaration is a DSL-local name:
  // a rename from any member edits every member, in the main file only.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk!($d[[na$dp^me]] $u[[na$up^me]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  for (auto [Point, Member] : {std::pair{"dp", "d"}, std::pair{"up", "u"}}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "title", AST, Path});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_EQ(Result->Placeholder, "name");
    EXPECT_EQ(Result->Target, Code.range(Member));
    EXPECT_THAT(Result->LocalChanges,
                ElementsAre(Code.range("d"), Code.range("u")));
    ASSERT_EQ(Result->GlobalChanges.size(), 1u);
    ASSERT_EQ(Result->GlobalChanges.count(Path), 1u);
    const tooling::Replacements &Edits =
        Result->GlobalChanges.find(Path)->second.Replacements;
    EXPECT_EQ(Edits.size(), 2u);
    for (const tooling::Replacement &R : Edits)
      EXPECT_EQ(R.getReplacementText(), "title");
    EXPECT_THAT(applyEdits(Result->GlobalChanges).front().second,
                testing::HasSubstr("int a = lnk!(title title);"));

    // ClangdServer's prepareRename asks with this name and no index.
    auto Prepared =
        rename({Code.point(Point), "__clangd_rename_placeholder", AST, Path});
    ASSERT_TRUE(bool(Prepared)) << llvm::toString(Prepared.takeError());
    EXPECT_EQ(Prepared->LocalChanges, Result->LocalChanges);
    EXPECT_EQ(Prepared->Placeholder, "name");
  }
}

TEST(RenameTest, MacroLinkNewName) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The DSL decides what a name may be: a C++ keyword is accepted.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk!([[na^me]] [[name]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto Same = rename({Code.point(), "name", AST, Path});
  ASSERT_FALSE(Same);
  EXPECT_EQ(llvm::toString(Same.takeError()),
            "Cannot rename symbol: new name is the same as the old name");
  auto Bad = rename({Code.point(), "1x", AST, Path});
  ASSERT_FALSE(Bad);
  EXPECT_EQ(llvm::toString(Bad.takeError()),
            "invalid name: the chosen name \"1x\" is not a valid identifier");
  auto Keyword = rename({Code.point(), "class", AST, Path});
  ASSERT_TRUE(bool(Keyword)) << llvm::toString(Keyword.takeError());
  EXPECT_THAT(Keyword->LocalChanges, ElementsAreArray(Code.ranges()));
  ASSERT_EQ(Keyword->GlobalChanges.count(Path), 1u);
  const tooling::Replacements &Edits =
      Keyword->GlobalChanges.find(Path)->second.Replacements;
  EXPECT_EQ(Edits.size(), 2u);
  for (const tooling::Replacement &R : Edits)
    EXPECT_EQ(R.getReplacementText(), "class");
}

TEST(RenameTest, MacroLinkBeatsReference) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Both tokens have a reference record to lib::target without rename_through
  // (K3), and the second is linked to the first (K4). At the use K4 decides:
  // the group is renamed. Renaming lib::target leaves both tokens alone.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int c = lnk_ref!($def[[target]] $use[[tar$usep^get]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto FromUse = rename({Code.point("usep"), "renamed", AST, Path});
  ASSERT_TRUE(bool(FromUse)) << llvm::toString(FromUse.takeError());
  EXPECT_THAT(FromUse->LocalChanges,
              ElementsAre(Code.range("def"), Code.range("use")));
  auto FromDecl = rename({Code.point("tdeclp"), "renamed", AST, Path});
  ASSERT_TRUE(bool(FromDecl)) << llvm::toString(FromDecl.takeError());
  EXPECT_THAT(FromDecl->LocalChanges, ElementsAre(Code.range("tdecl")));
}

TEST(RenameTest, MacroLinkJoinsDeclaration) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The definition declares a variable: a rename from a C++ use, from the
  // linked use or from the definition renames the variable with its group.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
vars!([[z$dp^z]] [[z$up^z]]);
int other = [[z$cp^z]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"cp", "up", "dp"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
  }
}

TEST(RenameTest, MacroLinkJoinsField) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The definition declares a field (#570's probe: renaming it edits the
  // macro's token and the use).
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro fields(token_sequence ts) { (void)mx::__link(ts[3], ts[1]); return @@{ struct \(ts[0]) { int \(ts[1]); }; }; }
fields!(rec [[x$dp^x]] ; [[x$up^x]]);
int r = rec{}.[[x$cp^x]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"cp", "up", "dp"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges, UnorderedElementsAreArray(Code.ranges()));
  }
}

TEST(RenameTest, MacroLinkJoinsReferenceRenameThrough) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The definition's record renames lib::target through it: lib::target's
  // rename edits the definition (slice 2) and its group (the join).
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro lnk_rt(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target, true); (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int c = lnk_rt!($r[[target]] $u[[tar$up^get]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (llvm::StringRef Point : {"tdeclp", "up"}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges,
                ElementsAre(Code.range("tdecl"), Code.range("r"),
                            Code.range("u")));
  }
}

TEST(RenameTest, MacroLinkUseOnlyRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The use's record renames lib::target through it, but its definition is
  // not renamed: lib::target's rename would split the group, so it refuses.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro lnk_use_rt(token_sequence ts) { (void)mx::__refers_to(ts[1], @@lib::target, true); (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int c = lnk_use_rt!($def[[target]] $use[[tar$usep^get]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto Result = rename({Code.point("tdeclp"), "renamed", AST, Path});
  ASSERT_FALSE(Result);
  Range Def = Code.range("def");
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(Path, Code.range("use"),
                         llvm::formatv("the token is linked to {0}:{1}, which "
                                       "is not renamed",
                                       Def.start.line + 1,
                                       Def.start.character + 1)
                             .str()));
  // At the use, the group rename would edit a token that its record ties to
  // lib::target's name, without renaming lib::target: it refuses there.
  auto FromUse = rename({Code.point("usep"), "renamed", AST, Path});
  ASSERT_FALSE(FromUse);
  EXPECT_EQ(llvm::toString(FromUse.takeError()),
            macroRefusal(Path, Code.range("use"),
                         "the token refers to 'lib::target', which is not "
                         "renamed"));
}

TEST(RenameTest, MacroLinkLocatedErrorRefusesUnlinkedToken) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation reported an error: nothing proves what its third `name`
  // means, so the group rename refuses there rather than leave it stale.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk_err!(na^me name $third[[name]]); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "title", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("third"),
                         "the invocation reported an error and the token has "
                         "no record"));

  // Control: an invocation that expanded proves its third `name`.
  Annotations Control(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk!([[na^me]] [[name]] name);
)cpp");
  TestTU ControlTU = macroRecordTU(Control);
  ParsedAST ControlAST = ControlTU.build();
  auto Renamed = rename(
      {Control.point(), "title", ControlAST, testPath(ControlTU.Filename)});
  ASSERT_TRUE(bool(Renamed)) << llvm::toString(Renamed.takeError());
  EXPECT_THAT(Renamed->LocalChanges, ElementsAreArray(Control.ranges()));
}

TEST(RenameTest, MacroLinkKeywordGroupRefusesUnlinkedToken) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A DSL name can be spelled like a C++ keyword (html!'s <template>). An
  // unlinked token of the same spelling is decided as an identifier is.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk_err!(cl^ass class $third[[class]]); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "title", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("third"),
                         "the invocation reported an error and the token has "
                         "no record"));

  Annotations Control(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk!([[cl^ass]] [[class]] class);
)cpp");
  TestTU ControlTU = macroRecordTU(Control);
  ParsedAST ControlAST = ControlTU.build();
  auto Renamed = rename(
      {Control.point(), "title", ControlAST, testPath(ControlTU.Filename)});
  ASSERT_TRUE(bool(Renamed)) << llvm::toString(Renamed.takeError());
  EXPECT_THAT(Renamed->LocalChanges, ElementsAreArray(Control.ranges()));
}

TEST(RenameTest, MacroLinkSameSpelledEntity) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A C++ variable spelled like the DSL name: renaming it neither edits nor
  // refuses the linked tokens, even in an invocation that reported an error,
  // and the group rename does not edit the variable.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int [[na$declp^me]] = 0;
int a = lnk_err!($g1[[na$gp^me]] $g2[[name]]) + [[name]]; // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto FromDecl = rename({Code.point("declp"), "renamed", AST, Path});
  ASSERT_TRUE(bool(FromDecl)) << llvm::toString(FromDecl.takeError());
  EXPECT_THAT(FromDecl->LocalChanges, ElementsAreArray(Code.ranges()));
  auto FromGroup = rename({Code.point("gp"), "title", AST, Path});
  ASSERT_TRUE(bool(FromGroup)) << llvm::toString(FromGroup.takeError());
  EXPECT_THAT(FromGroup->LocalChanges,
              ElementsAre(Code.range("g1"), Code.range("g2")));
}

TEST(RenameTest, MacroLinkNestedPairs) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Groups are keyed by their definitions, not by spelling: each pair is
  // renamed on its own.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int n = nest!($o[[a]] $i[[a]] $ie[[a]] $oe[[a]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto Inner = rename({Code.range("i").start, "b", AST, Path});
  ASSERT_TRUE(bool(Inner)) << llvm::toString(Inner.takeError());
  EXPECT_THAT(Inner->LocalChanges,
              ElementsAre(Code.range("i"), Code.range("ie")));
  auto Outer = rename({Code.range("oe").start, "b", AST, Path});
  ASSERT_TRUE(bool(Outer)) << llvm::toString(Outer.takeError());
  EXPECT_THAT(Outer->LocalChanges,
              ElementsAre(Code.range("o"), Code.range("oe")));
}

TEST(RenameTest, MacroLinkTruncatedRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The invocation dropped links past the cap: one of them may have joined
  // the third `def` to the group, so the group proves nothing and the rename
  // refuses at its first member.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro many_links(token_sequence ts) { for (int i = 0; i != 4097; ++i) (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int m = many_links!($first[[d^ef]] def def);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "title", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("first"),
                         "the invocation's records were truncated"));

  Annotations Control(std::string(MacroLinkPrelude) + R"cpp(
int m = lnk!([[d^ef]] [[def]] def);
)cpp");
  TestTU ControlTU = macroRecordTU(Control);
  ParsedAST ControlAST = ControlTU.build();
  auto Renamed = rename(
      {Control.point(), "title", ControlAST, testPath(ControlTU.Filename)});
  ASSERT_TRUE(bool(Renamed)) << llvm::toString(Renamed.takeError());
  EXPECT_THAT(Renamed->LocalChanges, ElementsAreArray(Control.ranges()));
}

TEST(RenameTest, MacroLinkTruncatedGroupRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The cap keeps the first 4096 links. Each split macro's last link, which
  // joins its two pairs, is dropped, so each pair looks like a whole group;
  // but a group of a truncated invocation proves nothing. A rename started
  // at a member refuses at its group's first member, whether the group's
  // definition names no declaration (a) or a variable (z). Renaming the
  // variable from a C++ use refuses at the first member that nothing else
  // proves (the second zz); when the declaration and reference records
  // without rename_through prove every member (yy), the join refuses at the
  // group's first member.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro split(token_sequence ts) {
  for (int i = 0; i != 4095; ++i) (void)mx::__link(ts[1], ts[0]);
  (void)mx::__link(ts[3], ts[2]); (void)mx::__link(ts[2], ts[0]);
  return @@{ 0 }; }
__macro split_vars(token_sequence ts) {
  for (int i = 0; i != 4095; ++i) (void)mx::__link(ts[1], ts[0]);
  (void)mx::__link(ts[3], ts[2]); (void)mx::__link(ts[2], ts[0]);
  return @@{ int \(ts[0]) = 1; }; }
__macro split_vars_ref(token_sequence ts) {
  for (int i = 0; i != 4095; ++i) (void)mx::__link(ts[1], ts[0]);
  (void)mx::__link(ts[3], ts[2]); (void)mx::__link(ts[2], ts[0]);
  for (int i = 1; i != 4; ++i) (void)mx::__refers_to(ts[i], @@lib::target);
  return @@{ int \(ts[0]) = 1; }; }
int s = split!($a1[[a]] a $a3[[a]] $a4[[a]]);
split_vars!($z1[[zz]] $z2[[zz]] zz zz);
split_vars_ref!($y1[[yy]] yy yy yy);
int o = $zc[[zz]] + $yc[[yy]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  // The rename's start, and where it refuses.
  for (auto [Start, At] :
       {std::pair{"a1", "a1"}, std::pair{"a4", "a3"}, std::pair{"z1", "z1"},
        std::pair{"zc", "z2"}, std::pair{"yc", "y1"}}) {
    SCOPED_TRACE(Start);
    auto Result = rename({Code.range(Start).start, "renamed", AST, Path});
    std::string Got;
    if (Result) {
      llvm::raw_string_ostream OS(Got);
      OS << "(renamed";
      for (const Range &R : Result->LocalChanges)
        OS << " " << R;
      OS << ")";
    } else {
      Got = llvm::toString(Result.takeError());
    }
    EXPECT_EQ(Got, macroRefusal(Path, Code.range(At),
                                "the invocation's records were truncated"));
  }

  // Control: with every link kept, the four tokens are one group.
  Annotations Control(std::string(MacroLinkPrelude) + R"cpp(
__macro joined(token_sequence ts) {
  (void)mx::__link(ts[1], ts[0]); (void)mx::__link(ts[3], ts[2]); (void)mx::__link(ts[2], ts[0]);
  return @@{ 0 }; }
int j = joined!([[b]] [[b]] [[b]] [[b]]);
)cpp");
  TestTU ControlTU = macroRecordTU(Control);
  ParsedAST ControlAST = ControlTU.build();
  auto Renamed = rename({Control.ranges().front().start, "title", ControlAST,
                         testPath(ControlTU.Filename)});
  ASSERT_TRUE(bool(Renamed)) << llvm::toString(Renamed.takeError());
  EXPECT_THAT(Renamed->LocalChanges, ElementsAreArray(Control.ranges()));
}

TEST(RenameTest, MacroLinkGroupScansRecordingInvocation) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The outer macro links two tokens of a nested invocation, which it never
  // expands. The group rename asks about the tokens spelled like the group
  // in the invocation that recorded the links, the outer one: it reported an
  // error, and nothing proves its third `name`, outside the nested
  // invocation.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro outer_err(token_sequence ts) { (void)mx::__link(ts[4], ts[3]); (void)mx::__error(ts[0], "bad"); return @@{ 0 }; }
int n = outer_err!(lnk!(na^me name) $third[[name]]); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "title", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("third"),
                         "the invocation reported an error and the token has "
                         "no record"));

  // Control: an outer invocation that expanded proves its third `name`.
  Annotations Control(std::string(MacroLinkPrelude) + R"cpp(
__macro outer(token_sequence ts) { (void)mx::__link(ts[4], ts[3]); return @@{ 0 }; }
int n = outer!(lnk!([[na^me]] [[name]]) name);
)cpp");
  TestTU ControlTU = macroRecordTU(Control);
  ParsedAST ControlAST = ControlTU.build();
  auto Renamed = rename(
      {Control.point(), "title", ControlAST, testPath(ControlTU.Filename)});
  ASSERT_TRUE(bool(Renamed)) << llvm::toString(Renamed.takeError());
  EXPECT_THAT(Renamed->LocalChanges, ElementsAreArray(Control.ranges()));
}

TEST(RenameTest, MacroLinkDisagreeRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Two expansions link the use to different definitions.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro dep_link(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
  (void)mx::__link(ts[2], two ? ts[1] : ts[0]);
  if (two)
    (void)mx::__error(ts[0], "two refused");
  return @@{ 1 };
}
template <int N> int pick_link() { return dep_link!(N, a b $u[[a]]); }
int p1 = pick_link<1>();
int p2 = pick_link<2>(); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result =
      rename({Code.range("u").start, "title", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath(TU.Filename), Code.range("u"),
                         "the links at the token disagree"));
}

TEST(RenameTest, MacroLinkSpellingDiffers) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int a = lnk!($abc[[a$abcp^bc]] $xyz[[x$xyzp^yz]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  for (auto [Point, Differs] :
       {std::pair{"abcp", "xyz"}, std::pair{"xyzp", "abc"}}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "title", AST, Path});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(Path, Code.range(Differs),
                           "the linked tokens are spelled differently"));
  }
}

TEST(RenameTest, MacroLinkThroughPPArgument) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
int b = ID(lnk!([[na^me]] [[name]]));
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  auto Result = rename({Code.point(), "title", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  EXPECT_THAT(Result->LocalChanges, ElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroLinkRootRenameThroughRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The definition's record renames lib::target through it, but the token is
  // not spelled `target`: it names no declaration that a rename may edit,
  // and it is no DSL-local name either. Every rename refuses at it, with
  // slice 2's reason.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro lnk_rt(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target, true); (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int c = lnk_rt!($r[[t$rp^gt]] t$up^gt);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  for (llvm::StringRef Point : {"up", "rp", "tdeclp"}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "renamed", AST, Path});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(Path, Code.range("r"),
                           "the token's spelling differs from 'target'"));
  }
}

TEST(RenameTest, MacroLinkCanonicalDeclaration) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The definition's record names an explicit specialization, which a
  // reference record keeps as itself, so linkedDeclaration returns it. A
  // rename of it renames its template: from the linked use, the rename is
  // the one from the template's declaration.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
namespace lib {
template <class T> struct [[b$declp^ox]] {};
template <> struct [[box]]<char> {};
}
__macro lnk_spec(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::box<char>, true); (void)mx::__link(ts[1], ts[0]); return @@{ 0 }; }
int a = lnk_spec!($r[[box]] $u[[b$up^ox]]);
lib::[[box]]<int> b;
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto Root =
      sourceLocationInMainFile(AST.getSourceManager(), Code.range("r").start);
  ASSERT_TRUE(bool(Root)) << llvm::toString(Root.takeError());
  const NamedDecl *Linked = linkedDeclaration(AST, *Root);
  ASSERT_TRUE(Linked);
  EXPECT_TRUE(isa<ClassTemplateSpecializationDecl>(Linked));
  auto FromDecl = rename({Code.point("declp"), "renamed", AST, Path});
  ASSERT_TRUE(bool(FromDecl)) << llvm::toString(FromDecl.takeError());
  auto FromUse = rename({Code.point("up"), "renamed", AST, Path});
  ASSERT_TRUE(bool(FromUse)) << llvm::toString(FromUse.takeError());
  std::vector<Range> Expected = Code.ranges();
  Expected.push_back(Code.range("r"));
  Expected.push_back(Code.range("u"));
  EXPECT_THAT(FromDecl->LocalChanges, UnorderedElementsAreArray(Expected));
  EXPECT_THAT(FromUse->LocalChanges, UnorderedElementsAreArray(Expected));
}

TEST(RenameTest, MacroLinkNonNameTokens) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Only a name is renamed. At a linked token that is no identifier or
  // keyword (a number, a punctuator), rename refuses as it does at the same
  // token of an unlinked invocation, and edits nothing. The same macro on
  // names renames.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro nolink(token_sequence ts) { return @@{ 0 }; }
int a = lnk!($num[[1]] 1);
int b = nolink!($numc[[1]] 1);
int c = lnk!($pun[[(]] ));
int d = nolink!($punc[[(]] ));
int e = lnk!([[x$xp^x]] [[xx]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto ErrorOf = [](llvm::Expected<RenameResult> R) {
    return R ? std::string("(renamed)") : llvm::toString(R.takeError());
  };
  for (auto [Linked, Unlinked] :
       {std::pair{"num", "numc"}, std::pair{"pun", "punc"}}) {
    SCOPED_TRACE(Linked);
    std::string PlainError =
        ErrorOf(rename({Code.range(Unlinked).start, "title", AST, Path}));
    EXPECT_EQ(PlainError,
              "Cannot rename symbol: there is no symbol at the given location");
    EXPECT_EQ(ErrorOf(rename({Code.range(Linked).start, "title", AST, Path})),
              PlainError);
  }
  auto Names = rename({Code.point("xp"), "title", AST, Path});
  ASSERT_TRUE(bool(Names)) << llvm::toString(Names.takeError());
  EXPECT_THAT(Names->LocalChanges, ElementsAreArray(Code.ranges()));
}

TEST(RenameTest, MacroLinkAnchorRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The definition is spliced as lib::target (an anchor) and has no reference
  // record: a group rename would edit a reference to lib::target without
  // renaming it, so it refuses there. Renaming lib::target takes the group
  // along. A reference record without rename_through decides the token
  // instead (K3 beats an anchor): that group is renamed.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro anchor_lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ ((void)lib::\(ts[0]), 0) }; }
__macro anchor_lnk_ref(token_sequence ts) { (void)mx::__refers_to(ts[0], @@lib::target); (void)mx::__link(ts[1], ts[0]); return @@{ ((void)lib::\(ts[0]), 0) }; }
int c = anchor_lnk!($def[[target]] $use[[tar$usep^get]]);
int d = anchor_lnk_ref!($rdef[[target]] $ruse[[tar$rusep^get]]);
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto FromUse = rename({Code.point("usep"), "title", AST, Path});
  ASSERT_FALSE(FromUse);
  EXPECT_EQ(llvm::toString(FromUse.takeError()),
            macroRefusal(Path, Code.range("def"),
                         "the token refers to 'lib::target', which is not "
                         "renamed"));
  auto FromDecl = rename({Code.point("tdeclp"), "renamed", AST, Path});
  ASSERT_TRUE(bool(FromDecl)) << llvm::toString(FromDecl.takeError());
  EXPECT_THAT(
      FromDecl->LocalChanges,
      ElementsAre(Code.range("tdecl"), Code.range("def"), Code.range("use")));
  auto Recorded = rename({Code.point("rusep"), "title", AST, Path});
  ASSERT_TRUE(bool(Recorded)) << llvm::toString(Recorded.takeError());
  EXPECT_THAT(Recorded->LocalChanges,
              ElementsAre(Code.range("rdef"), Code.range("ruse")));
}

TEST(RenameTest, MacroLinkJoinSpellingDiffers) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The variable's rename edits the definition, whose group has a use
  // spelled differently: the join refuses at it.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
vars!($d[[z$dp^z]] $y[[y$yp^y]]);
int o = z$cp^z;
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  for (llvm::StringRef Point : {"cp", "dp", "yp"}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "renamed", AST, Path});
    ASSERT_FALSE(Result);
    EXPECT_EQ(llvm::toString(Result.takeError()),
              macroRefusal(Path, Code.range("y"),
                           "the linked tokens are spelled differently"));
  }
}

TEST(RenameTest, MacroLinkJoinDisagreeRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // lib::target's rename edits the token its records rename through, which
  // is a member of a group whose links disagree: the join refuses at it.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
__macro dep_link_rt(int n, token_sequence ts) {
  (void)std::meta::expand_at_instantiation();
  const bool two = std::meta::is_constant_expression(n) && std::meta::extract<int>(std::meta::constant_of(n)) == 2;
  (void)mx::__refers_to(ts[0], @@lib::target, true);
  (void)mx::__link(ts[2], two ? ts[1] : ts[0]);
  if (two)
    (void)mx::__error(ts[0], "two refused");
  return @@{ 1 };
}
template <int N> int pick_link() { return dep_link_rt!(N, $r[[target]] b c); }
int p1 = pick_link<1>();
int p2 = pick_link<2>(); // error-ok
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  auto Result = rename({Code.point("tdeclp"), "renamed", AST, Path});
  ASSERT_FALSE(Result);
  EXPECT_EQ(
      llvm::toString(Result.takeError()),
      macroRefusal(Path, Code.range("r"), "the links at the token disagree"));
}

TEST(RenameTest, MacroLinkJoinRefusesMemberOfAnotherDeclaration) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The variable's rename joins the group its declaration defines. A use of
  // that group refers to another declaration, through its own rename_through
  // record (zz) or as an AST reference with no record (yy): the join would
  // edit it without renaming that declaration, so it refuses there.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
namespace lib { int zz = 2; int yy = 3; }
__macro vars_rt(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__refers_to(ts[1], @@lib::zz, true); return @@{ int \(ts[0]) = 1; }; }
__macro vars_anchor(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ int \(ts[0]) = lib::\(ts[1]); }; }
vars_rt!(z$rdp^z $ru[[z$rup^z]]);
vars_anchor!(y$adp^y $au[[y$aup^y]]);
int o = z$rcp^z + y$acp^y;
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  for (auto [Point, Member, Name] :
       {std::tuple{"rdp", "ru", "lib::zz"}, std::tuple{"rup", "ru", "lib::zz"},
        std::tuple{"rcp", "ru", "lib::zz"}, std::tuple{"adp", "au", "lib::yy"},
        std::tuple{"aup", "au", "lib::yy"},
        std::tuple{"acp", "au", "lib::yy"}}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "renamed", AST, Path});
    std::string Got;
    if (Result) {
      llvm::raw_string_ostream OS(Got);
      OS << "(renamed";
      for (const Range &R : Result->LocalChanges)
        OS << " " << R;
      OS << ")";
    } else {
      Got = llvm::toString(Result.takeError());
    }
    EXPECT_EQ(Got,
              macroRefusal(Path, Code.range(Member),
                           llvm::formatv("the token refers to '{0}', which "
                                         "is not renamed",
                                         Name)
                               .str()));
  }
}

TEST(RenameTest, MacroLinkJoinKeepsMemberOfRenamedDeclaration) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A use that refers to the renamed declaration itself, through its own
  // rename_through record naming a redeclaration (zz) or as an AST reference
  // (yy), is the rename's: the join edits it.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
extern int $zext[[zz]];
__macro vars_rt_self(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); (void)mx::__refers_to(ts[1], @@::zz, true); return @@{ int \(ts[0]) = 1; }; }
__macro vars_anchor_self(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return @@{ int \(ts[0]) = 1; int copy = \(ts[1]); }; }
vars_rt_self!($zd[[z$zdp^z]] $zu[[z$zup^z]]);
vars_anchor_self!($yd[[y$ydp^y]] $yu[[y$yup^y]]);
int o = $zc[[z$zcp^z]] + $yc[[y$ycp^y]];
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  std::string Path = testPath(TU.Filename);
  // The use's own record renames zz through it.
  auto Use =
      sourceLocationInMainFile(AST.getSourceManager(), Code.range("zu").start);
  ASSERT_TRUE(bool(Use)) << llvm::toString(Use.takeError());
  MacroRecordTable::ReferenceLookup Recorded =
      AST.getMacroRecordTable().referenceAt(*Use, AST.getSourceManager());
  ASSERT_TRUE(Recorded.Ref);
  EXPECT_TRUE(Recorded.Ref->RenameThrough);
  EXPECT_EQ(Recorded.Ref->Entity->getQualifiedNameAsString(), "zz");
  for (llvm::StringRef Point : {"zdp", "zup", "zcp"}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "renamed", AST, Path});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(Result->LocalChanges,
                ElementsAre(Code.range("zext"), Code.range("zd"),
                            Code.range("zu"), Code.range("zc")));
  }
  for (llvm::StringRef Point : {"ydp", "yup", "ycp"}) {
    SCOPED_TRACE(Point);
    auto Result = rename({Code.point(Point), "renamed", AST, Path});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_THAT(
        Result->LocalChanges,
        ElementsAre(Code.range("yd"), Code.range("yu"), Code.range("yc")));
  }
}

TEST(RenameTest, MacroLinkLinkedDeclarationTarget) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A rename at a member of a group whose definition names a declaration is
  // the declaration's, and its target is the member at the cursor.
  Annotations Code(std::string(MacroLinkPrelude) + R"cpp(
vars!($d[[z$dp^z]] $u[[z$up^z]]);
int o = zz;
)cpp");
  TestTU TU = macroRecordTU(Code);
  ParsedAST AST = TU.build();
  for (auto [Point, Member] : {std::pair{"dp", "d"}, std::pair{"up", "u"}}) {
    SCOPED_TRACE(Point);
    auto Result =
        rename({Code.point(Point), "renamed", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_EQ(Result->Target, Code.range(Member));
    EXPECT_EQ(Result->Placeholder, "zz");
  }
}

TEST(RenameTest, PatternMatching) {
  // The variables a pattern declares are renamed with all their uses.
  llvm::StringRef Tests[] = {
      R"cpp(
        int f(int x) {
          return match (x) { case auto [[y^y]] if ([[yy]] > 5) => [[yy]]; case _ => 0; };
        }
      )cpp",
      R"cpp(
        int f(int x) {
          return match (x) { case auto [[yy]] if ([[yy]] > 5) => [[y^y]]; case _ => 0; };
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p) {
          if (case [0, auto [[b^b]]] = p) return [[bb]];
          return 0;
        }
      )cpp",
      // The subject.
      R"cpp(
        int f(int [[su^b]]) {
          return match ([[sub]]) { case 0 => 1; case _ => [[sub]]; };
        }
      )cpp",
      // The alternatives of an or-pattern declare one variable: renaming it
      // from any of its declarations or from a use edits all of them (#608).
      R"cpp(
        struct P { int a, b; };
        int f(P p) {
          if (case [0, int [[v^v]]] or [int [[vv]], 0] = p) return [[vv]];
          return 0;
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p) {
          if (case [0, int [[vv]]] or [int [[v^v]], 0] = p) return [[vv]];
          return 0;
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p) {
          if (case [0, int [[vv]]] or [int [[vv]], 0] = p) return [[v^v]];
          return 0;
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p) {
          return match (p) {
            case [0, int [[v^v]]] or [int [[vv]], 0] => [[vv]];
            case _ => 0;
          };
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p) {
          return match (p) {
            case [0, int [[vv]]] or [int [[v^v]], 0] => [[vv]];
            case _ => 0;
          };
        }
      )cpp",
      // A condition of this kind in the handler of another: the uses inside
      // the inner handler belong to the declarations around it (#606).
      R"cpp(
        struct P { int a, b; };
        int f(P p, P q, int [[x^x]]) {
          if (case [0, int vv] or [int vv, 0] = p) {
            if (case [1, int ww] or [int ww, 1] = q)
              return [[xx]] + vv + ww;
          }
          return 0;
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p, P q) {
          if (case [0, int [[vv]]] or [int [[vv]], 0] = p) {
            if (case [1, int ww] or [int ww, 1] = q)
              return [[v^v]] + ww;
          }
          return 0;
        }
      )cpp",
      R"cpp(
        struct P { int a, b; };
        int f(P p, P q) {
          if (case [0, int vv] or [int vv, 0] = p) {
            if (case [1, int [[ww]]] or [int [[ww]], 1] = q)
              return vv + [[w^w]];
          }
          return 0;
        }
      )cpp",
  };
  llvm::StringRef NewName = "NewName";
  for (llvm::StringRef T : Tests) {
    SCOPED_TRACE(T);
    Annotations Code(T);
    auto TU = TestTU::withCode(Code.code());
    TU.ExtraArgs.push_back("-std=c++2d");
    auto AST = TU.build();
    auto Index = TU.index();
    for (const auto &RenamePos : Code.points()) {
      auto RenameResult =
          rename({RenamePos, NewName, AST, testPath(TU.Filename),
                  getVFSFromAST(AST), Index.get()});
      ASSERT_TRUE(bool(RenameResult)) << RenameResult.takeError();
      ASSERT_EQ(1u, RenameResult->GlobalChanges.size());
      EXPECT_EQ(
          applyEdits(std::move(RenameResult->GlobalChanges)).front().second,
          expectedResult(Code, NewName));
    }
  }
}

TEST(RenameTest, DocCommentLinks) {
  // The links in doc comments ("[Red]") name declarations, and are shown as
  // references, but renaming does not go through them: a rename edits the
  // code, and the text of a comment stays what its author wrote (#598).
  llvm::StringRef Tests[] = {
      R"cpp(
        /// See [Red], [`Green`] and [text][Red].
        enum Color { [[Re^d]], Green };
        /// And [Red] again.
        Color use() { return [[Red]]; }
      )cpp",
      R"cpp(
        struct [[Wi^dget]] { void run(); };
        /// A [Widget], a [`Widget`] and the [method][Widget::run].
        void use([[Widget]] w);
      )cpp",
  };
  llvm::StringRef NewName = "NewName";
  for (llvm::StringRef T : Tests) {
    SCOPED_TRACE(T);
    Annotations Code(T);
    auto TU = TestTU::withCode(Code.code());
    auto AST = TU.build();
    auto Index = TU.index();
    auto RenameResult =
        rename({Code.point(), NewName, AST, testPath(TU.Filename),
                getVFSFromAST(AST), Index.get()});
    ASSERT_TRUE(bool(RenameResult)) << RenameResult.takeError();
    ASSERT_EQ(1u, RenameResult->GlobalChanges.size());
    // Only the annotated ranges change: the links are text.
    EXPECT_EQ(applyEdits(std::move(RenameResult->GlobalChanges)).front().second,
              expectedResult(Code, NewName));
  }

  // From a link there is nothing to rename: it is not an identifier.
  Annotations Code(R"cpp(
    /// See [Re$link^d].
    enum Color { Red, Green };
  )cpp");
  auto TU = TestTU::withCode(Code.code());
  auto AST = TU.build();
  auto Index = TU.index();
  auto RenameResult =
      rename({Code.point("link"), "NewName", AST, testPath(TU.Filename),
              getVFSFromAST(AST), Index.get()});
  EXPECT_FALSE(bool(RenameResult));
  if (!RenameResult)
    llvm::consumeError(RenameResult.takeError());
}

TEST(RenameTest, ObjCWithinFileRename) {
  struct TestCase {
    /// Annotated source code that should be renamed. Every point (indicated by
    /// `^`) will be used as a rename location.
    llvm::StringRef Input;
    /// The new name that should be given to the rename locaitons.
    llvm::StringRef NewName;
    /// The expected rename source code or `nullopt` if we expect rename to
    /// fail.
    std::optional<llvm::StringRef> Expected;
  };
  TestCase Tests[] = {// Simple rename
                      {
                          // Input
                          R"cpp(
        @interface Foo
        - (int)performA^ction:(int)action w^ith:(int)value;
        @end
        @implementation Foo
        - (int)performAc^tion:(int)action w^ith:(int)value {
          return [self performAction:action with:value];
        }
        @end
      )cpp",
                          // New name
                          "performNewAction:by:",
                          // Expected
                          R"cpp(
        @interface Foo
        - (int)performNewAction:(int)action by:(int)value;
        @end
        @implementation Foo
        - (int)performNewAction:(int)action by:(int)value {
          return [self performNewAction:action by:value];
        }
        @end
      )cpp",
                      },
                      // Rename selector with macro
                      {
                          // Input
                          R"cpp(
        #define mySelector - (int)performAction:(int)action with:(int)value
        @interface Foo
        ^mySelector;
        @end
        @implementation Foo
        mySelector {
          return [self performAction:action with:value];
        }
        @end
      )cpp",
                          // New name
                          "performNewAction:by:",
                          // Expected error
                          std::nullopt,
                      },
                      // Rename selector in macro definition
                      {
                          // Input
                          R"cpp(
        #define mySelector - (int)perform^Action:(int)action with:(int)value
        @interface Foo
        mySelector;
        @end
        @implementation Foo
        mySelector {
          return [self performAction:action with:value];
        }
        @end
      )cpp",
                          // New name
                          "performNewAction:by:",
                          // Expected error
                          std::nullopt,
                      },
                      // Don't rename `@selector`
                      // `@selector` is not tied to a single selector. Eg. there
                      // might be multiple
                      // classes in the codebase that implement that selector.
                      // It's thus more like
                      // a string literal and we shouldn't rename it.
                      {
                          // Input
                          R"cpp(
        @interface Foo
        - (void)performA^ction:(int)action with:(int)value;
        @end
        @implementation Foo
        - (void)performAction:(int)action with:(int)value {
          SEL mySelector = @selector(performAction:with:);
        }
        @end
      )cpp",
                          // New name
                          "performNewAction:by:",
                          // Expected
                          R"cpp(
        @interface Foo
        - (void)performNewAction:(int)action by:(int)value;
        @end
        @implementation Foo
        - (void)performNewAction:(int)action by:(int)value {
          SEL mySelector = @selector(performAction:with:);
        }
        @end
      )cpp",
                      },
                      // Fail if rename initiated inside @selector
                      {
                          // Input
                          R"cpp(
        @interface Foo
        - (void)performAction:(int)action with:(int)value;
        @end
        @implementation Foo
        - (void)performAction:(int)action with:(int)value {
          SEL mySelector = @selector(perfo^rmAction:with:);
        }
        @end
      )cpp",
                          // New name
                          "performNewAction:by:",
                          // Expected
                          std::nullopt,
                      }};
  for (TestCase T : Tests) {
    SCOPED_TRACE(T.Input);
    Annotations Code(T.Input);
    auto TU = TestTU::withCode(Code.code());
    TU.ExtraArgs.push_back("-xobjective-c");
    auto AST = TU.build();
    auto Index = TU.index();
    for (const auto &RenamePos : Code.points()) {
      auto RenameResult =
          rename({RenamePos, T.NewName, AST, testPath(TU.Filename),
                  getVFSFromAST(AST), Index.get()});
      if (std::optional<StringRef> Expected = T.Expected) {
        ASSERT_TRUE(bool(RenameResult)) << RenameResult.takeError();
        ASSERT_EQ(1u, RenameResult->GlobalChanges.size());
        EXPECT_EQ(
            applyEdits(std::move(RenameResult->GlobalChanges)).front().second,
            *Expected);
      } else {
        ASSERT_FALSE(bool(RenameResult));
        consumeError(RenameResult.takeError());
      }
    }
  }
}

TEST(RenameTest, RequiresExpressionParameter) {
  // A requires-expression parameter is only visible inside the
  // requires-expression, so it is renamed like a function-local symbol.
  Annotations Code(R"cpp(
    template <class Context>
    concept CanChangeBudget = requires(Context &[[^c]]) {
      [[c]].config();
      requires sizeof([[c]]) > 0;
    };
    template <class T>
    concept Other = requires(T c) { c.other(); };
  )cpp");
  for (llvm::StringRef Filename : {"main.cpp", "header.h"}) {
    SCOPED_TRACE(Filename);
    TestTU TU = TestTU::withCode(Code.code());
    TU.Filename = Filename.str();
    if (Filename.ends_with(".h"))
      TU.ExtraArgs.push_back("-xc++-header");
    TU.ExtraArgs.push_back("-std=c++20");
    auto AST = TU.build();
    auto Result = rename({Code.point(), "context", AST, testPath(TU.Filename)});
    ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
    EXPECT_EQ(applyEdits(std::move(Result->GlobalChanges)).front().second,
              expectedResult(Code, "context"));
  }
}

TEST(RenameTest, Renameable) {
  struct Case {
    const char *Code;
    const char* ErrorMessage; // null if no error
    bool IsHeaderFile;
    llvm::StringRef NewName = "MockName";
  };
  const bool HeaderFile = true;
  Case Cases[] = {
      {R"cpp(// allow -- function-local
        void f(int [[Lo^cal]]) {
          [[Local]] = 2;
        }
      )cpp",
       nullptr, HeaderFile},

      {R"cpp(// disallow -- symbol in anonymous namespace in header is not indexable.
        namespace {
        class Unin^dexable {};
        }
      )cpp",
       "not eligible for indexing", HeaderFile},

      {R"cpp(// disallow - category rename.
        @interface Foo
        @end
        @interface Foo (Cate^gory)
        @end
      )cpp",
       "Cannot rename symbol: there is no symbol at the given location",
       HeaderFile},

      {
          R"cpp(
         #define MACRO 1
         int s = MAC^RO;
       )cpp",
          "not a supported kind", HeaderFile},

      {
          R"cpp(
        struct X { X operator++(int); };
        void f(X x) {x+^+;})cpp",
          "no symbol", HeaderFile},

      {R"cpp(
         @interface Foo {}
         - (int)[[fo^o]]:(int)x;
         @end
       )cpp",
       nullptr, HeaderFile, "newName:"},
      {R"cpp(//disallow as : count must match
         @interface Foo {}
         - (int)fo^o:(int)x;
         @end
       )cpp",
       "invalid name: the chosen name \"MockName\" is not a valid identifier",
       HeaderFile},
      {R"cpp(
         @interface Foo {}
         - (int)[[o^ne]]:(int)one two:(int)two;
         @end
       )cpp",
       nullptr, HeaderFile, "a:two:"},
      {R"cpp(
         @interface Foo {}
         - (int)[[o^ne]]:(int)one [[two]]:(int)two;
         @end
       )cpp",
       nullptr, HeaderFile, "a:b:"},
      {R"cpp(
         @interface Foo {}
         - (int)o^ne:(int)one [[two]]:(int)two;
         @end
       )cpp",
       nullptr, HeaderFile, "one:three:"},

      {R"cpp(
         void foo(int);
         void foo(char);
         template <typename T> void f(T t) {
           fo^o(t);
         })cpp",
       "multiple symbols", !HeaderFile},

      {R"cpp(// disallow rename on unrelated token.
         cl^ass Foo {};
       )cpp",
       "no symbol", !HeaderFile},

      {R"cpp(// disallow rename on unrelated token.
         temp^late<typename T>
         class Foo {};
       )cpp",
       "no symbol", !HeaderFile},

      {R"cpp(
        namespace {
        int Conflict;
        int Va^r;
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        int Conflict;
        int Va^r;
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        class Foo {
          int Conflict;
          int Va^r;
        };
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        enum E {
          Conflict,
          Fo^o,
        };
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        int Conflict;
        enum E { // transparent context.
          F^oo,
        };
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          bool Whatever;
          int V^ar;
          char Conflict;
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          if (int Conflict = 42) {
            int V^ar;
          }
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          if (int Conflict = 42) {
          } else {
            bool V^ar;
          }
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          if (int V^ar = 42) {
          } else {
            bool Conflict;
          }
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          while (int V^ar = 10) {
            bool Conflict = true;
          }
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          for (int Something = 9000, Anything = 14, Conflict = 42; Anything > 9;
               ++Something) {
            int V^ar;
          }
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func() {
          for (int V^ar = 14, Conflict = 42;;) {
          }
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func(int Conflict) {
          bool V^ar;
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        void func(int Var);

        void func(int V^ar) {
          bool Conflict;
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(// No conflict: only forward declaration's argument is renamed.
        void func(int [[V^ar]]);

        void func(int Var) {
          bool Conflict;
        }
      )cpp",
       nullptr, !HeaderFile, "Conflict"},

      {R"cpp(
        void func(int V^ar, int Conflict) {
        }
      )cpp",
       "conflict", !HeaderFile, "Conflict"},

      {R"cpp(
        struct conflict {};
        enum v^ar {};
      )cpp",
       "conflict", !HeaderFile, "conflict"},

      {R"cpp(
        struct conflict {};
        int [[v^ar]];
      )cpp",
       nullptr, !HeaderFile, "conflict"},

      {R"cpp(
        enum conflict {};
        int [[v^ar]];
      )cpp",
       nullptr, !HeaderFile, "conflict"},

      {R"cpp(
        void func(int conflict) {
          struct [[t^ag]] {};
        }
      )cpp",
       nullptr, !HeaderFile, "conflict"},

      {R"cpp(
        void func(void) {
          struct conflict {};
          int [[v^ar]];
        }
      )cpp",
       nullptr, !HeaderFile, "conflict"},

      {R"cpp(
        void func(int);
        void [[o^therFunc]](double);
      )cpp",
       nullptr, !HeaderFile, "func"},
      {R"cpp(
        struct S {
          void func(int);
          void [[o^therFunc]](double);
        };
      )cpp",
       nullptr, !HeaderFile, "func"},

      {R"cpp(
        int V^ar;
      )cpp",
       "\"const\" is a keyword", !HeaderFile, "const"},

      {R"cpp(// Trying to rename into the same name, SameName == SameName.
        void func() {
          int S^ameName;
        }
      )cpp",
       "new name is the same", !HeaderFile, "SameName"},
      {R"cpp(// Ensure it doesn't associate base specifier with base name.
        struct A {};
        struct B : priv^ate A {};
      )cpp",
       "Cannot rename symbol: there is no symbol at the given location", false},
      {R"cpp(// Ensure it doesn't associate base specifier with base name.
        /*error-ok*/
        struct A {
          A() : inva^lid(0) {}
        };
      )cpp",
       "no symbol", false},

      {R"cpp(// FIXME we probably want to rename both overloads here,
             // but renaming currently assumes there's only a
             // single canonical declaration.
        namespace ns { int foo(int); char foo(char); }
        using ns::^foo;
      )cpp",
       "there are multiple symbols at the given location", !HeaderFile},

      {R"cpp(
        void test() {
          // no crash
          using namespace std;
          int [[V^ar]];
        }
      )cpp",
       nullptr, !HeaderFile},
  };

  for (const auto& Case : Cases) {
    SCOPED_TRACE(Case.Code);
    Annotations T(Case.Code);
    TestTU TU = TestTU::withCode(T.code());
    TU.ExtraArgs.push_back("-fno-delayed-template-parsing");
    if (Case.IsHeaderFile) {
      // We open the .h file as the main file.
      TU.Filename = "test.h";
      // Parsing the .h file as C++ include.
      TU.ExtraArgs.push_back("-xobjective-c++-header");
    }
    auto AST = TU.build();
    llvm::StringRef NewName = Case.NewName;
    auto Results = rename({T.point(), NewName, AST, testPath(TU.Filename)});
    bool WantRename = true;
    if (T.ranges().empty())
      WantRename = false;
    if (!WantRename) {
      assert(Case.ErrorMessage && "Error message must be set!");
      EXPECT_FALSE(Results)
          << "expected rename returned an error: " << T.code();
      auto ActualMessage = llvm::toString(Results.takeError());
      EXPECT_THAT(ActualMessage, testing::HasSubstr(Case.ErrorMessage));
    } else {
      EXPECT_TRUE(bool(Results)) << "rename returned an error: "
                                 << llvm::toString(Results.takeError());
      EXPECT_EQ(Results->LocalChanges, T.ranges());
    }
  }
}

MATCHER_P(newText, T, "") { return arg.newText == T; }

TEST(RenameTest, IndexMergeMainFile) {
  Annotations Code("int ^x();");
  TestTU TU = TestTU::withCode(Code.code());
  TU.Filename = "main.cc";
  auto AST = TU.build();

  auto Main = testPath("main.cc");
  auto InMemFS = llvm::makeIntrusiveRefCnt<llvm::vfs::InMemoryFileSystem>();
  InMemFS->addFile(testPath("main.cc"), 0,
                   llvm::MemoryBuffer::getMemBuffer(Code.code()));
  InMemFS->addFile(testPath("other.cc"), 0,
                   llvm::MemoryBuffer::getMemBuffer(Code.code()));

  auto Rename = [&](const SymbolIndex *Idx) {
    RenameInputs Inputs{Code.point(),
                        "xPrime",
                        AST,
                        Main,
                        Idx ? createOverlay(getVFSFromAST(AST), InMemFS)
                            : nullptr,
                        Idx,
                        RenameOptions()};
    auto Results = rename(Inputs);
    EXPECT_TRUE(bool(Results)) << llvm::toString(Results.takeError());
    return std::move(*Results);
  };

  // We do not expect to see duplicated edits from AST vs index.
  auto Results = Rename(TU.index().get());
  EXPECT_THAT(Results.GlobalChanges.keys(), ElementsAre(Main));
  EXPECT_THAT(Results.GlobalChanges[Main].asTextEdits(),
              ElementsAre(newText("xPrime")));

  // Sanity check: we do expect to see index results!
  TU.Filename = "other.cc";
  Results = Rename(TU.index().get());
  EXPECT_THAT(Results.GlobalChanges.keys(),
              UnorderedElementsAre(Main, testPath("other.cc")));

#ifdef CLANGD_PATH_CASE_INSENSITIVE
  // On case-insensitive systems, no duplicates if AST vs index case differs.
  // https://github.com/clangd/clangd/issues/665
  TU.Filename = "MAIN.CC";
  Results = Rename(TU.index().get());
  EXPECT_THAT(Results.GlobalChanges.keys(), ElementsAre(Main));
  EXPECT_THAT(Results.GlobalChanges[Main].asTextEdits(),
              ElementsAre(newText("xPrime")));
#endif
}

TEST(RenameTest, MainFileReferencesOnly) {
  // filter out references not from main file.
  llvm::StringRef Test =
      R"cpp(
        void test() {
          int [[fo^o]] = 1;
          // rename references not from main file are not included.
          #include "foo.inc"
        })cpp";

  Annotations Code(Test);
  auto TU = TestTU::withCode(Code.code());
  TU.AdditionalFiles["foo.inc"] = R"cpp(
      #define Macro(X) X
      &Macro(foo);
      &foo;
    )cpp";
  auto AST = TU.build();
  llvm::StringRef NewName = "abcde";

  auto RenameResult =
      rename({Code.point(), NewName, AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(RenameResult)) << RenameResult.takeError() << Code.point();
  ASSERT_EQ(1u, RenameResult->GlobalChanges.size());
  EXPECT_EQ(applyEdits(std::move(RenameResult->GlobalChanges)).front().second,
            expectedResult(Code, NewName));
}

TEST(RenameTest, NoRenameOnSymbolsFromSystemHeaders) {
  llvm::StringRef Test =
      R"cpp(
        #include <cstdlib>
        #include <system>

        SystemSym^bol abc;
        syst^emns::Value value;

        void foo() { at^oi("9000"); }
        )cpp";

  Annotations Code(Test);
  auto TU = TestTU::withCode(Code.code());
  TU.AdditionalFiles["system"] = R"cpp(
    class SystemSymbol {};
    namespace systemns { struct Value {}; }
    )cpp";
  TU.AdditionalFiles["cstdlib"] = R"cpp(
    int atoi(const char *str);
    )cpp";
  TU.ExtraArgs = {"-isystem", testRoot()};
  auto AST = TU.build();
  llvm::StringRef NewName = "abcde";

  // Clangd will not allow renaming symbols from the system headers for
  // correctness.
  for (auto &Point : Code.points()) {
    auto Results = rename({Point, NewName, AST, testPath(TU.Filename)});
    EXPECT_FALSE(Results) << "expected rename returned an error: "
                          << Code.code();
    auto ActualMessage = llvm::toString(Results.takeError());
    EXPECT_THAT(ActualMessage, testing::HasSubstr("not a supported kind"));
  }
}

TEST(RenameTest, ProtobufSymbolIsExcluded) {
  Annotations Code("Prot^obuf buf;");
  auto TU = TestTU::withCode(Code.code());
  TU.HeaderCode =
      R"cpp(// Generated by the protocol buffer compiler.  DO NOT EDIT!
      class Protobuf {};
      )cpp";
  TU.HeaderFilename = "protobuf.pb.h";
  auto AST = TU.build();
  auto Results = rename({Code.point(), "newName", AST, testPath(TU.Filename)});
  EXPECT_FALSE(Results);
  EXPECT_THAT(llvm::toString(Results.takeError()),
              testing::HasSubstr("not a supported kind"));
}

TEST(RenameTest, PrepareRename) {
  Annotations FooH("void func();");
  Annotations FooCC(R"cpp(
    #include "foo.h"
    void [[fu^nc]]() {}
  )cpp");
  std::string FooHPath = testPath("foo.h");
  std::string FooCCPath = testPath("foo.cc");
  MockFS FS;
  FS.Files[FooHPath] = std::string(FooH.code());
  FS.Files[FooCCPath] = std::string(FooCC.code());

  auto ServerOpts = ClangdServer::optsForTest();
  ServerOpts.BuildDynamicSymbolIndex = true;

  trace::TestTracer Tracer;
  MockCompilationDatabase CDB;
  ClangdServer Server(CDB, FS, ServerOpts);
  runAddDocument(Server, FooHPath, FooH.code());
  runAddDocument(Server, FooCCPath, FooCC.code());

  auto Results = runPrepareRename(Server, FooCCPath, FooCC.point(),
                                  /*NewName=*/std::nullopt, {});
  // Verify that for multi-file rename, we only return main-file occurrences.
  ASSERT_TRUE(bool(Results)) << Results.takeError();
  // We don't know the result is complete in prepareRename (passing a nullptr
  // index internally), so GlobalChanges should be empty.
  EXPECT_TRUE(Results->GlobalChanges.empty());
  EXPECT_THAT(FooCC.ranges(),
              testing::UnorderedElementsAreArray(Results->LocalChanges));

  // Name validation.
  Results = runPrepareRename(Server, FooCCPath, FooCC.point(),
                             /*NewName=*/std::string("int"), {});
  EXPECT_FALSE(Results);
  EXPECT_THAT(llvm::toString(Results.takeError()),
              testing::HasSubstr("keyword"));
  EXPECT_THAT(Tracer.takeMetric("rename_name_invalid", "Keywords"),
              ElementsAre(1));

  for (std::string BadIdent : {"foo!bar", "123foo", "😀@"}) {
    Results = runPrepareRename(Server, FooCCPath, FooCC.point(),
                               /*NewName=*/BadIdent, {});
    EXPECT_FALSE(Results);
    EXPECT_THAT(llvm::toString(Results.takeError()),
                testing::HasSubstr("identifier"));
    EXPECT_THAT(Tracer.takeMetric("rename_name_invalid", "BadIdentifier"),
                ElementsAre(1));
  }
  for (std::string GoodIdent : {"fooBar", "__foo$", "😀"}) {
    Results = runPrepareRename(Server, FooCCPath, FooCC.point(),
                               /*NewName=*/GoodIdent, {});
    EXPECT_TRUE(bool(Results));
  }
}

TEST(CrossFileRenameTests, DirtyBuffer) {
  Annotations FooCode("class [[Foo]] {};");
  std::string FooPath = testPath("foo.cc");
  Annotations FooDirtyBuffer("class [[Foo]] {};\n// this is dirty buffer");
  Annotations BarCode("void [[Bar]]() {}");
  std::string BarPath = testPath("bar.cc");
  // Build the index, the index has "Foo" references from foo.cc and "Bar"
  // references from bar.cc.
  FileSymbols FSymbols(IndexContents::All, true);
  FSymbols.update(FooPath, nullptr, buildRefSlab(FooCode, "Foo", FooPath),
                  nullptr, false);
  FSymbols.update(BarPath, nullptr, buildRefSlab(BarCode, "Bar", BarPath),
                  nullptr, false);
  auto Index = FSymbols.buildIndex(IndexType::Light);

  Annotations MainCode("class  [[Fo^o]] {};");
  auto MainFilePath = testPath("main.cc");
  llvm::IntrusiveRefCntPtr<llvm::vfs::InMemoryFileSystem> InMemFS =
      new llvm::vfs::InMemoryFileSystem;
  InMemFS->addFile(FooPath, 0,
                   llvm::MemoryBuffer::getMemBuffer(FooDirtyBuffer.code()));

  // Run rename on Foo, there is a dirty buffer for foo.cc, rename should
  // respect the dirty buffer.
  TestTU TU = TestTU::withCode(MainCode.code());
  auto AST = TU.build();
  llvm::StringRef NewName = "newName";
  auto Results =
      rename({MainCode.point(), NewName, AST, MainFilePath,
              createOverlay(getVFSFromAST(AST), InMemFS), Index.get()});
  ASSERT_TRUE(bool(Results)) << Results.takeError();
  EXPECT_THAT(
      applyEdits(std::move(Results->GlobalChanges)),
      UnorderedElementsAre(
          Pair(Eq(FooPath), Eq(expectedResult(FooDirtyBuffer, NewName))),
          Pair(Eq(MainFilePath), Eq(expectedResult(MainCode, NewName)))));

  // Run rename on Bar, there is no dirty buffer for the affected file bar.cc,
  // so we should read file content from VFS.
  MainCode = Annotations("void [[Bar]]() { [[B^ar]](); }");
  TU = TestTU::withCode(MainCode.code());
  // Set a file "bar.cc" on disk.
  TU.AdditionalFiles["bar.cc"] = std::string(BarCode.code());
  AST = TU.build();
  Results = rename({MainCode.point(), NewName, AST, MainFilePath,
                    createOverlay(getVFSFromAST(AST), InMemFS), Index.get()});
  ASSERT_TRUE(bool(Results)) << Results.takeError();
  EXPECT_THAT(
      applyEdits(std::move(Results->GlobalChanges)),
      UnorderedElementsAre(
          Pair(Eq(BarPath), Eq(expectedResult(BarCode, NewName))),
          Pair(Eq(MainFilePath), Eq(expectedResult(MainCode, NewName)))));

  // Run rename on a pagination index which couldn't return all refs in one
  // request, we reject rename on this case.
  class PaginationIndex : public SymbolIndex {
    bool refs(const RefsRequest &Req,
              llvm::function_ref<void(const Ref &)> Callback) const override {
      return true; // has more references
    }

    bool containedRefs(const ContainedRefsRequest &Req,
                       llvm::function_ref<void(const ContainedRefsResult &)>
                           Callback) const override {
      return false;
    }

    bool fuzzyFind(
        const FuzzyFindRequest &Req,
        llvm::function_ref<void(const Symbol &)> Callback) const override {
      return false;
    }
    void
    lookup(const LookupRequest &Req,
           llvm::function_ref<void(const Symbol &)> Callback) const override {}

    void relations(const RelationsRequest &Req,
                   llvm::function_ref<void(const SymbolID &, const Symbol &)>
                       Callback) const override {}

    void
    reverseRelations(const RelationsRequest &Req,
                     llvm::function_ref<void(const SymbolID &, const Symbol &)>
                         Callback) const override {}

    llvm::unique_function<IndexContents(llvm::StringRef) const>
    indexedFiles() const override {
      return [](llvm::StringRef) { return IndexContents::None; };
    }

    size_t estimateMemoryUsage() const override { return 0; }
  } PIndex;
  Results = rename({MainCode.point(), NewName, AST, MainFilePath,
                    createOverlay(getVFSFromAST(AST), InMemFS), &PIndex});
  EXPECT_FALSE(Results);
  EXPECT_THAT(llvm::toString(Results.takeError()),
              testing::HasSubstr("too many occurrences"));
}

TEST(RenameTest, TokenSequenceQuoteRefusalIgnoresCPPNumberSeparator) {
  Annotations MainCode("void target^(); int use() { target(); return 0; }");
  Annotations OtherCode(R"cpp(
    void target() {}
    void other() { [[target]](); }
    int n = 1'000;
    constexpr auto quote = @@{ target(); };
  )cpp");
  std::string MainPath = testPath("main.cc");
  std::string OtherPath = testPath("other.cc");
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.ExtraArgs.push_back("-std=c++29");
  TU.AdditionalFiles["other.cc"] = withReflectionOperator(OtherCode.code());
  auto AST = TU.build();

  const FunctionDecl *Target = nullptr;
  for (Decl *D : AST.getLocalTopLevelDecls())
    if (const auto *FD = dyn_cast<FunctionDecl>(D))
      if (FD->getName() == "target")
        Target = FD;
  ASSERT_NE(Target, nullptr);
  RefSlab::Builder Refs;
  std::string OtherURI = URI::create(OtherPath).toString();
  Refs.insert(getSymbolID(Target),
              refWithRange(OtherCode.ranges().front(), OtherURI));
  FileSymbols Symbols(IndexContents::All, true);
  Symbols.update(OtherPath, nullptr,
                 std::make_unique<RefSlab>(std::move(Refs).build()), nullptr,
                 false);
  auto Index = Symbols.buildIndex(IndexType::Light);
  auto Results = rename({MainCode.point(), "renamed", AST, MainPath,
                         getVFSFromAST(AST), Index.get()});
  ASSERT_FALSE(Results);
  std::string Message = llvm::toString(Results.takeError());
  EXPECT_THAT(Message, testing::HasSubstr(OtherPath));
  EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
}

TEST(CrossFileRenameTests, TokenSequenceQuoteRefusesRename) {
  Annotations MainCode("void target^(); int use() { target(); return 0; }");
  Annotations OtherCode(R"cpp(
    void target() {}
    void other() { [[target]](); }
    constexpr auto quote = @@{ target(); };
  )cpp");
  std::string MainPath = testPath("main.cc");
  std::string OtherPath = testPath("other.cc");
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.AdditionalFiles["other.cc"] = withReflectionOperator(OtherCode.code());
  auto AST = TU.build();

  const FunctionDecl *Target = nullptr;
  for (Decl *D : AST.getLocalTopLevelDecls())
    if (const auto *FD = dyn_cast<FunctionDecl>(D))
      if (FD->getName() == "target")
        Target = FD;
  ASSERT_NE(Target, nullptr);
  RefSlab::Builder Refs;
  std::string OtherURI = URI::create(OtherPath).toString();
  Refs.insert(getSymbolID(Target),
              refWithRange(OtherCode.ranges().front(), OtherURI));
  FileSymbols Symbols(IndexContents::All, true);
  Symbols.update(OtherPath, nullptr,
                 std::make_unique<RefSlab>(std::move(Refs).build()), nullptr,
                 false);
  auto Index = Symbols.buildIndex(IndexType::Light);
  RefsRequest Req;
  Req.IDs.insert(getSymbolID(Target));
  size_t RefCount = 0;
  Index->refs(Req, [&](const Ref &) { ++RefCount; });
  ASSERT_EQ(RefCount, 1u);
  auto Results = rename({MainCode.point(), "renamed", AST, MainPath,
                         getVFSFromAST(AST), Index.get()});
  ASSERT_FALSE(Results);
  std::string Message = llvm::toString(Results.takeError());
  EXPECT_THAT(Message, testing::HasSubstr(OtherPath));
  EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
  EXPECT_THAT(Message, testing::MatchesRegex(".*at [0-9]+:[0-9]+.*"));
}

TEST(CrossFileRenameTests, TokenSequenceQuoteInMacroHeaderRefusesRename) {
  Annotations MainCode(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    int helper^();
    #include "macros.h"
    int use() { return call!() + helper(); }
  )cpp");
  std::string Header = R"cpp(
    __macro call() { return ^^{ helper() }; }
  )cpp";
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.Filename = "a.cpp";
  TU.ExtraArgs.push_back("-std=c++29");
  TU.AdditionalFiles["macros.h"] = withReflectionOperator(Header);
  auto AST = TU.build();

  auto Results =
      rename({MainCode.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Results);
  std::string Message = llvm::toString(Results.takeError());
  EXPECT_THAT(Message, testing::HasSubstr(testPath("macros.h")));
  EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
  EXPECT_THAT(Message, testing::MatchesRegex(".*at [0-9]+:[0-9]+.*"));
}

TEST(CrossFileRenameTests, TokenSequenceQuoteInInstantiatedMacroTemplate) {
  Annotations MainCode(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    int helper^();
    #include "macros.h"
    template <class T> int useT(T x) { return call!(x); }
    int use() { return useT(1) + helper(); }
  )cpp");
  std::string Header = R"cpp(
    __macro call(int x) { return ^^{ helper() + \(x) }; }
  )cpp";
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.Filename = "a.cpp";
  TU.ExtraArgs.push_back("-std=c++29");
  TU.AdditionalFiles["macros.h"] = withReflectionOperator(Header);
  auto AST = TU.build();

  auto Results =
      rename({MainCode.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Results);
  std::string Message = llvm::toString(Results.takeError());
  EXPECT_THAT(Message, testing::HasSubstr(testPath("macros.h")));
  EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
}

TEST(CrossFileRenameTests,
     TokenSequenceQuoteFromIncludedInvocationRefusesRename) {
  Annotations MainCode(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    int helper^();
    int endPreamble;
    #include "invoker.h"
    int use() { (void)useFromHeader(); return helper(); }
  )cpp");
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.Filename = "a.cpp";
  TU.ExtraArgs.push_back("-std=c++29");
  TU.AdditionalFiles["macros.h"] =
      withReflectionOperator("__macro call() { return ^^{ helper() }; }");
  TU.AdditionalFiles["invoker.h"] =
      "#include \"macros.h\"\ninline int useFromHeader() { return call!(); }\n";
  auto AST = TU.build();

  auto Results =
      rename({MainCode.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_FALSE(Results);
  std::string Message = llvm::toString(Results.takeError());
  EXPECT_THAT(Message, testing::HasSubstr(testPath("macros.h")));
  EXPECT_THAT(Message, testing::HasSubstr("quote would not be updated"));
}

TEST(CrossFileRenameTests, TokenSequenceQuoteInUnexpandedMacroDoesNotRefuse) {
  Annotations MainCode(R"cpp(
    namespace std::meta {
    template <class... Ts> consteval auto id(Ts const &...) -> int;
    using token = decltype(id("x"));
    class token_sequence { public:
      constexpr token_sequence() noexcept = default;
      friend consteval auto operator+=(token_sequence &, const token_sequence &) -> token_sequence &;
      friend consteval auto operator+(token_sequence, const token_sequence &) -> token_sequence;
      friend consteval bool operator==(const token_sequence &, const token_sequence &);
    };
    }
    using std::meta::token_sequence;
    int helper^();
    #include "macros.h"
    int use() { return helper(); }
  )cpp");
  std::string Header = R"cpp(
    __macro call() { return ^^{ helper() }; }
  )cpp";
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.Filename = "a.cpp";
  TU.ExtraArgs.push_back("-std=c++29");
  TU.AdditionalFiles["macros.h"] = withReflectionOperator(Header);
  auto AST = TU.build();

  auto Results =
      rename({MainCode.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Results)) << llvm::toString(Results.takeError());
}

// The K3 cross-file tests: lib.h declares the entity and the macros, a.cc
// renames lib::target, and the index holds b.cc's references.
constexpr llvm::StringLiteral MacroRecordLibHeader = R"cpp(
#include <__meta/token_locations.h>
namespace mx = std::meta::__x;
using std::meta::token_sequence;
namespace lib { inline int target = 1; }
__macro ignore(token_sequence ts) { return ^^{ 0 }; }
__macro anchor_rt(token_sequence ts) { (void)mx::__refers_to(ts[0], ^^lib::target, true); return ^^{ ((void)lib::\(ts[0]), 0) }; }
__macro lnk(token_sequence ts) { (void)mx::__link(ts[1], ts[0]); return ^^{ 0 }; }
)cpp";

llvm::Expected<RenameResult> renameLibTargetWithOtherFile(llvm::StringRef B) {
  std::string BPath = testPath("b.cc");
  TestTU BTU = TestTU::withCode(B);
  BTU.Filename = "b.cc";
  BTU.AdditionalFiles["lib.h"] = MacroRecordLibHeader.str();
  useRealLibcxx(BTU);
  FileSymbols Symbols(IndexContents::All, true);
  Symbols.update(BPath, nullptr, std::make_unique<RefSlab>(BTU.headerRefs()),
                 nullptr, false);
  auto Index = Symbols.buildIndex(IndexType::Light);

  Annotations MainCode("#include \"lib.h\"\nint a = lib::tar^get;\n");
  TestTU TU = TestTU::withCode(MainCode.code());
  TU.Filename = "a.cc";
  TU.AdditionalFiles["lib.h"] = MacroRecordLibHeader.str();
  TU.AdditionalFiles["b.cc"] = B.str();
  useRealLibcxx(TU);
  ParsedAST AST = TU.build();
  return rename({MainCode.point(), "renamed", AST, testPath(TU.Filename),
                 getVFSFromAST(AST), Index.get()});
}

TEST(CrossFileRenameTests, MacroInvocationInOtherFileRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Other files have no AST here: an old-name token of an invocation that
  // the index does not list is not proven.
  Annotations B(R"cpp(#include "lib.h"
int u = lib::target + ignore!($tok[[target]]);
)cpp");
  auto Result = renameLibTargetWithOtherFile(B.code());
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath("b.cc"), B.range("tok"),
                         "the invocation is in another file"));
}

TEST(CrossFileRenameTests, MacroLinkInOtherFileRefuses) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // A guard: links do not prove another file's tokens (they have no AST
  // here), so an old-name token linked in another file still refuses.
  Annotations B(R"cpp(#include "lib.h"
int u = lib::target + lnk!($tok[[target]] target);
)cpp");
  auto Result = renameLibTargetWithOtherFile(B.code());
  ASSERT_FALSE(Result);
  EXPECT_EQ(llvm::toString(Result.takeError()),
            macroRefusal(testPath("b.cc"), B.range("tok"),
                         "the invocation is in another file"));
}

TEST(CrossFileRenameTests, MacroInvocationAnchorInOtherFileIsProven) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // The expansion names lib::target at the token, so the index lists it.
  Annotations B(R"cpp(#include "lib.h"
int u = anchor_rt!([[target]]);
)cpp");
  auto Result = renameLibTargetWithOtherFile(B.code());
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  auto Edits = applyEdits(std::move(Result->GlobalChanges));
  EXPECT_THAT(Edits, testing::Contains(Pair(Eq(testPath("b.cc")),
                                            Eq(expectedResult(B, "renamed")))));
}

TEST(CrossFileRenameTests, MacroInvocationKeywordInOtherFile) {
  if (!realLibcxxAvailable())
    GTEST_SKIP() << "libc++ headers of this tree are unavailable";
  // Neither `= !(...)` nor `return !(...)` is a macro invocation.
  Annotations B(R"cpp(#include "lib.h"
bool n = !(lib::[[target]]);
bool f() { return !(lib::[[target]]); }
)cpp");
  auto Result = renameLibTargetWithOtherFile(B.code());
  ASSERT_TRUE(bool(Result)) << llvm::toString(Result.takeError());
  auto Edits = applyEdits(std::move(Result->GlobalChanges));
  EXPECT_THAT(Edits, testing::Contains(Pair(Eq(testPath("b.cc")),
                                            Eq(expectedResult(B, "renamed")))));
}

TEST(RenameTest, TokenSequenceQuoteRefusalDoesNotChangeCPPMacroBehavior) {
  Annotations Code(R"cpp(
    int target^();
    #define CALL_TARGET target()
    int use() { CALL_TARGET; return target(); }
  )cpp");
  TestTU TU = TestTU::withCode(Code.code());
  auto AST = TU.build();
  auto Results = rename({Code.point(), "renamed", AST, testPath(TU.Filename)});
  ASSERT_TRUE(bool(Results)) << llvm::toString(Results.takeError());
}

TEST(CrossFileRenameTests, DeduplicateRefsFromIndex) {
  auto MainCode = Annotations("int [[^x]] = 2;");
  auto MainFilePath = testPath("main.cc");
  auto BarCode = Annotations("int [[x]];");
  auto BarPath = testPath("bar.cc");
  auto TU = TestTU::withCode(MainCode.code());
  // Set a file "bar.cc" on disk.
  TU.AdditionalFiles["bar.cc"] = std::string(BarCode.code());
  auto AST = TU.build();
  std::string BarPathURI = URI::create(BarPath).toString();
  Ref XRefInBarCC = refWithRange(BarCode.range(), BarPathURI);
  // The index will return duplicated refs, our code should be robost to handle
  // it.
  class DuplicatedXRefIndex : public SymbolIndex {
  public:
    DuplicatedXRefIndex(const Ref &ReturnedRef) : ReturnedRef(ReturnedRef) {}
    bool refs(const RefsRequest &Req,
              llvm::function_ref<void(const Ref &)> Callback) const override {
      // Return two duplicated refs.
      Callback(ReturnedRef);
      Callback(ReturnedRef);
      return false;
    }

    bool containedRefs(const ContainedRefsRequest &Req,
                       llvm::function_ref<void(const ContainedRefsResult &)>
                           Callback) const override {
      return false;
    }

    bool fuzzyFind(const FuzzyFindRequest &,
                   llvm::function_ref<void(const Symbol &)>) const override {
      return false;
    }
    void lookup(const LookupRequest &,
                llvm::function_ref<void(const Symbol &)>) const override {}

    void relations(const RelationsRequest &,
                   llvm::function_ref<void(const SymbolID &, const Symbol &)>)
        const override {}

    void
    reverseRelations(const RelationsRequest &,
                     llvm::function_ref<void(const SymbolID &, const Symbol &)>)
        const override {}

    llvm::unique_function<IndexContents(llvm::StringRef) const>
    indexedFiles() const override {
      return [](llvm::StringRef) { return IndexContents::None; };
    }

    size_t estimateMemoryUsage() const override { return 0; }
    Ref ReturnedRef;
  } DIndex(XRefInBarCC);
  llvm::StringRef NewName = "newName";
  auto Results = rename({MainCode.point(), NewName, AST, MainFilePath,
                         getVFSFromAST(AST), &DIndex});
  ASSERT_TRUE(bool(Results)) << Results.takeError();
  EXPECT_THAT(
      applyEdits(std::move(Results->GlobalChanges)),
      UnorderedElementsAre(
          Pair(Eq(BarPath), Eq(expectedResult(BarCode, NewName))),
          Pair(Eq(MainFilePath), Eq(expectedResult(MainCode, NewName)))));
}

TEST(CrossFileRenameTests, WithUpToDateIndex) {
  MockCompilationDatabase CDB;
  CDB.ExtraClangFlags = {"-xobjective-c++"};
  // rename is runnning on all "^" points in FooH, and "[[]]" ranges are the
  // expected rename occurrences.
  struct Case {
    llvm::StringRef FooH;
    llvm::StringRef FooCC;
  } Cases[] = {
      {
          // classes.
          R"cpp(
        class [[Fo^o]] {
          [[Foo]]();
          ~[[Foo]]();
        };
      )cpp",
          R"cpp(
        #include "foo.h"
        [[Foo]]::[[Foo]]() {}
        [[Foo]]::~[[Foo]]() {}

        void func() {
          [[Foo]] foo;
        }
      )cpp",
      },
      {
          // class templates.
          R"cpp(
        template <typename T>
        class [[Foo]] {};
        // FIXME: explicit template specializations are not supported due the
        // clangd index limitations.
        template <>
        class Foo<double> {};
      )cpp",
          R"cpp(
        #include "foo.h"
        void func() {
          [[F^oo]]<int> foo;
        }
      )cpp",
      },
      {
          // class methods.
          R"cpp(
        class Foo {
          void [[f^oo]]();
        };
      )cpp",
          R"cpp(
        #include "foo.h"
        void Foo::[[foo]]() {}

        void func(Foo* p) {
          p->[[foo]]();
        }
      )cpp",
      },
      {
          // virtual methods.
          R"cpp(
        class Base {
          virtual void [[foo]]();
        };
        class Derived1 : public Base {
          void [[f^oo]]() override;
        };
        class NotDerived {
          void foo() {};
        }
      )cpp",
          R"cpp(
        #include "foo.h"
        void Base::[[foo]]() {}
        void Derived1::[[foo]]() {}

        class Derived2 : public Derived1 {
          void [[foo]]() override {};
        };

        void func(Base* b, Derived1* d1,
                  Derived2* d2, NotDerived* nd) {
          b->[[foo]]();
          d1->[[foo]]();
          d2->[[foo]]();
          nd->foo();
        }
      )cpp",
      },
      {// virtual templated method
       R"cpp(
        template <typename> class Foo { virtual void [[m]](); };
        class Bar : Foo<int> { void [[^m]]() override; };
      )cpp",
       R"cpp(
          #include "foo.h"

          template<typename T> void Foo<T>::[[m]]() {}
          // FIXME: not renamed as the index doesn't see this as an override of
          // the canonical Foo<T>::m().
          // https://github.com/clangd/clangd/issues/1325
          class Baz : Foo<float> { void m() override; };
        )cpp"},
      {
          // rename on constructor and destructor.
          R"cpp(
        class [[Foo]] {
          [[^Foo]]();
          ~[[Foo^]]();
        };
      )cpp",
          R"cpp(
        #include "foo.h"
        [[Foo]]::[[Foo]]() {}
        [[Foo]]::~[[Foo]]() {}

        void func() {
          [[Foo]] foo;
        }
      )cpp",
      },
      {
          // functions.
          R"cpp(
        void [[f^oo]]();
      )cpp",
          R"cpp(
        #include "foo.h"
        void [[foo]]() {}

        void func() {
          [[foo]]();
        }
      )cpp",
      },
      {
          // typedefs.
          R"cpp(
      typedef int [[IN^T]];
      [[INT]] foo();
      )cpp",
          R"cpp(
        #include "foo.h"
        [[INT]] foo() {}
      )cpp",
      },
      {
          // usings.
          R"cpp(
      using [[I^NT]] = int;
      [[INT]] foo();
      )cpp",
          R"cpp(
        #include "foo.h"
        [[INT]] foo() {}
      )cpp",
      },
      {
          // variables.
          R"cpp(
        static const int [[VA^R]] = 123;
      )cpp",
          R"cpp(
        #include "foo.h"
        int s = [[VAR]];
      )cpp",
      },
      {
          // scope enums.
          R"cpp(
      enum class [[K^ind]] { ABC };
      )cpp",
          R"cpp(
        #include "foo.h"
        [[Kind]] ff() {
          return [[Kind]]::ABC;
        }
      )cpp",
      },
      {
          // enum constants.
          R"cpp(
      enum class Kind { [[A^BC]] };
      )cpp",
          R"cpp(
        #include "foo.h"
        Kind ff() {
          return Kind::[[ABC]];
        }
      )cpp",
      },
      {
          // Implicit references in macro expansions.
          R"cpp(
        class [[Fo^o]] {};
        #define FooFoo Foo
        #define FOO Foo
      )cpp",
          R"cpp(
        #include "foo.h"
        void bar() {
          [[Foo]] x;
          FOO y;
          FooFoo z;
        }
      )cpp",
      },
      {
          // namespaces: reopened in both files, qualified, nested and used.
          R"cpp(
        namespace [[ap^i]] { void f(); }
        namespace [[api]]::detail { void g(); }
      )cpp",
          R"cpp(
        #include "foo.h"
        namespace [[api]] { void h(); }
        void func() {
          [[api]]::f();
          [[api]]::detail::g();
        }
        using namespace [[api]];
        namespace shortcut = [[api]]::detail;
      )cpp",
      },
      {
          // Objective-C classes.
          R"cpp(
        @interface [[Fo^o]]
        @end
      )cpp",
          R"cpp(
        #include "foo.h"
        @implementation [[Foo]]
        @end

        void func([[Foo]] *f) {}
      )cpp",
      },
  };

  trace::TestTracer Tracer;
  for (const auto &T : Cases) {
    SCOPED_TRACE(T.FooH);
    Annotations FooH(T.FooH);
    Annotations FooCC(T.FooCC);
    std::string FooHPath = testPath("foo.h");
    std::string FooCCPath = testPath("foo.cc");

    MockFS FS;
    FS.Files[FooHPath] = std::string(FooH.code());
    FS.Files[FooCCPath] = std::string(FooCC.code());

    auto ServerOpts = ClangdServer::optsForTest();
    ServerOpts.BuildDynamicSymbolIndex = true;
    ClangdServer Server(CDB, FS, ServerOpts);

    // Add all files to clangd server to make sure the dynamic index has been
    // built.
    runAddDocument(Server, FooHPath, FooH.code());
    runAddDocument(Server, FooCCPath, FooCC.code());

    llvm::StringRef NewName = "NewName";
    for (const auto &RenamePos : FooH.points()) {
      EXPECT_THAT(Tracer.takeMetric("rename_files"), SizeIs(0));
      auto FileEditsList =
          llvm::cantFail(runRename(Server, FooHPath, RenamePos, NewName, {}));
      EXPECT_THAT(Tracer.takeMetric("rename_files"), ElementsAre(2));
      EXPECT_THAT(
          applyEdits(std::move(FileEditsList.GlobalChanges)),
          UnorderedElementsAre(
              Pair(Eq(FooHPath), Eq(expectedResult(T.FooH, NewName))),
              Pair(Eq(FooCCPath), Eq(expectedResult(T.FooCC, NewName)))));
    }
  }
}

TEST(CrossFileRenameTests, ObjC) {
  MockCompilationDatabase CDB;
  CDB.ExtraClangFlags = {"-xobjective-c"};
  // rename is runnning on all "^" points in FooH.
  struct Case {
    llvm::StringRef FooH;
    llvm::StringRef FooM;
    llvm::StringRef NewName;
    llvm::StringRef ExpectedFooH;
    llvm::StringRef ExpectedFooM;
  };
  Case Cases[] = {// --- Zero arg selector
                  {
                      // Input
                      R"cpp(
        @interface Foo
        - (int)performA^ction;
        @end
      )cpp",
                      R"cpp(
        @implementation Foo
        - (int)performAction {
          [self performAction];
        }
        @end
      )cpp",
                      // New name
                      "performNewAction",
                      // Expected
                      R"cpp(
        @interface Foo
        - (int)performNewAction;
        @end
      )cpp",
                      R"cpp(
        @implementation Foo
        - (int)performNewAction {
          [self performNewAction];
        }
        @end
      )cpp",
                  },
                  // --- Single arg selector
                  {
                      // Input
                      R"cpp(
        @interface Foo
        - (int)performA^ction:(int)action;
        @end
      )cpp",
                      R"cpp(
        @implementation Foo
        - (int)performAction:(int)action {
          [self performAction:action];
        }
        @end
      )cpp",
                      // New name
                      "performNewAction:",
                      // Expected
                      R"cpp(
        @interface Foo
        - (int)performNewAction:(int)action;
        @end
      )cpp",
                      R"cpp(
        @implementation Foo
        - (int)performNewAction:(int)action {
          [self performNewAction:action];
        }
        @end
      )cpp",
                  },
                  // --- Multi arg selector
                  {
                      // Input
                      R"cpp(
        @interface Foo
        - (int)performA^ction:(int)action with:(int)value;
        @end
      )cpp",
                      R"cpp(
        @implementation Foo
        - (int)performAction:(int)action with:(int)value {
          [self performAction:action with:value];
        }
        @end
      )cpp",
                      // New name
                      "performNewAction:by:",
                      // Expected
                      R"cpp(
        @interface Foo
        - (int)performNewAction:(int)action by:(int)value;
        @end
      )cpp",
                      R"cpp(
        @implementation Foo
        - (int)performNewAction:(int)action by:(int)value {
          [self performNewAction:action by:value];
        }
        @end
      )cpp",
                  }};

  trace::TestTracer Tracer;
  for (const auto &T : Cases) {
    SCOPED_TRACE(T.FooH);
    Annotations FooH(T.FooH);
    Annotations FooM(T.FooM);
    std::string FooHPath = testPath("foo.h");
    std::string FooMPath = testPath("foo.m");

    MockFS FS;
    FS.Files[FooHPath] = std::string(FooH.code());
    FS.Files[FooMPath] = std::string(FooM.code());

    auto ServerOpts = ClangdServer::optsForTest();
    ServerOpts.BuildDynamicSymbolIndex = true;
    ClangdServer Server(CDB, FS, ServerOpts);

    // Add all files to clangd server to make sure the dynamic index has been
    // built.
    runAddDocument(Server, FooHPath, FooH.code());
    runAddDocument(Server, FooMPath, FooM.code());

    for (const auto &RenamePos : FooH.points()) {
      EXPECT_THAT(Tracer.takeMetric("rename_files"), SizeIs(0));
      auto FileEditsList =
          llvm::cantFail(runRename(Server, FooHPath, RenamePos, T.NewName, {}));
      EXPECT_THAT(Tracer.takeMetric("rename_files"), ElementsAre(2));
      EXPECT_THAT(applyEdits(std::move(FileEditsList.GlobalChanges)),
                  UnorderedElementsAre(Pair(Eq(FooHPath), Eq(T.ExpectedFooH)),
                                       Pair(Eq(FooMPath), Eq(T.ExpectedFooM))));
    }
  }
}

TEST(CrossFileRenameTests, CrossFileOnLocalSymbol) {
  // cross-file rename should work for function-local symbols, even there is no
  // index provided.
  Annotations Code("void f(int [[abc]]) { [[a^bc]] = 3; }");
  auto TU = TestTU::withCode(Code.code());
  auto Path = testPath(TU.Filename);
  auto AST = TU.build();
  llvm::StringRef NewName = "newName";
  auto Results = rename({Code.point(), NewName, AST, Path});
  ASSERT_TRUE(bool(Results)) << Results.takeError();
  EXPECT_THAT(
      applyEdits(std::move(Results->GlobalChanges)),
      UnorderedElementsAre(Pair(Eq(Path), Eq(expectedResult(Code, NewName)))));
}

TEST(CrossFileRenameTests, BuildRenameEdits) {
  Annotations Code("[[😂]]");
  auto LSPRange = Code.range();
  llvm::StringRef FilePath = "/test/TestTU.cpp";
  llvm::SmallVector<llvm::StringRef, 2> NewNames = {"abc"};
  auto Edit = buildRenameEdit(FilePath, Code.code(), {LSPRange}, NewNames);
  ASSERT_TRUE(bool(Edit)) << Edit.takeError();
  ASSERT_EQ(1UL, Edit->Replacements.size());
  EXPECT_EQ(FilePath, Edit->Replacements.begin()->getFilePath());
  EXPECT_EQ(4UL, Edit->Replacements.begin()->getLength());

  // Test invalid range.
  LSPRange.end = {10, 0}; // out of range
  Edit = buildRenameEdit(FilePath, Code.code(), {LSPRange}, NewNames);
  EXPECT_FALSE(Edit);
  EXPECT_THAT(llvm::toString(Edit.takeError()),
              testing::HasSubstr("fail to convert"));

  // Normal ascii characters.
  Annotations T(R"cpp(
    [[range]]
              [[range]]
      [[range]]
  )cpp");
  Edit =
      buildRenameEdit(FilePath, T.code(), symbolRanges(T.ranges()), NewNames);
  ASSERT_TRUE(bool(Edit)) << Edit.takeError();
  EXPECT_EQ(applyEdits(FileEdits{{T.code(), std::move(*Edit)}}).front().second,
            expectedResult(T, NewNames[0]));
}

TEST(CrossFileRenameTests, adjustRenameRanges) {
  // Ranges in IndexedCode indicate the indexed occurrences;
  // ranges in DraftCode indicate the expected mapped result, empty indicates
  // we expect no matched result found.
  struct {
    llvm::StringRef IndexedCode;
    llvm::StringRef DraftCode;
  } Tests[] = {
    {
      // both line and column are changed, not a near miss.
      R"cpp(
        int [[x]] = 0;
      )cpp",
      R"cpp(
        // insert a line.
        double x = 0;
      )cpp",
    },
    {
      // subset.
      R"cpp(
        int [[x]] = 0;
      )cpp",
      R"cpp(
        int [[x]] = 0;
        {int x = 0; }
      )cpp",
    },
    {
      // shift columns.
      R"cpp(int [[x]] = 0; void foo(int x);)cpp",
      R"cpp(double [[x]] = 0; void foo(double x);)cpp",
    },
    {
      // shift lines.
      R"cpp(
        int [[x]] = 0;
        void foo(int x);
      )cpp",
      R"cpp(
        // insert a line.
        int [[x]] = 0;
        void foo(int x);
      )cpp",
    },
  };
  LangOptions LangOpts;
  LangOpts.CPlusPlus = true;
  for (const auto &T : Tests) {
    SCOPED_TRACE(T.DraftCode);
    Annotations Draft(T.DraftCode);
    auto ActualRanges = adjustRenameRanges(
        Draft.code(), RenameSymbolName(ArrayRef<std::string>{"x"}),
        Annotations(T.IndexedCode).ranges(), LangOpts);
    if (!ActualRanges)
       EXPECT_THAT(Draft.ranges(), testing::IsEmpty());
    else
      EXPECT_THAT(Draft.ranges(),
                  testing::UnorderedElementsAreArray(*ActualRanges));
  }
}

TEST(RangePatchingHeuristic, GetMappedRanges) {
  // ^ in LexedCode marks the ranges we expect to be mapped; no ^ indicates
  // there are no mapped ranges.
  struct {
    llvm::StringRef IndexedCode;
    llvm::StringRef LexedCode;
  } Tests[] = {
    {
      // no lexed ranges.
      "[[]]",
      "",
    },
    {
      // both line and column are changed, not a near miss.
      R"([[]])",
      R"(
        [[]]
      )",
    },
    {
      // subset.
      "[[]]",
      "^[[]]  [[]]"
    },
    {
      // shift columns.
      "[[]]   [[]]",
      "  ^[[]]   ^[[]]  [[]]"
    },
    {
      R"(
        [[]]

        [[]] [[]]
      )",
      R"(
        // insert a line
        ^[[]]

        ^[[]] ^[[]]
      )",
    },
    {
      R"(
        [[]]

        [[]] [[]]
      )",
      R"(
        // insert a line
        ^[[]]
          ^[[]]  ^[[]] // column is shifted.
      )",
    },
    {
      R"(
        [[]]

        [[]] [[]]
      )",
      R"(
        // insert a line
        [[]]

          [[]]  [[]] // not mapped (both line and column are changed).
      )",
    },
    {
      R"(
        [[]]
                [[]]

                   [[]]
                  [[]]

        }
      )",
      R"(
        // insert a new line
        ^[[]]
                ^[[]]
             [[]] // additional range
                   ^[[]]
                  ^[[]]
            [[]] // additional range
      )",
    },
    {
      // non-distinct result (two best results), not a near miss
      R"(
        [[]]
            [[]]
            [[]]
      )",
      R"(
        [[]]
        [[]]
            [[]]
            [[]]
      )",
    }
  };
  for (const auto &T : Tests) {
    SCOPED_TRACE(T.IndexedCode);
    auto Lexed = Annotations(T.LexedCode);
    auto LexedRanges = symbolRanges(Lexed.ranges());
    std::vector<SymbolRange> ExpectedMatches;
    for (auto P : Lexed.points()) {
      auto Match = llvm::find_if(LexedRanges, [&P](const SymbolRange &R) {
        return R.range().start == P;
      });
      ASSERT_NE(Match, LexedRanges.end());
      ExpectedMatches.push_back(*Match);
    }

    auto Mapped =
        getMappedRanges(Annotations(T.IndexedCode).ranges(), LexedRanges);
    if (!Mapped)
      EXPECT_THAT(ExpectedMatches, IsEmpty());
    else
      EXPECT_THAT(ExpectedMatches, UnorderedElementsAreArray(*Mapped));
  }
}

TEST(CrossFileRenameTests, adjustmentCost) {
  struct {
    llvm::StringRef RangeCode;
    size_t ExpectedCost;
  } Tests[] = {
    {
      R"(
        $idx[[]]$lex[[]] // diff: 0
      )",
      0,
    },
    {
      R"(
        $idx[[]]
        $lex[[]] // line diff: +1
                       $idx[[]]
                       $lex[[]] // line diff: +1
        $idx[[]]
        $lex[[]] // line diff: +1

          $idx[[]]

          $lex[[]] // line diff: +2
      )",
      1 + 1
    },
    {
       R"(
        $idx[[]]
        $lex[[]] // line diff: +1
                       $idx[[]]

                       $lex[[]] // line diff: +2
        $idx[[]]


        $lex[[]] // line diff: +3
      )",
      1 + 1 + 1
    },
    {
       R"(
        $idx[[]]


        $lex[[]] // line diff: +3
                       $idx[[]]

                       $lex[[]] // line diff: +2
        $idx[[]]
        $lex[[]] // line diff: +1
      )",
      3 + 1 + 1
    },
    {
      R"(
        $idx[[]]
        $lex[[]] // line diff: +1
                       $lex[[]] // line diff: -2

                       $idx[[]]
        $idx[[]]


        $lex[[]] // line diff: +3
      )",
      1 + 3 + 5
    },
    {
      R"(
                       $idx[[]] $lex[[]] // column diff: +1
        $idx[[]]$lex[[]] // diff: 0
      )",
      1
    },
    {
      R"(
        $idx[[]]
        $lex[[]] // diff: +1
                       $idx[[]] $lex[[]] // column diff: +1
        $idx[[]]$lex[[]] // diff: 0
      )",
      1 + 1 + 1
    },
    {
      R"(
        $idx[[]] $lex[[]] // column diff: +1
      )",
      1
    },
    {
      R"(
        // column diffs: +1, +2, +3
        $idx[[]] $lex[[]] $idx[[]]  $lex[[]] $idx[[]]   $lex[[]]
      )",
      1 + 1 + 1,
    },
  };
  for (const auto &T : Tests) {
    SCOPED_TRACE(T.RangeCode);
    Annotations C(T.RangeCode);
    std::vector<size_t> MappedIndex;
    for (size_t I = 0; I < C.ranges("lex").size(); ++I)
      MappedIndex.push_back(I);
    EXPECT_EQ(renameRangeAdjustmentCost(
                  C.ranges("idx"), symbolRanges(C.ranges("lex")), MappedIndex),
              T.ExpectedCost);
  }
}

} // namespace
} // namespace clangd
} // namespace clang
