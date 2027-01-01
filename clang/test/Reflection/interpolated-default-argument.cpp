// RUN: %clang -std=c++29 -nostdinc++ -isystem %S/../../../libcxx/include -idirafter %S/../../../build-libcxx/include/c++/v1 -S -emit-llvm -Xclang -disable-llvm-passes -o - %s | FileCheck %s

// A constant that is interpolated as the whole default argument keeps its value
// where the argument is used.

#include <meta>

__macro function(int v) {
  auto constant = constant_of(v);
  return ^^{ constexpr int ofNamespace(int a = \(constant)) { return a; } };
}
function!(3);
static_assert(ofNamespace() == 3 && ofNamespace(1) == 1);
constexpr int z = ofNamespace();
static_assert(z == 3);

// CHECK-LABEL: define {{.*}}@_Z7runTimev(
// CHECK: call {{.*}}i32 @_Z11ofNamespacei(i32 noundef 3)
int runTime() { return ofNamespace(); }
