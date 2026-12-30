// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-pc-windows-msvc -fms-extensions -Wno-unknown-attributes -emit-llvm -o - %s | FileCheck %s --check-prefix=MS

// The virtual bases of a constant object were put before the members of the
// class: a member at a lower address then overwrote the padding in front of
// the virtual base, which failed an assertion.

struct V { int w = 7; };
struct B : virtual V { int b = 11; };
// CHECK: @gb ={{.*}} global { ptr, i32, i32 } { ptr {{.*}}@_ZTV1B{{.*}}, i32 11, i32 7 }
// The pointer to the virtual base table of the Microsoft ABI.
// MS: @"?gb@@3UB@@A" = dso_local global { ptr, i32, [4 x i8], i32 } { ptr @"??_8B@@7B@", i32 11, [4 x i8] undef, i32 7 }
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

// Tail padding of a base class that ends in such a member.
struct Ends { [[no_unique_address]] Wide n; };
struct Long : Ends { long l = 51; };
// CHECK: @gl ={{.*}} global { i8, i64 } { i8 85, i64 51 }
Long gl;
struct Float { float f = 2; [[no_unique_address]] Wide n; };
struct Char : Float { char l = 5; };
// CHECK: @gch ={{.*}} global {{.*}} float 2.0{{.*}}, i8 85, i8 5, [14 x i8] undef }
Char gch;

// A union whose active member is smaller, after such a member: the members
// that follow were put at a wrong offset, in a local variable without any
// error.
struct Int { int p; };
struct After { [[no_unique_address]] Int a; union { char n; long v; }; char z; };
// CHECK: @gaf ={{.*}} global { %struct.Int, [4 x i8], { i8, [7 x i8] }, i8, [7 x i8] } { %struct.Int { i32 4 }, [4 x i8] undef, { i8, [7 x i8] } { i8 9, [7 x i8] undef }, i8 7, [7 x i8] undef }
After gaf = {{4}, {.n = 9}, 7};

// A temporary bound to a reference has to be a constant.
// CHECK: @_ZGR2rb_ ={{.*}} global {{.*}}@_ZTV1B{{.*}}i32 11, i32 7
// MS: @"?$RT1@rb@@3AEBUB@@EB" = {{.*}}ptr @"??_8B@@7B@", i32 11
const B &rb = B();

#ifdef _WIN32
// An object of an imported class has a copy of the table: the address of the
// imported one is not a constant.
struct __declspec(dllimport) Imported : virtual V { int i = 1; constexpr Imported() {} };
// MS: @"??_8Imported@@7B@.local" = internal unnamed_addr constant [2 x i32] [i32 0, i32 16]
// MS: @"?$RT1@ri@@3AEBUImported@@EB" = {{.*}}{ ptr @"??_8Imported@@7B@.local", i32 1
const Imported &ri = Imported();
#endif
