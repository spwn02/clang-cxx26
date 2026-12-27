// RUN: rm -rf %t && split-file %s %t
// RUN: %clangxx -std=c++2d %t/a.cpp %t/b.cpp %t/main.cpp -o %t/exe
// RUN: %t/exe
// RUN: %clangxx -std=c++2d -O2 %t/a.cpp %t/b.cpp %t/main.cpp -o %t/exe
// RUN: %t/exe
// RUN: %clangxx -std=c++2d -c %t/a.cpp -o %t/a.o
// RUN: %clangxx -std=c++2d -c %t/b.cpp -o %t/b.o
// RUN: %clangxx -std=c++2d -c %t/main.cpp -o %t/main.o
// RUN: %clangxx %t/a.o %t/b.o %t/main.o -o %t/exe
// RUN: %t/exe

// The mangled name of a function template whose signature (the return type, the
// requires-clause) holds a match that holds a lambda-expression is made from
// what the lambda is (see match-expression-mangle-lambda-body.cpp for its
// code): two function templates that are the same but for a lambda that differs
// in one of the following are two, and linking the translation unit of one with
// the one of the other must not make them one (the one the linker keeps would
// be called for both).
//
// Each case is a pair: 'a.cpp' and 'b.cpp' define a function template of the
// same name, whose lambdas differ in what the case is; the first stores 1 and
// the second 2.

//--- case.h
#define PASTE2(A, B) A##B
#define PASTE(A, B) PASTE2(A, B)
// The lambda is in the return type: it is not evaluated (what a lambda that is
// not a constant expression needs). The function is not inlined, so that the
// one that the linker keeps is the one that is called at -O2 as well.
#define CASE(N, ...)                                                           \
  template <class T> __attribute__((noinline))                                 \
  auto c##N(T, int *R) -> decltype(match (T{}) { case _ => __VA_ARGS__; }) {   \
    *R = RESULT;                                                               \
    return {};                                                                 \
  }                                                                            \
  int PASTE(PREFIX, N)() { int R = 0; c##N(1, &R); return R; }
// The lambda is in the requires-clause: it is a constant expression.
#define CASE_REQ(N, ...)                                                       \
  template <class T> requires (match (T{}) { case _ => __VA_ARGS__; })         \
  __attribute__((noinline)) void c##N(T, int *R) { *R = RESULT; }              \
  int PASTE(PREFIX, N)() { int R = 0; c##N(1, &R); return R; }

//--- a.cpp
#define RESULT 1
#define PREFIX a_
#include "case.h"
// The requires-clause of the template-head of the lambda.
CASE(1, []<class U> requires (sizeof(U) == 4) (U) { return true; }(1))
CASE(2, []<class U> (U) { return true; }(1))
// The template parameters: a value that is deduced or not, and their kinds,
// number and default arguments.
CASE(3, []<int N> () { return true; }.template operator()<1>())
CASE(4, []<class U> (U) { return true; }(1))
CASE(5, []<class U = int> (U) { return true; }(1))
CASE(6, []<class U, class V = int> (U, V = 0) { return true; }(1))
// The attributes of the lambda.
CASE(7, [] [[nodiscard]] () { return true; }())
CASE(8, [] () __attribute__((always_inline)) { return true; }())
CASE(9, [] (int x) { [[assume(x > 0)]]; return true; }(1))
// The ellipsis of the parameters.
CASE(10, [] (int...) { return true; }(1))
// What a local variable is: static or thread_local, constexpr, its attributes.
CASE(11, [] { static int a = 1; return a > 0; }())
CASE(12, [] { constexpr int a = 1; return a > 0; }())
CASE(13, [] { [[maybe_unused]] int a = 1; return true; }())
CASE(14, [] { alignas(8) int a = 1; return a > 0; }())
// The condition of if.
CASE(15, [] { if consteval { return 1; } else { return 2; } }() > 0)
CASE(16, [] { if constexpr (true) { return 1; } else { return 2; } }() > 0)
// What a local class and its members are.
CASE(17, [] { struct L { int a; }; return L{1}.a > 0; }())
CASE(18, [] { struct L { bool f() { return true; } }; return L{}.f(); }())
CASE(19, [] { struct L { bool f() { return true; } }; return L{}.f(); }())
CASE(20, [] { struct L { int a; }; return L{1}.a > 0; }())
CASE(21, [] { struct L { bool f() { return []{ return true; }(); } }; return L{}.f() || true; }())
// What a local enumeration is: its enumerators, their values, its type.
CASE(22, [] { enum E { A }; return A == 0; }())
CASE(23, [] { enum E { A }; return A == 0; }())
CASE(24, [] { enum E { A = 0 }; return A == A; }())

// What a local class holds besides its members: a class and an enumeration,
// the ref-qualifier and the exception specification that are written, whether a
// constructor is explicit, a conversion function, a using-declaration.
CASE(30, [] { struct L { struct N { int a = 1; }; }; return L::N{}.a > 0; }())
CASE(31, [] { struct L { enum E { A = 1 }; }; return L::A > 0; }())
CASE(32, [] { struct L { bool f() { return true; } }; return L{}.f(); }())
CASE(33, [] { struct L { ~L() {} }; return true; }())
CASE(34, [] { struct L { ~L() noexcept {} }; return true; }())
CASE(35, [] { struct L { L(int) {} }; return true; }())
CASE(36, [] { struct L { explicit(true) L(int) {} }; return true; }())
CASE(37, [] { struct L { operator bool() { return true; } }; return bool(L{}); }())
CASE(44, [] { struct B { void f() {} void h() {} }; struct L : B { using B::f; }; return true; }())
// The function that a lambda declares, the type of what it declares: the
// exception specification.
CASE(38, [] { void g38() noexcept; return true; }())
CASE(39, [] { void (*p)() noexcept = nullptr; return p == nullptr; }())
// A statement: the string and the clobbers of an asm statement, the attributes
// of a call, the pragma of a loop.
CASE(40, [] { asm(""); return true; }())
CASE(41, [] { asm("nop" ::: "memory"); return true; }())
CASE(42, [] { void g42(); [[clang::nomerge]] g42(); return true; }())
CASE(43, [] { _Pragma("unroll 2") for (int i = 0; i < 2; ++i) {} return true; }())
// An attribute with arguments that are expressions.
CASE(45, [] () __attribute__((requires_capability("x"))) { return true; }())

// The same in the requires-clause (the lambdas of these are constant
// expressions).
CASE_REQ(25, []<class U> requires (sizeof(U) == 4) (U) { return true; }(1))
CASE_REQ(26, []<class U> (U) { return true; }(1))
CASE_REQ(27, []<int N> () { return true; }.template operator()<1>())
CASE_REQ(28, [] [[nodiscard]] () { return true; }())
CASE_REQ(29, [] { enum E { A }; return A == 0; }())

//--- b.cpp
#define RESULT 2
#define PREFIX b_
#include "case.h"
CASE(1, []<class U> requires (sizeof(U) >= 1) (U) { return true; }(1))
CASE(2, []<class U> requires (sizeof(U) >= 1) (U) { return true; }(1))
CASE(3, []<auto N> () { return true; }.template operator()<1>())
CASE(4, []<class U, class V = int> (U) { return true; }(1))
CASE(5, []<class U = long> (U) { return true; }(1))
CASE(6, []<class U, class V = long> (U, V = 0) { return true; }(1))
CASE(7, [] () { return true; }())
CASE(8, [] () __attribute__((noinline)) { return true; }())
CASE(9, [] (int x) { [[assume(x > 1)]]; return true; }(1))
CASE(10, [] (int) { return true; }(1))
CASE(11, [] { thread_local int a = 1; return a > 0; }())
CASE(12, [] { const int a = 1; return a > 0; }())
CASE(13, [] { int a = 1; return true; }())
CASE(14, [] { alignas(16) int a = 1; return a > 0; }())
CASE(15, [] { if !consteval { return 1; } else { return 2; } }() > 0)
CASE(16, [] { if (true) { return 1; } else { return 2; } }() > 0)
CASE(17, [] { union L { int a; }; return L{1}.a > 0; }())
CASE(18, [] { struct L { bool f() noexcept { return true; } }; return L{}.f(); }())
CASE(19, [] { struct L { constexpr bool f() { return true; } }; return L{}.f(); }())
CASE(20, [] { struct [[maybe_unused]] L { int a; }; return L{1}.a > 0; }())
CASE(21, [] { struct L { bool f() { return []{ return false; }(); } }; return L{}.f() || true; }())
CASE(22, [] { enum E : char { A }; return A == 0; }())
CASE(23, [] { enum E { A, B }; return A == 0; }())
CASE(24, [] { enum E { A = 1 }; return A == A; }())

CASE(30, [] { struct L { struct N { int a = 2; }; }; return L::N{}.a > 0; }())
CASE(31, [] { struct L { enum E { A = 2 }; }; return L::A > 0; }())
CASE(32, [] { struct L { bool f() && { return true; } }; return L{}.f(); }())
CASE(33, [] { struct L { ~L() noexcept(false) {} }; return true; }())
CASE(34, [] { struct L { ~L() noexcept(false) {} }; return true; }())
CASE(35, [] { struct L { explicit L(int) {} }; return true; }())
CASE(36, [] { struct L { explicit(false) L(int) {} }; return true; }())
CASE(37, [] { struct L { operator bool() { return false; } }; return bool(L{}); }())
CASE(44, [] { struct B { void f() {} void h() {} }; struct L : B { using B::h; }; return true; }())
CASE(38, [] { void g38(); return true; }())
CASE(39, [] { void (*p)() = nullptr; return p == nullptr; }())
CASE(40, [] { asm("nop"); return true; }())
CASE(41, [] { asm("nop" ::: "cc"); return true; }())
CASE(42, [] { void g42(); [[clang::noinline]] g42(); return true; }())
CASE(43, [] { _Pragma("unroll 4") for (int i = 0; i < 2; ++i) {} return true; }())
CASE(45, [] () __attribute__((requires_capability("y"))) { return true; }())

CASE_REQ(25, []<class U> requires (sizeof(U) >= 1) (U) { return true; }(1))
CASE_REQ(26, []<class U> requires (sizeof(U) >= 1) (U) { return true; }(1))
CASE_REQ(27, []<auto N> () { return true; }.template operator()<1>())
CASE_REQ(28, [] () { return true; }())
CASE_REQ(29, [] { enum E : char { A }; return A == 0; }())

//--- main.cpp
#define CASES(X)                                                               \
  X(1) X(2) X(3) X(4) X(5) X(6) X(7) X(8) X(9) X(10) X(11) X(12) X(13) X(14)   \
  X(15) X(16) X(17) X(18) X(19) X(20) X(21) X(22) X(23) X(24) X(25) X(26)     \
  X(27) X(28) X(29) X(30) X(31) X(32) X(33) X(34) X(35) X(36) X(37) X(38) \
  X(39) X(40) X(41) X(42) X(43) X(44) X(45)
#define DECLARE(N) int a_##N(); int b_##N();
CASES(DECLARE)
#define CHECK(N) if (a_##N() != 1 || b_##N() != 2) return N;
int main() {
  CASES(CHECK)
  return 0;
}
