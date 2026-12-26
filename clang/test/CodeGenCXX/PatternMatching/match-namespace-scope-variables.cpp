// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O0 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O0
// RUN: %clang_cc1 -triple x86_64-unknown-unknown -std=c++2d -emit-llvm -O2 %s -o - \
// RUN:   | FileCheck %s --check-prefix=O2

// The variables of a match expression in the initializer of a variable at
// namespace scope are the variables of the match, not objects of the namespace:
// they are automatic variables of the function that runs the dynamic
// initialization, one set per match. They used to be declared in the namespace,
// where a second match that named the same variable was a redefinition, and the
// code generator was handed a variable with static storage duration it had not
// created.

int rt(int);

int a = match (rt(1)) -> int { case int x => x * 2; };
int b = match (rt(2)) -> int { case int x => x * 3; };

template <int N> int vt = match (rt(N)) -> int { case int vx => vx + N; };

int use() { return vt<1> + vt<2>; }

// No pattern variable is a global.
// O0-NOT: @x
// O0-NOT: @vx

// O0-LABEL: define internal void @__cxx_global_var_init()
// O0: %x = alloca i32
// O0: call noundef i32 @_Z2rti(i32 noundef 1)
// O0: store i32 %{{.*}}, ptr @a

// O0-LABEL: define internal void @__cxx_global_var_init.1()
// O0: %x = alloca i32
// O0: call noundef i32 @_Z2rti(i32 noundef 2)
// O0: store i32 %{{.*}}, ptr @b

// O0-LABEL: define internal void @__cxx_global_var_init.2()
// O0: %vx = alloca i32
// O0: store i32 %{{.*}}, ptr @_Z2vtILi1EE

// O0-LABEL: define internal void @__cxx_global_var_init.3()
// O0: %vx = alloca i32
// O0: store i32 %{{.*}}, ptr @_Z2vtILi2EE

// Nothing is left of the variables after optimization either.
// O2-NOT: @x
// O2-NOT: @vx
// O2: define {{.*}}i32 @_Z3usev()
