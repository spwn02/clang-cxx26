// RUN: %clang_cc1 -std=c++20 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s
// RUN: %clang_cc1 -std=c++26 -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s

// The initializer list of a member after a [[no_unique_address]] member was
// taken for an update of a value that is there already. The tail padding of
// the member was left out, and the members after it had a wrong offset: a
// local variable had wrong values without any error.

struct A { alignas(8) int c; };
struct S { A a; char d; };
struct B { [[no_unique_address]] char x; S s; int z; };
// CHECK: @gb ={{.*}} global %struct.B { i8 1, [7 x i8] undef, %struct.S { %struct.A { i32 2, [4 x i8] undef }, i8 3, [7 x i8] undef }, i32 4, [4 x i8] undef }
B gb = {1, {{2}, 3}, 4};

struct U { int i; union { char a; long b; }; };
struct C { [[no_unique_address]] char x; U a[2]; int z; };
// CHECK: @gc ={{.*}} i8 1, {{.*}}i32 2, {{.*}}i8 3, {{.*}}i32 4, {{.*}}i8 5, {{.*}}i32 6, [4 x i8] undef }
C gc = {1, {{2, {.a = 3}}, {4, {.a = 5}}}, 6};

// CHECK: @__const._Z5localv.k = private {{.*}}constant %struct.B { i8 1, [7 x i8] undef, %struct.S { %struct.A { i32 2, [4 x i8] undef }, i8 3, [7 x i8] undef }, i32 4, [4 x i8] undef }
int use(B *);
int local() {
  B k = {1, {{2}, 3}, 4};
  return use(&k);
}
