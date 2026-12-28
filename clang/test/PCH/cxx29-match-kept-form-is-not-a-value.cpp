// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o %t.ll %s
// RUN: FileCheck %s < %t.ll
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -fpch-instantiate-templates -emit-pch -o %t.pch %s
// RUN: %clang_cc1 -std=c++29 -triple x86_64-linux-gnu -include-pch %t.pch -emit-llvm -o %t.ll %s
// RUN: FileCheck %s < %t.ll

// A match that a template keeps for its instantiation (an or-pattern that
// declares a variable, whose alternative is chosen when the subject is known)
// has no value before then, and is not evaluated where the template is
// written, also when what it is made of does not depend on the template: a
// precompiled header writes it kept and the translation unit that includes the
// header reads it back as that (the dependence is computed again, not stored),
// where a constexpr variable of the template or its partial specialization is
// initialized with it. The values are computed by hand: P{3, 0} binds a = 3 with
// the second alternative, and the first alternative `[0, int a]` of P{0, 4}
// binds a = 4.

#ifndef HEADER
#define HEADER
struct P { int a, b; };
template <class T> constexpr int variable = 0;
template <class T> constexpr int variable<T *> =
    match constexpr (P{3, 0}) -> int { case [0, int a] or [int a, 0] => a; case _ => 100; };
template <class T> constexpr int in_function() {
  constexpr int k = match constexpr (P{0, 4}) -> int { case [0, int a] or [int a, 0] => a; case _ => 100; };
  return k;
}
template <class T> struct S {
  static constexpr bool matches = match (P{3, 0}, case [0, int a] or [int a, 0]);
};
inline constexpr int fromHeader = variable<int *> + in_function<int>() + S<int>::matches;
static_assert(fromHeader == 8);
#else
static_assert(variable<char *> == 3);
static_assert(variable<char> == 0);
static_assert(in_function<char>() == 4);
static_assert(S<char>::matches);
int use() { return fromHeader + variable<long *> + in_function<long>(); }
#endif

// fromHeader (3 + 4 + 1 = 8) and variable<long *> (3) are 11 at compile time;
// the 4 of in_function<long> is the value of its constexpr local.
// CHECK: define {{.*}} i32 @_Z3usev(
// CHECK: add nsw i32 11,
// CHECK: define linkonce_odr {{.*}} i32 @_Z11in_functionIlEiv(
// CHECK: store i32 4,
// CHECK: ret i32 4
