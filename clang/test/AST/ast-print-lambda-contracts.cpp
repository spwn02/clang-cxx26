// RUN: %clang_cc1 -std=c++2d -ast-print %s | FileCheck %s
// RUN: %clang_cc1 -std=c++2d -ast-print %s > %t.cpp
// RUN: %clang_cc1 -std=c++2d -fsyntax-only %t.cpp

// The function-contract-specifiers of a lambda print where they are written
// (after the trailing return type), as those of a function do; the lambda was
// printed without them, which is another program. (A postcondition names a
// parameter that is const: [dcl.contract.res], also of a lambda.)

int a = [](const int x) pre(x > 0) post(r : r > x) { return x + 1; }(1);
auto b = [](auto x) pre(x > 0) { return x; };
template <class T> auto c = [](T x) -> int pre(x > 0) { return x; };
int e(int q) { return [q](int z) mutable noexcept -> int pre(z > q) post(r : r > 0) { return z; }(q); }
int f(int q) pre([](int a) pre(a > 0) { return a; }(q) > 0) { return q; }

// CHECK: int a = [](const int x) pre(x > 0) post(r: r > x) {
// CHECK: auto b = [](auto x) pre(x > 0) {
// CHECK: template <class T> auto c = [](T x) -> int pre(x > 0) {
// CHECK: return [q](int z) mutable noexcept -> int pre(z > q) post(r: r > 0) {
// CHECK: int f(int q) pre([](int a) pre(a > 0) {
