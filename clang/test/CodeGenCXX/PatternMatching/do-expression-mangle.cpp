// RUN: %clang_cc1 -std=c++2d -triple x86_64-linux-gnu -emit-llvm -o - %s | FileCheck %s --check-prefix=ITANIUM
// RUN: %clang_cc1 -std=c++2d -triple x86_64-windows-msvc -emit-llvm -o - %s | FileCheck %s --check-prefix=MSVC

// A do expression in the signature of a function template (a requires-clause,
// the type of a decltype) was mangled as nothing: `_Z3reqIiQEiT_`, `_Z3retIiEDTET_`.
// All of them were the same name, and two function templates that differ only in
// the do expression were the same function. Like a match (see
// match-expression-mangle.cpp), the Itanium mangling is a vendor extended
// expression (u <source-name> <template-arg>* E) whose argument is the ODR hash
// of the whole expression: the same do expression is mangled the same in every
// translation unit, and two different ones are mangled differently. The
// Microsoft mangler does not mangle expressions and has nothing to do for these.

template <class T> requires (do { do_return true; })
int req(T) { return 1; }
template <class T> requires (do { do_return 1 == 1; })
int req(T, short) { return 2; }
template <class T> requires (do { do_return true; })
int req(T, long) { return 3; }

template <class T> auto ret(T t) -> decltype(do { do_return t; }) { return t; }
template <class T> auto ret(T t, int) -> decltype(do { do_return t + 1; }) {
  return t;
}
template <class T> auto ret(T t, long) -> decltype(do { do_return t; }) {
  return t;
}

void use() {
  req(1);
  req(1, (short)2);
  req(1, 2L);
  ret(1);
  ret(1, 2);
  ret(1, 2L);
}

// The requires-clause: an identical do expression gets the identity it had, and
// a different one gets another.
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu9__do_exprLj[[SAME:[0-9]+]]EEEiT_(
// ITANIUM-NOT: @_Z3reqIiQu9__do_exprLj[[SAME]]EEEiT_s(
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu9__do_exprLj{{[0-9]+}}EEEiT_s(
// ITANIUM: define linkonce_odr noundef i32 @_Z3reqIiQu9__do_exprLj[[SAME]]EEEiT_l(

// The type of the declaration.
// ITANIUM: define linkonce_odr noundef i32 @_Z3retIiEDTu9__do_exprLj[[RET:[0-9]+]]EEET_(
// ITANIUM-NOT: @_Z3retIiEDTu9__do_exprLj[[RET]]EEET_i(
// ITANIUM: define linkonce_odr noundef i32 @_Z3retIiEDTu9__do_exprLj{{[0-9]+}}EEET_i(
// ITANIUM: define linkonce_odr noundef i32 @_Z3retIiEDTu9__do_exprLj[[RET]]EEET_l(

// The Microsoft mangling of a specialization does not hold its signature.
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHH@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHHF@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$req@H@@YAHHJ@Z"(
// MSVC: define linkonce_odr dso_local noundef i32 @"??$ret@H@@YAHH@Z"(
