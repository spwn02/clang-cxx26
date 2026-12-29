// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// Matches that differ in `-> auto` and `-> decltype(auto)` are not equivalent.
inline int G = 3;
template <class T> auto g(T) -> decltype(match (T{}) -> auto { case _ => (G); }) { return 1; }
template <class T> auto g(T) -> decltype(match (T{}) -> decltype(auto) { case _ => (G); });

using ByValue = int (*)(int);
using ByReference = int &(*)(int);
ByValue V = g<int>;
ByReference R = g<int>;
// CHECK-DAG: @V = {{.*}}@[[VALUE:_Z1gIiEDTu14__match_selectLj[0-9]+EEET_]]
// CHECK-DAG: @R = {{.*}}@[[REFERENCE:_Z1gIiEDTu14__match_selectLj[0-9]+EEET_]]
// CHECK-DAG: define {{.*}} i32 @[[VALUE]](
// CHECK-DAG: declare {{.*}} ptr @[[REFERENCE]](
