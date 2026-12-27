// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-module-interface %t/m.cppm -o %t/m.pcm
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -fmodule-file=m=%t/m.pcm -emit-llvm %t/u1.cpp -o %t/u1.ll
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -fmodule-file=m=%t/m.pcm -emit-llvm %t/u2.cpp -o %t/u2.ll
// RUN: grep -o '@_Z[^ (]*' %t/u1.ll | grep s[0-9]*IiE | sort -u > %t/u1.names
// RUN: grep -o '@_Z[^ (]*' %t/u2.ll | grep s[0-9]*IiE | sort -u > %t/u2.names
// RUN: FileCheck %s --input-file=%t/u1.names
// RUN: diff %t/u1.names %t/u2.names

// The names of the function templates whose signature holds a lambda (see
// CodeGenCXX/PatternMatching/match-expression-mangle-lambda-signature.cpp) are
// the same in two translation units that use what a module exports, where the
// lambdas are read from the module file: a declaration that is loaded on demand
// must be there to be hashed when the name is asked for (the module unit
// itself emits none of them, as it does not use them).

//--- m.cppm
module;
#define SIG(N, ...)                                                            \
  template <class T>                                                           \
  auto s##N(T) -> decltype(match (T{}) { case _ => __VA_ARGS__; }) {           \
    return {};                                                                 \
  }
export module m;
export {
SIG(1, []<class U> requires (sizeof(U) == 4) (U) { return true; }(1))
SIG(2, []<int N> () { return true; }.template operator()<1>())
SIG(3, [] [[nodiscard]] () { return true; }())
SIG(4, [] (int x) { [[assume(x > 0)]]; return true; }(1))
SIG(5, [] (int, ...) { return true; }(1))
SIG(6, [] { static int s = 0; thread_local int t = 0; return s + t == 0; }())
SIG(7, [] { if consteval { return true; } else { return false; } }())
SIG(8, [] { struct L { bool f() noexcept { return true; } }; return L{}.f(); }())
SIG(9, [] { enum E : char { A = 1, B }; return B == 2; }())
SIG(10, [] { struct [[gnu::packed]] P { char c; int i; }; return sizeof(P) == 5; }())
SIG(11, [] () __attribute__((requires_capability("x"))) { return true; }())
SIG(12, [] () __attribute__((assert_capability("y"))) { return true; }())
SIG(13, [] { struct L { struct N { int a = 1; }; }; return L::N{}.a > 0; }())
SIG(14, [] { struct L { bool f() & { return true; } }; L l; return l.f(); }())
SIG(15, [] { struct L { ~L() noexcept(false) {} }; return true; }())
SIG(16, [] { struct L { explicit(false) L(int) {} operator bool() { return true; } }; return true; }())
SIG(17, [] { void g() noexcept; return true; }())
SIG(18, [] { asm("nop" ::: "memory"); return true; }())
SIG(19, [] { struct B { void f() {} }; struct L : B { using B::f; enum E { A = 3 }; }; return L::A == 3; }())
SIG(20, [] { _Pragma("unroll 4") for (int i = 0; i < 2; ++i) {} return true; }())
SIG(21, [] { void (*p)() noexcept = nullptr; return p == nullptr; }())
inline void use() {
  s1(1); s2(1); s3(1); s4(1); s5(1); s6(1); s7(1); s8(1); s9(1); s10(1);
  s11(1); s12(1); s13(1); s14(1); s15(1); s16(1); s17(1); s18(1); s19(1);
  s20(1); s21(1);
}
}

//--- u1.cpp
import m;
void entry1() { use(); }

//--- u2.cpp
import m;
void entry2() { use(); s1(2); s5(2); }

// CHECK-COUNT-21: @_ZW1m{{[0-9]+}}s{{[0-9]+}}IiEDTu14__match_selectLj{{[0-9]+}}EEET_
