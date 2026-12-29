// RUN: rm -rf %t && mkdir -p %t
// RUN: split-file %s %t

// The lambdas in the contracts of a function have one name each, that does not
// depend on where the function is defined, or on whether the declaration comes
// from an AST file: the lambdas of the body are numbered after them.
//
// (With a precompiled header the second lambda had the name of the first one
// and the first one ran the code of the second one, without a diagnostic. In a
// module unit it was an error, "definition with same mangled name".)

// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -include %t/h.h %t/use.cpp -emit-llvm -o %t/text.ll
// RUN: FileCheck %t/use.cpp --input-file=%t/text.ll
// RUN: FileCheck %t/use.cpp --input-file=%t/text.ll --check-prefix=BODY
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -x c++-header %t/h.h -emit-pch -o %t/h.pch
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -include-pch %t/h.pch %t/use.cpp -emit-llvm -o %t/pch.ll
// RUN: FileCheck %t/use.cpp --input-file=%t/pch.ll
// RUN: FileCheck %t/use.cpp --input-file=%t/pch.ll --check-prefix=BODY
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -x c++-header %t/h.h -emit-pch -fpch-instantiate-templates -o %t/hi.pch
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -include-pch %t/hi.pch %t/use.cpp -emit-llvm -o %t/pchi.ll
// RUN: FileCheck %t/use.cpp --input-file=%t/pchi.ll
// RUN: FileCheck %t/use.cpp --input-file=%t/pchi.ll --check-prefix=BODY

// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu %t/M.cppm -emit-module-interface -o %t/M.pcm
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -fmodule-file=M=%t/M.pcm %t/impl.cpp -emit-llvm -o - | FileCheck %t/impl.cpp
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu %t/M.cppm -emit-reduced-module-interface -o %t/Mr.pcm
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -fmodule-file=M=%t/Mr.pcm %t/impl.cpp -emit-llvm -o - | FileCheck %t/impl.cpp

//--- h.h
int print(int);
template <class F> bool call(F f) { return f(); }
struct X {
  int f(const int q) pre([&] { return print(1); }() && [&] {
    return print(2);
  }());
  int g(const int q)
      pre(call([&] { return print(3); }) && call([&] { return print(4); }));
  inline int h(const int q)
      pre(call([&] { return print(6); }) && call([&] { return print(7); }));
};

//--- use.cpp
int X::f(const int q) {
  return [&] { return print(3); }();
}
int X::g(const int q) {
  return call([&] { return print(5); });
}
int X::h(const int q) {
  return call([&] { return print(8); });
}
int use() { return X().h(1); }

// (The number of a lambda that is one of the translation unit is the one that
// it is met with.)
// CHECK-LABEL: define {{.*}} @_ZN1X1fEi(
// CHECK: call {{.*}} @"_ZZN1X1fEiENK3$_[[F1:[0-2]]]clEv"(
// CHECK: call {{.*}} @"_ZZN1X1fEiENK3$_[[F2:[0-2]]]clEv"(
// CHECK: call {{.*}} @"_ZZN1X1fEiENK3$_[[F3:[0-2]]]clEv"(
// CHECK-LABEL: define {{.*}} @_ZN1X1gEi(
// CHECK: call {{.*}} @"_Z4callIZN1X1gEiE3$_[[G1:[0-2]]]EbT_"(
// CHECK: call {{.*}} @"_Z4callIZN1X1gEiE3$_[[G2:[0-2]]]EbT_"(
// CHECK: call {{.*}} @"_Z4callIZN1X1gEiE3$_[[G3:[0-2]]]EbT_"(
// CHECK-LABEL: define linkonce_odr {{.*}} @_ZN1X1hEi(
// CHECK: call {{.*}} @_Z4callIZN1X1hEiEUlvE_EbT_(
// CHECK: call {{.*}} @_Z4callIZN1X1hEiEUlvE0_EbT_(
// CHECK: call {{.*}} @_Z4callIZN1X1hEiEUlvE1_EbT_(
// CHECK-LABEL: define linkonce_odr {{.*}} @_ZZN1X1hEiENKUlvE_clEv(
// CHECK: @_Z5printi({{.*}} 6)
// CHECK-LABEL: define linkonce_odr {{.*}} @_ZZN1X1hEiENKUlvE0_clEv(
// CHECK: @_Z5printi({{.*}} 7)
// CHECK-LABEL: define linkonce_odr {{.*}} @_ZZN1X1hEiENKUlvE1_clEv(
// CHECK: @_Z5printi({{.*}} 8)

// BODY-LABEL: define {{.*}} @_ZN1X1fEi(
// BODY: call {{.*}} @"[[F1:_ZZN1X1fEiENK3\$_[0-2]clEv]]"(
// BODY: define internal {{.*}} @"[[F1]]"(
// BODY: @_Z5printi({{.*}} 1)

//--- M.cppm
export module M;
template <class F> bool call(F f) { return f(); }
int print(int);
export struct X {
  int f(const int q) pre(call([&] { return print(1) && q > 0; }));
};

//--- impl.cpp
module M;
int X::f(const int q) {
  call([&] { return print(2); });
  return q;
}

// CHECK-LABEL: define {{.*}} @_ZNW1M1X1fEi(
// CHECK: call {{.*}} @_ZW1M4callIZNS_1X1fEiEUlvE_EbT_(
// CHECK: call {{.*}} @_ZW1M4callIZNS_1X1fEiEUlvE0_EbT_(
// CHECK-LABEL: define linkonce_odr {{.*}} @_ZZNW1M1X1fEiENKUlvE_clEv(
// CHECK: @_ZW1M5printi({{.*}} 1)
// CHECK-LABEL: define linkonce_odr {{.*}} @_ZZNW1M1X1fEiENKUlvE0_clEv(
// CHECK: @_ZW1M5printi({{.*}} 2)
