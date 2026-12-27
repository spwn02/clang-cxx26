// RUN: rm -rf %t && split-file %s %t
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -x c++-header -emit-pch %t/h.h -o %t/h.pch
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -include-pch %t/h.pch -emit-llvm %t/use.cpp -o %t/with.ll
// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -include %t/h.h -emit-llvm %t/use.cpp -o %t/without.ll
// RUN: grep -o '@_Z[^ (]*' %t/with.ll | sort -u > %t/with.names
// RUN: grep -o '@_Z[^ (]*' %t/without.ll | sort -u > %t/without.names
// RUN: FileCheck %s --input-file=%t/with.names
// RUN: diff %t/with.names %t/without.names

// The mangled name of a function template whose return type holds a match that
// holds a lambda-expression is made from what the lambda is (see
// CodeGenCXX/PatternMatching/match-expression-mangle-lambda-signature.cpp). What
// the lambda is, is read from the declarations of the lambda (its template
// head, its attributes, its local variables and classes), which a precompiled
// header loads on demand: the names must be the ones that the translation unit
// that includes the header source gives, and what is hashed must be there to be
// hashed when the name is asked for.

//--- h.h
#pragma once
#define SIG(N, ...)                                                            \
  template <class T>                                                           \
  auto s##N(T) -> decltype(match (T{}) { case _ => __VA_ARGS__; }) {           \
    return {};                                                                 \
  }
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
inline void use() {
  s1(1); s2(1); s3(1); s4(1); s5(1); s6(1); s7(1); s8(1); s9(1); s10(1);
}

//--- use.cpp
void use();
void entry() { use(); }

// CHECK-COUNT-10: @_Z{{[0-9]+}}s{{[0-9]+}}IiEDTu14__match_selectLj{{[0-9]+}}EEET_
