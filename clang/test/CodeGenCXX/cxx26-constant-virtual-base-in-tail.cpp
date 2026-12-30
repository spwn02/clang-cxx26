// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The virtual bases of a constant object were put before the members of the
// class: a member at a lower address then overwrote the padding in front of
// the virtual base, which failed an assertion.

struct V { int w = 7; };
struct B : virtual V { int b = 11; };
// CHECK: @gb ={{.*}} global { ptr, i32, i32 } { ptr {{.*}}@_ZTV1B{{.*}}, i32 11, i32 7 }
B gb;

struct W { long x = 5; };
struct D : virtual V, virtual W { char c = 'c'; };
// CHECK: @gd ={{.*}} global {{.*}}@_ZTV1D{{.*}}i8 99, {{.*}}i32 7, {{.*}}i64 5
D gd;

// A virtual base that is the primary base of a class at another address.
struct P { virtual int f() { return 1; } };
struct Q : virtual P { int q = 3; };
struct A { long a = 4; virtual int g() { return 2; } };
struct E : A, Q { int e = 6; };
// CHECK: @ge ={{.*}} global {{.*}}@_ZTV1E{{.*}}i64 4, ptr {{.*}}@_ZTV1E{{.*}}i32 3, i32 6
E ge;
E *pe = &ge;
