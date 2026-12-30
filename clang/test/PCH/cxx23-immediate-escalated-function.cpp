// A function that is immediate because of its body is one after loading, too.

// RUN: %clang_cc1 -std=c++23 -emit-pch -o %t.23 %s
// RUN: %clang_cc1 -std=c++23 -triple x86_64-unknown-linux-gnu -include-pch %t.23 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -emit-pch -o %t.26 %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -include-pch %t.26 -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -emit-pch -fpch-instantiate-templates -o %t.26i %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-unknown-linux-gnu -include-pch %t.26i -emit-llvm -o - %s | FileCheck %s

#ifndef HEADER
#define HEADER
consteval int id(int a) { return a; }
template <class T> constexpr int esc(T a) { return id(a); }
struct S { int v; template <class T> constexpr S(T a) : v(id(a)) {} };
inline int before() { return esc(4); }
inline int h() { const int &r = esc(5); return r; }
inline int l() { auto f = [](int a) { return id(a); }; const int &r = f(7); return r; }
inline int c() { const S &s = S(8); return s.v; }
#else
// CHECK-NOT: call {{.*}}@_Z{{(2id|3esc)}}
int use() { const int &r = esc(6); return r + before() + h() + l() + c(); }
#endif
