// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -I %S/../Reflection -emit-llvm -o - %s | FileCheck %s

// The type of the initializer is not the one of the variable in memory, so the
// global variable is created again when it is defined.

#include "Inputs/token-sequence.h"

namespace std::meta {
consteval auto queue_injection(token_sequence) -> void;
}

union U { char c; long l; };
struct BitFields { unsigned a : 3; unsigned b : 7; };

template <class T> struct A {
  consteval {
    std::meta::queue_injection(^^{
      static constexpr int array[100] = {1};
      static constexpr U u = {.c = 'c'};
      static constexpr BitFields bitFields = {2, 9};
      static constexpr int plain = 42;
      struct Nested { static inline U nested = {.c = 'n'}; };
    });
  }
};

// CHECK-DAG: @_ZN1AIiE5arrayE = linkonce_odr {{.*}}constant <{ i32, [99 x i32] }> <{ i32 1, [99 x i32] zeroinitializer }>, comdat
// CHECK-DAG: @_ZN1AIiE1uE = linkonce_odr {{.*}}constant { i8, [7 x i8] } { i8 99, [7 x i8] {{.*}} }, comdat
// CHECK-DAG: @_ZN1AIiE9bitFieldsE = linkonce_odr {{.*}}constant {{.*}}, comdat
// CHECK-DAG: @_ZN1AIiE5plainE = linkonce_odr {{.*}}constant i32 42, comdat
// CHECK-DAG: @_ZN1AIiE6Nested6nestedE = linkonce_odr {{.*}}global { i8, [7 x i8] } {{.*}}, comdat
const void *addresses[] = {A<int>::array, &A<int>::u, &A<int>::bitFields, &A<int>::plain, &A<int>::Nested::nested};
