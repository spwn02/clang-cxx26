// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-pc-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MS

// The virtual bases of a constant object were put before the members of the
// class: a member at a lower address then overwrote the padding in front of
// the virtual base, which failed an assertion.

struct V { int w = 7; };
struct B : virtual V { int b = 11; };
// CHECK: @gb ={{.*}} global { ptr, i32, i32 } { ptr {{.*}}@_ZTV1B{{.*}}, i32 11, i32 7 }
// The Microsoft ABI has a pointer to the virtual base table, which is set at
// run time.
// MS: @"?gb@@3UB@@A" = dso_local global %struct.B zeroinitializer
// MS: call {{.*}} @"??0B@@QEAA@XZ"(ptr {{.*}}@"?gb@@3UB@@A"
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

// In a diamond the virtual base is the primary base of both classes, and is at
// the address of the first. The second has a vtable pointer as well.
struct In : virtual P { int i = 1; };
struct Ou : virtual P { int o = 2; };
struct IO : In, Ou { int f() override { return 9; } };
// CHECK: @gio ={{.*}} global { ptr, i32, {{.*}}ptr, i32{{.*}} } { ptr {{.*}}@_ZTV2IO, i32 0, i32 0, i32 {{[0-9]+}}), i32 1, {{.*}}ptr {{.*}}@_ZTV2IO, i32 0, i32 1, i32 {{[0-9]+}}), i32 2
IO gio;

// A virtual base in the tail padding of the last member.
struct Two { char m[2] = {63}; };
struct Wide { alignas(16) char m = 85; };
struct Tail : virtual Two { [[no_unique_address]] Wide n; };
// CHECK: @gt ={{.*}} global {{.*}}@_ZTV4Tail{{.*}}i8 85, [2 x i8] c"?\00", [13 x i8] undef }
Tail gt;
