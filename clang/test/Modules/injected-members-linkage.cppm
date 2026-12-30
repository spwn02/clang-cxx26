// RUN: rm -rf %t && split-file %s %t && cd %t
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-module-interface -I %S/../Reflection -o m.pcm m.cppm
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -fmodule-file=m=m.pcm -emit-llvm -o - use.cpp | FileCheck use.cpp
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -I %S/../Reflection -emit-llvm -o - end.cpp | FileCheck end.cpp

// Each importer that instantiates the class has the definitions that are
// injected into it.

//--- m.cppm
module;
#include "Inputs/token-sequence.h"
namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}
export module m;
export template <class T> struct X {
  consteval {
    std::meta::queue_injection(^^{
      int g() const { return 1; }
      friend int h(const X &) { return 2; }
      static int declared();
      static inline T v = 3;
    });
  }
};

//--- use.cpp
import m;
int use(X<int> x) { return x.g() + h(x) + X<int>::declared() + X<int>::v; }
// CHECK-DAG: @_ZNW1m1XIiE1vE = linkonce_odr global i32 3, comdat
// CHECK-DAG: define linkonce_odr noundef i32 @_ZNKW1m1XIiE1gEv(
// CHECK-DAG: define linkonce_odr noundef i32 @{{_ZW1m1hRKS_1XIiE}}(
// CHECK-DAG: declare noundef i32 @_ZNW1m1XIiE8declaredEv(

//--- end.cpp
#include "Inputs/token-sequence.h"
namespace std::meta {
using info = decltype(^^::);
consteval auto queue_injection(token_sequence) -> void;
}
// The class is instantiated behind the last declaration of the file.
template <class T> struct Z {
  consteval { std::meta::queue_injection(^^{ int f() const { return 48; } }); }
};
template <class T> int v = Z<T>().f();
int use() { return v<int>; }
// CHECK: define linkonce_odr noundef i32 @_ZNK1ZIiE1fEv(
