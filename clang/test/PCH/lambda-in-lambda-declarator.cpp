// RUN: %clang_cc1 -std=c++20 -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++20 -include-pch %t -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++20 -emit-pch -fpch-instantiate-templates -o %t %s
// RUN: %clang_cc1 -std=c++20 -include-pch %t -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++29 -emit-pch -o %t %s
// RUN: %clang_cc1 -std=c++29 -include-pch %t -emit-llvm -o - %s | FileCheck %s

// A lambda-expression in the declaration of another one (its trailing return
// type, its exception specification, the initializer of a default member
// initializer that holds the outer one) is the context of nothing, but the
// function that is the call operator of the outer closure type is the context
// of the inner closure type, and the type of that function names the members of
// the inner closure type: reading a precompiled header read these before the
// definition data of the inner closure type, which is faked up for a class
// whose definition is not read yet, and the faked data were replaced by the
// real ones of a lambda ("faked up lambda definition?").

#ifndef HEADER
#define HEADER

inline int a() {
  auto f = []() -> decltype([] { return 1; }()) { return 1; };
  return f();
}
inline int b() {
  auto f = []() -> decltype([] { return 2; }) { return {}; };
  return sizeof(f());
}
inline int c() {
  auto f = []() -> decltype([] { return [] { return 3; }(); }()) { return 3; };
  return f();
}
inline int d() {
  auto f = []() noexcept(noexcept([] { return 4; }())) { return 4; };
  return f();
}
struct N {
  int v = []() -> decltype([] { return 5; }()) { return 5; }();
};
inline auto e() { return []() -> decltype([] { return 6; }()) { return 6; }; }
template <class T> int g() {
  auto f = [](T x) -> decltype([] { return 7; }()) { return 7; };
  return f(T());
}
inline int top() { return a() + b() + c() + d() + N().v + e()() + g<int>(); }

#else

int main() { return top(); }

// CHECK: define {{.*}} @main
// CHECK: call {{.*}} @_Z3topv
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_Z1av
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_Z1dv
// CHECK-DAG: define linkonce_odr {{.*}} i32 @_Z1gIiEiv

#endif
